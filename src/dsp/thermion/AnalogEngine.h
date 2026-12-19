#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "AutoGain.h"
#include "EmphasisFilter.h"
#include "JilesAthertonTape.h"
#include "Oversampler.h"
#include "TriodeStage.h"

#ifndef ANODE_FLUSH_DENORMALS // ANODE PATCH: 1 only in the WebAssembly build
 #define ANODE_FLUSH_DENORMALS 0
#endif

namespace apd
{

/** Sample-accurate control signals for one chunk. The owner smooths them; the engine only reads. */
struct ControlBlock
{
    static constexpr int kSize = Oversampler::kMaxBlock;
    using Signal = std::array<double, kSize>;

    Signal driveGain {};    // linear, 1.0 full scale = 1 V at the grid
    Signal saturation {};   // 0 ... 1
    Signal bias {};         // -1 ... +1
    Signal emphasisDb {};   // 0 ... 12
    Signal autoGain {};     // 0 = off, 1 = on
    Signal mix {};          // 0 = dry, 1 = wet
    Signal outputGain {};   // linear

    void fill (double drive, double sat, double biasAmount, double emphasis, double agc, double wet, double output) noexcept
    {
        driveGain.fill (drive);
        saturation.fill (sat);
        bias.fill (biasAmount);
        emphasisDb.fill (emphasis);
        autoGain.fill (agc);
        mix.fill (wet);
        outputGain.fill (output);
    }
};

// ANODE PATCH (v1.1) ------------------------------------------------------------------------------
/** 8th-order Butterworth low-pass (four RBJ biquads, Q = 1 / (2 cos ((2k+1) pi / 16))) at
    min (20 kHz, 0.415 fs), active when the factor is > 1. On the wet path it sits in front of the
    upsampler: without it, partials close to the host's Nyquist frequency (e.g. 23.68 kHz) and their
    half-band images (24.32 kHz) both reach the triode and intermodulate into audible tones (640 Hz).
    An identical copy runs on the dry path so that Mix < 1 does not comb-filter: measured in Anode's
    dsp_tests, a wet-only filter left a -45 dB notch at 16 kHz (8x FIR, Mix 0.5). */
struct WetPrefilter
{
    struct Section { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; };
    std::array<Section, 4> sections {};

    static double cutoffFor (double sampleRate) noexcept { return std::min (20000.0, 0.415 * sampleRate); }

    void prepare (double sampleRate) noexcept
    {
        const double w = 2.0 * kPi * cutoffFor (sampleRate) / sampleRate;
        const double cs = std::cos (w), sn = std::sin (w);
        for (size_t k = 0; k < sections.size(); ++k)
        {
            const double q = 1.0 / (2.0 * std::cos ((2.0 * static_cast<double> (k) + 1.0) * kPi / 16.0));
            const double alpha = sn / (2.0 * q), a0 = 1.0 + alpha;
            auto& s = sections[k];
            s.b0 = s.b2 = 0.5 * (1.0 - cs) / a0;
            s.b1 = (1.0 - cs) / a0;
            s.a1 = -2.0 * cs / a0;
            s.a2 = (1.0 - alpha) / a0;
        }
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : sections)
            s.z1 = s.z2 = 0.0;
    }

    double process (double x) noexcept
    {
        for (auto& s : sections)
        {
            const double y = s.b0 * x + s.z1;
            s.z1 = s.b1 * x - s.a1 * y + s.z2;
            s.z2 = s.b2 * x - s.a2 * y;
           #if ANODE_FLUSH_DENORMALS // ANODE PATCH: web build only (see HalfBandFilters.h)
            if (std::abs (s.z1) < 1.0e-30) s.z1 = 0.0;
            if (std::abs (s.z2) < 1.0e-30) s.z2 = 0.0;
           #endif
            x = y;
        }
        return x;
    }
};
// END ANODE PATCH -------------------------------------------------------------------------------------

