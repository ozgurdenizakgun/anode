#pragma once

#include <memory>

#include "DspCommon.h"
#include "thermion/AnalogEngine.h"

namespace anode::dsp
{

inline constexpr const char* kOversamplingNames[] = { "1x", "4x", "8x" };
inline constexpr const char* kOsFilterNames[]     = { "Low Latency (IIR)", "Linear Phase (FIR)" };

/** Anode's analog-character stage: thin adapter around the vendored Thermion engine
    (12AX7 Koren triode -> pre-emphasis -> Jiles-Atherton tape -> de-emphasis, 1x/4x/8x).

    - Thermion's own 5 ms fade handles oversampling changes; latency (0 / IIR / FIR) is exposed
      through getLatencySamples() so the host can compensate.
    - Turning the stage off (or Mix = 0) ramps the dry/wet mix to 0 and then puts the wet path to
      sleep: tube, tape and oversampler are skipped, the dry delay line keeps running, so the
      reported latency never jumps. Waking up clears the wet chain, holds mix at 0 for a pre-roll
      (latency + 50 ms, enough for the half-band filters and the 5 Hz DC blocker to settle) and
      then fades in over the usual 30 ms.
    - IIR modes: the dry signal runs through an identical half-band round trip while the wet path
      is awake (phase-matched, no comb filter at Mix < 1), crossfaded with the plain delay over
      30 ms; the stage only sleeps once that crossfade is back at 0.
    - In front of the upsampler (4x / 8x only) the wet path is low-passed at min (20 kHz, 0.415 fs),
      8th-order Butterworth (patch in thermion/AnalogEngine.h).
    - The model is NOT calibrated against measurements of a specific physical tube or tape machine.
*/
class ThermionStage
{
public:
    ThermionStage() : engine (std::make_unique<apd::AnalogEngine>()) {}

    void prepare (double sampleRate, int oversamplingChoice, int filterChoice)
    {
        for (auto* s : { &drive, &tape, &bias, &mix })
            s->prepare (sampleRate);

        drive.snapTo (driveTarget);
        tape.snapTo (tapeTarget);
        bias.snapTo (biasTarget);
        mix.snapTo (mixTarget);

        currentConfig = makeConfig (oversamplingChoice, filterChoice);
        engine->prepare (sampleRate, currentConfig);
        latency.store (engine->getLatencySamples());

        rate = sampleRate;
        prerollLeft = 0;
        engine->setWetActive (mixTarget > 0.0f);
    }

    void reset() noexcept
    {
        engine->reset();
        latency.store (engine->getLatencySamples());
    }

    /** Real-time safe. driveDb 0 ... 36, tapeAmount 0 ... 1, biasAmount -1 ... 1, wet 0 ... 1. */
    void setParameters (bool on, float driveDb, float tapeAmount, float biasAmount, float wet,
                        int oversamplingChoice, int filterChoice) noexcept
    {
        driveTarget = dbToGain (clampTo (driveDb, 0.0f, 36.0f));
        tapeTarget  = clampTo (tapeAmount, 0.0f, 1.0f);
        biasTarget  = clampTo (biasAmount, -1.0f, 1.0f);
        mixTarget   = on ? clampTo (wet, 0.0f, 1.0f) : 0.0f;

        drive.setTarget (driveTarget);
        tape.setTarget (tapeTarget);
        bias.setTarget (biasTarget);
        mix.setTarget (mixTarget);

        const auto config = makeConfig (oversamplingChoice, filterChoice);
        if (config != currentConfig)
        {
            currentConfig = config;
            engine->requestOversampling (config);
        }
    }

    void process (float* L, float* R, int n) noexcept
    {
        if (mixTarget > 0.0f && ! engine->isWetActive())
        {
            engine->setWetActive (true);
            prerollLeft = engine->getLatencySamples() + static_cast<int> (0.05 * rate);
        }

        for (int start = 0; start < n; start += apd::ControlBlock::kSize)
        {
            const int m = std::min (apd::ControlBlock::kSize, n - start);

            for (int i = 0; i < m; ++i)
            {
                const auto s = static_cast<size_t> (i);
                controls.driveGain[s]  = drive.next();
                controls.saturation[s] = tape.next();
                controls.bias[s]       = bias.next();
                if (prerollLeft > 0)
                {
                    --prerollLeft; // the mix ramp waits until the woken wet chain has settled
                    controls.mix[s] = 0.0;
                }
                else
                {
                    controls.mix[s] = mix.next();
                }
                controls.emphasisDb[s] = kEmphasisDb;
                controls.autoGain[s]   = 1.0; // loudness-matched: Drive changes colour, not level
                controls.outputGain[s] = 1.0;
            }

            float* channels[2] = { L + start, R + start };
            engine->process (channels, 2, m, controls);
        }

        if (mixTarget <= 0.0f && mix.value() <= 0.0f && engine->isWetActive() && engine->isDryMatchIdle())
            engine->setWetActive (false);

        latency.store (engine->getLatencySamples(), std::memory_order_relaxed);
    }

    /** True while tube / tape / oversampler are running (diagnostics, tests, benchmark). */
    bool isWetActive() const noexcept { return engine->isWetActive(); }

    /** Safe to call from any thread. */
    int getLatencySamples() const noexcept { return latency.load (std::memory_order_relaxed); }

    /** Latency a given setting will have once active (for prepareToPlay). */
    static int latencyFor (int oversamplingChoice, int filterChoice) noexcept
    {
        apd::Oversampler os;
        os.configure (makeConfig (oversamplingChoice, filterChoice));
        return os.getLatencySamples();
    }

private:
    static constexpr double kEmphasisDb = 4.0;

    static apd::OversamplingConfig makeConfig (int oversamplingChoice, int filterChoice) noexcept
    {
        apd::OversamplingConfig c;
        c.factor = oversamplingChoice <= 0 ? 1 : (oversamplingChoice == 1 ? 4 : 8);
        c.filter = filterChoice == 1 ? apd::OversamplingFilter::linearPhaseFir : apd::OversamplingFilter::lowLatencyIir;
        return c;
    }

    std::unique_ptr<apd::AnalogEngine> engine; // tens of kB: always on the heap
    apd::ControlBlock controls;
    apd::OversamplingConfig currentConfig;
    LinearSmoother drive, tape, bias, mix;
    float driveTarget = 2.0f, tapeTarget = 0.3f, biasTarget = 0.0f, mixTarget = 1.0f;
    std::atomic<int> latency { 0 };
    double rate = 48000.0;
    int prerollLeft = 0;
};

} // namespace anode::dsp