/** The complete signal path, independent of JUCE:

        in -> drive -> upsample -> triode -> pre-emphasis -> tape -> de-emphasis -> downsample
           -> DC block -> auto gain -> dry/wet mix (latency aligned) -> output gain -> out

    No function allocates, locks, throws or performs a system call. The object contains all of its
    buffers (several tens of kB), so create it on the heap or as a member of a heap object.
*/
class AnalogEngine
{
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kMaxChunk    = ControlBlock::kSize;
    static constexpr double kEmphasisCornerHz = 4000.0;

    void prepare (double newSampleRate, OversamplingConfig config) noexcept
    {
        sampleRate = newSampleRate;
        fadeStep   = 1.0 / (0.005 * sampleRate);
        dryMatchStep = 1.0 / (0.03 * sampleRate); // ANODE PATCH
        dcCoefficient = std::tan (kPi * 5.0 / sampleRate);
        dcCoefficient /= 1.0 + dcCoefficient;
        requested = config;
        autoGain.prepare (sampleRate);
        applyConfig (config);

        for (auto& c : channels)
            c.dry.fill (0.0);

        writePosition = 0;
        fade = 1.0;
        holdSamples = 0;
    }

    /** Clears all signal memory; the circuit restarts at its operating point. */
    void reset() noexcept { prepare (sampleRate, requested); }

    /** May be called from the audio thread at any time. The change is carried out behind a 5 ms
        fade, because filter state cannot be carried over between two sample rates. */
    void requestOversampling (OversamplingConfig config) noexcept { requested = config; }

    /** ANODE PATCH: while inactive the tube / tape / oversampler are skipped (the wet signal is 0,
        the dry delay line keeps running, so the latency never changes). Re-activating clears the
        wet chain and restarts the triode at its operating point; the owner must keep mix at 0 for
        a pre-roll of at least getLatencySamples() before fading the wet signal in. */
    void setWetActive (bool shouldBeActive) noexcept
    {
        if (shouldBeActive && ! wetActive)
        {
            for (auto& c : channels)
                clearWetChain (c);
            needsSettling = true;
        }
        wetActive = shouldBeActive;
    }

    bool isWetActive() const noexcept { return wetActive; }

    /** ANODE PATCH: true once the phase-matched dry path (IIR modes) has faded out completely.
        The owner waits for this before putting the wet path to sleep. */
    bool isDryMatchIdle() const noexcept { return dryMatch <= 0.0; }

    /** Latency of the configuration that is currently running. */
    int getLatencySamples() const noexcept { return latency; }

    /** In-place processing of n <= kMaxChunk samples. */
    void process (float* const* audio, int numChannels, int n, const ControlBlock& controls) noexcept
    {
        numChannels = std::min (numChannels, kMaxChannels);
        n = std::min (n, kMaxChunk);

        if (numChannels <= 0 || n <= 0)
            return;

        if (requested != active && fade <= 0.0)
        {
            applyConfig (requested);
            holdSamples = latency;
        }

        if (needsSettling)
            settle (controls);

        const int factor = active.factor;

        // ANODE PATCH: in the IIR modes the wet path has the half-bands' non-linear phase, so a
        // dry signal that is only delayed comb-filters against it at Mix < 1 (measured: -17 ... -20 dB
        // at 16 - 17 kHz, Mix 0.5). The dry signal is therefore also sent through an identical
        // up / down round trip (no processing in between) whenever the wet path is awake, and
        // crossfaded in with dryMatch, which follows the mix over 30 ms. When asleep, neither runs.
        const bool iirMode = factor > 1 && active.filter == OversamplingFilter::lowLatencyIir;
        if (! iirMode)
            dryMatch = 0.0;
        const bool runDryMatch = iirMode && (wetActive || dryMatch > 0.0);
        if (runDryMatch && ! dryMatchWasRunning)
        {
            dryMatch = 0.0; // (re)started from stale state: clear it, fade in from scratch
            for (auto& c : channels)
                c.dryOversampler.reset();
        }
        dryMatchWasRunning = runDryMatch;

        for (int c = 0; c < numChannels; ++c)
        {
            auto& ch = channels[static_cast<size_t> (c)];
            if (wetActive)
                renderWet (ch, audio[c], n, factor, controls);
            else
                writeDryOnly (ch, audio[c], n, factor); // ANODE PATCH: sleeping wet path

            if (runDryMatch)
            {
                ch.dryOversampler.up (ch.dryIn.data(), n, ch.dryHigh.data());
                ch.dryOversampler.down (ch.dryHigh.data(), n);
            }
        }


        const double fadeTarget = requested != active ? 0.0 : 1.0;

        for (int i = 0; i < n; ++i)
        {
            const auto s = static_cast<size_t> (i);
            const int readPosition = (writePosition + i - latency) & kDelayMask;

            std::array<double, kMaxChannels> dry {}, wet {};
            double dryPower = 0.0, wetPower = 0.0;

            for (int c = 0; c < numChannels; ++c)
            {
                const auto ch = static_cast<size_t> (c);
                dry[ch] = channels[ch].dry[static_cast<size_t> (readPosition)];
                if (runDryMatch) // ANODE PATCH
                    dry[ch] += dryMatch * (channels[ch].dryHigh[s] - dry[ch]);
                wet[ch] = channels[ch].wet[s];
                dryPower += dry[ch] * dry[ch];
                wetPower += wet[ch] * wet[ch];
            }

            const double makeUp = autoGain.processSample (dryPower / numChannels, wetPower / numChannels);
            const double wetGain = 1.0 + controls.autoGain[s] * (makeUp - 1.0);

            if (holdSamples > 0)
                --holdSamples;
            else if (fade < fadeTarget)
                fade = std::min (fade + fadeStep, 1.0);
            else if (fade > fadeTarget)
                fade = std::max (fade - fadeStep, 0.0);

            if (runDryMatch) // ANODE PATCH: follows the mix: 1 while any wet signal is mixed in
                dryMatch = (wetActive && controls.mix[s] > 0.0) ? std::min (1.0, dryMatch + dryMatchStep)
                                                               : std::max (0.0, dryMatch - dryMatchStep);

            const double wetLevel = wetActive ? controls.mix[s] * wetGain : 0.0;
            const double dryLevel = wetActive ? 1.0 - controls.mix[s] : 1.0;
            const double out = controls.outputGain[s] * fade;

            for (int c = 0; c < numChannels; ++c)
            {
                const auto ch = static_cast<size_t> (c);
                audio[c][i] = static_cast<float> (out * (dryLevel * dry[ch] + wetLevel * wet[ch]));
            }
        }

        writePosition = (writePosition + n) & kDelayMask;
    }

    // --- Diagnostics -------------------------------------------------------------------------------
    const TriodeStage& getTube (int channel) const noexcept { return channels[static_cast<size_t> (channel)].tube; }
    const TapeStage&   getTape (int channel) const noexcept { return channels[static_cast<size_t> (channel)].tape; }

private:
    static constexpr int kDelaySize = 256; // power of two, > max latency + max chunk
    static constexpr int kDelayMask = kDelaySize - 1;

    struct Channel
    {
        Oversampler   oversampler;
        TriodeStage   tube;
        EmphasisShelf preEmphasis, deEmphasis;
        TapeStage     tape;
        double        dcState = 0.0;
        WetPrefilter  prefilter, dryPrefilter; // ANODE PATCH
        Oversampler   dryOversampler;               // ANODE PATCH: phase-matched dry (IIR modes)
        std::array<double, kMaxChunk> dryIn {};
        std::array<double, kMaxChunk * Oversampler::kMaxFactor> dryHigh {};

        std::array<double, kMaxChunk> wet {};
        std::array<double, kMaxChunk * Oversampler::kMaxFactor> high {};
        std::array<double, kDelaySize> dry {};
    };

    void renderWet (Channel& c, const float* in, int n, int factor, const ControlBlock& controls) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const auto s = static_cast<size_t> (i);
            const double x = sanitiseInput (static_cast<double> (in[i]));
            const double d = factor > 1 ? c.dryPrefilter.process (x) : x; // ANODE PATCH
            c.dry[static_cast<size_t> ((writePosition + i) & kDelayMask)] = d;
            c.dryIn[s] = d;
            c.wet[s] = x * controls.driveGain[s];
            if (factor > 1)
                c.wet[s] = c.prefilter.process (c.wet[s]); // ANODE PATCH
        }

        c.oversampler.up (c.wet.data(), n, c.high.data());
        double* sample = c.high.data();

        for (int i = 0; i < n; ++i)
        {
            setControls (c, controls, static_cast<size_t> (i));

            for (int k = 0; k < factor; ++k, ++sample)
            {
                const double tube = c.tube.processSample (*sample);
                const double tape = c.tape.processSample (c.preEmphasis.processSample (tube));
                *sample = c.deEmphasis.processSample (tape);
            }
        }

        c.oversampler.down (c.high.data(), n);

        for (int i = 0; i < n; ++i)
        {
            // 5 Hz high-pass: removes the offset left by remanence and by asymmetric clipping.
            const double x = c.high[static_cast<size_t> (i)];
            const double v = (x - c.dcState) * dcCoefficient;
            const double lp = v + c.dcState;
            c.dcState = lp + v;
            c.wet[static_cast<size_t> (i)] = x - lp;
        }
    }

    // ANODE PATCH
    void writeDryOnly (Channel& c, const float* in, int n, int factor) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const auto s = static_cast<size_t> (i);
            const double x = sanitiseInput (static_cast<double> (in[i]));
            const double d = factor > 1 ? c.dryPrefilter.process (x) : x;
            c.dry[static_cast<size_t> ((writePosition + i) & kDelayMask)] = d;
            c.dryIn[s] = d;
            c.wet[s] = 0.0;
        }
    }

    // ANODE PATCH
    static void clearWetChain (Channel& c) noexcept
    {
        c.oversampler.reset();
        c.dryOversampler.reset();
        c.prefilter.reset();
        c.tube.reset();
        c.tape.reset();
        c.preEmphasis.reset();
        c.deEmphasis.reset();
        c.dcState = 0.0;
    }

    static void setControls (Channel& c, const ControlBlock& controls, size_t i) noexcept
    {
        c.tube.setBias (controls.bias[i]);
        c.tape.setSaturation (controls.saturation[i]);
        c.preEmphasis.setGainDb (controls.emphasisDb[i]);
        c.deEmphasis.setGainDb (controls.emphasisDb[i]);
    }

    /** Starts the circuit at the operating point of the actual bias instead of drifting there. */
    void settle (const ControlBlock& controls) noexcept
    {
        for (auto& c : channels)
        {
            setControls (c, controls, 0);
            c.tube.reset();
        }

        autoGain.reset (controls.driveGain[0]);
        needsSettling = false;
    }

    void applyConfig (OversamplingConfig config) noexcept
    {
        active = config;

        for (auto& c : channels)
        {
            c.oversampler.configure (config);
            c.dryOversampler.configure (config); // ANODE PATCH
            const double rate = sampleRate * c.oversampler.getFactor();
            c.tube.prepare (rate);
            c.tape.prepare (rate);
            c.prefilter.prepare (sampleRate); // ANODE PATCH: runs at the base rate
            c.dryPrefilter.prepare (sampleRate);
            c.preEmphasis.prepare (rate, kEmphasisCornerHz, EmphasisShelf::Type::pre);
            c.deEmphasis.prepare (rate, kEmphasisCornerHz, EmphasisShelf::Type::de);
            c.dcState = 0.0;
        }

        latency = channels[0].oversampler.getLatencySamples();
        needsSettling = true;
    }

    std::array<Channel, kMaxChannels> channels;
    AutoGain autoGain;

    OversamplingConfig active, requested;
    double sampleRate = 48000.0;
    double dcCoefficient = 0.0;
    double fade = 1.0, fadeStep = 0.0;
    int    latency = 0, writePosition = 0, holdSamples = 0;
    bool   needsSettling = true;
    bool   wetActive = true; // ANODE PATCH
    double dryMatch = 0.0, dryMatchStep = 0.0;
    bool   dryMatchWasRunning = false;
};

} // namespace apd
