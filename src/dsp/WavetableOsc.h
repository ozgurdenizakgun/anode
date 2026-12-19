#pragma once

#include "Wavetable.h"
#include "thermion/HalfBandFilters.h"

namespace anode::dsp
{

enum class WarpMode : int { off = 0, bend, sync, mirror, asym, count };
inline constexpr const char* kWarpNames[] = { "Off", "Bend", "Sync", "Mirror", "Asym" };

/** Phase distortion applied before the table lookup. The per-block constants are computed once
    in the constructor, so the per-sample work is one pow (Bend) or a few multiply-adds. */
struct WarpShape
{
    WarpShape (int warpMode, float amount) noexcept : mode (warpMode), a (static_cast<double> (amount))
    {
        bendExponent = std::exp2 (-3.0 * a);
        bendExponentF = static_cast<float> (bendExponent);
        syncRatio = 1.0 + 7.0 * a;
        asymSplit = 0.5 - 0.48 * a;
        asymLo = 0.5 / asymSplit;
        asymHi = 0.5 / (1.0 - asymSplit);
    }

    double operator() (double ph) const noexcept
    {
        switch (mode)
        {
            case 1: // bend: power curve pushes the waveform towards the start of the cycle
                // single precision: 7-lane 4x Bend 261 -> 201 ns per sample (Apple M6); the table is read at
                // float precision anyway (measured: aliasing figures unchanged, see RESULTS.md)
                return static_cast<double> (std::exp2 (bendExponentF * std::log2 (static_cast<float> (ph))));
            case 2: // sync: slave phase runs 1 ... 8 times faster and wraps
            {
                const double p = ph * syncRatio;
                return p - std::floor (p);
            }
            case 3: // mirror: crossfade towards "forwards, then backwards"
            {
                const double m = ph < 0.5 ? 2.0 * ph : 2.0 - 2.0 * ph;
                return std::min (ph + a * (m - ph), 0.999999);
            }
            case 4: // asym: first half of the table squeezed into a shorter part of the cycle
                return ph < asymSplit ? ph * asymLo : 0.5 + (ph - asymSplit) * asymHi;
            default:
                return ph;
        }
    }

    int mode;
    double a, bendExponent = 1.0, syncRatio = 1.0, asymSplit = 0.5, asymLo = 1.0, asymHi = 1.0;
    float bendExponentF = 1.0f;
};

inline double warpPhase (double ph, int mode, float amount) noexcept { return WarpShape (mode, amount) (ph); }

/** Upper bound of the local playback speed caused by the warp, used to pick a duller mip level
    so that warping does not reintroduce aliasing. */
inline double warpSpeed (int mode, float amount) noexcept
{
    switch (mode)
    {
        case 1: return 1.0 + 3.0 * amount;
        case 2: return 1.0 + 7.0 * amount;
        case 3: return 1.0 + amount;
        case 4: return 0.5 / (0.5 - 0.48 * amount);
        default: return 1.0;
    }
}

struct OscRenderParams
{
    const Wavetable* table = nullptr;
    float  frame = 0.0f;            // 0 ... 63
    int    warpMode = 0;
    float  warpAmount = 0.0f;
    int    unison = 1;              // 1 ... 7
    float  detune = 0.0f;           // 0 ... 1  (-> +-50 cents, quadratic)
    float  width = 0.0f;            // 0 ... 1  stereo spread of the unison lanes
    float  pan = 0.0f;              // -1 ... 1
    double incStart = 0.0, incEnd = 0.0; // fundamental in cycles / sample, ramped across the block
    double limitNorm = 0.5;         // highest permitted partial in cycles / sample
    const float* gain = nullptr;    // per-sample gain (already includes level, ramped)
};

/** Wavetable oscillator with up to 7 detuned, panned unison lanes. Per-voice state only.

    Warp (phase distortion) creates new partials after the band-limited mip read, so whenever the
    warp mode is not Off the lanes are rendered at 4x and decimated with two polyphase IIR
    half-band stages (the same elliptic designs as Thermion's low-latency oversampler). The IIR
    decimator adds a few samples of phase delay to this oscillator only; the plugin's reported
    latency does not change. Switching between paths (Off <-> any warp, or one warp mode to
    another) crossfades the old and new path over kCrossfade samples. All state is fixed-size. */
class WavetableOsc
{
public:
    static constexpr int kMaxUnison = 7;
    static constexpr int kMaxBlock = 16;
    static constexpr int kOversampling = 4;
    static constexpr int kCrossfade = 64;
    /** Highest partial rendered inside the 4x path, relative to the base rate (26.4 kHz at 48 kHz):
        what lies above ~0.5 fs is removed by the decimator, partials in its transition band can
        only fold to above ~0.45 fs. */
    static constexpr double kOsLimitBase = 0.55;

    void start (Rng& rng, bool randomPhase, int warpMode = 0) noexcept
    {
        for (auto& p : phase)
            p = randomPhase ? static_cast<double> (rng.uniform01()) : 0.0;
        mode = warpMode;
        lastAmount = 0.0f;
        crossfadeLeft = 0;
        decimator.reset();
    }

    /** Adds n (<= kMaxBlock) samples to L / R. */
    void render (const OscRenderParams& p, float* L, float* R, int n) noexcept
    {
        if (p.table == nullptr || n <= 0)
            return;
        n = std::min (n, kMaxBlock);

        if (p.warpMode != mode)
        {
            if (crossfadeLeft <= 0) // keep the sound that is playing now as the outgoing path
            {
                oldMode = mode;
                oldAmount = lastAmount;
                oldPhase = phase;
                oldDecimator = decimator;
                crossfadeLeft = kCrossfade;
            }
            if (p.warpMode != 0 && mode == 0)
                decimator.reset();
            mode = p.warpMode;
        }
        lastAmount = p.warpAmount;

        if (crossfadeLeft <= 0)
        {
            renderPath (p, mode, p.warpAmount, phase, decimator, p.gain, L, R, n);
            return;
        }

        float gIn[kMaxBlock], gOut[kMaxBlock];
        for (int i = 0; i < n; ++i)
        {
            const float t = clampTo (1.0f - static_cast<float> (crossfadeLeft - i - 1) / kCrossfade, 0.0f, 1.0f);
            gIn[i]  = p.gain[i] * t;
            gOut[i] = p.gain[i] * (1.0f - t);
        }
        renderPath (p, mode, p.warpAmount, phase, decimator, gIn, L, R, n);
        renderPath (p, oldMode, oldAmount, oldPhase, oldDecimator, gOut, L, R, n);
        crossfadeLeft -= n;
    }

    bool isOversampling() const noexcept { return mode != 0; }

private:
    using Phases = std::array<double, kMaxUnison>;

    struct Decimator
    {
        std::array<apd::HalfBandIir, 2> stage4to2, stage2to1; // [channel]
        void reset() noexcept
        {
            for (auto& s : stage4to2) s.reset();
            for (auto& s : stage2to1) s.reset();
        }
    };

    static const apd::HalfBandIirDesign& design2to1() noexcept
    {
        static const apd::HalfBandIirDesign d = [] { apd::HalfBandIirDesign x; x.design (10, 0.0465); return x; }();
        return d;
    }
    static const apd::HalfBandIirDesign& design4to2() noexcept
    {
        static const apd::HalfBandIirDesign d = [] { apd::HalfBandIirDesign x; x.design (4, 0.2733); return x; }();
        return d;
    }

public:
    /** Builds the shared half-band designs (call once outside the audio thread). */
    static void prepareShared() noexcept { (void) design2to1(); (void) design4to2(); }

private:
    void renderPath (const OscRenderParams& p, int warpMode, float warpAmount, Phases& ph, Decimator& dec,
                     const float* gain, float* L, float* R, int n) noexcept
    {
        if (warpMode == 0)
        {
            renderLanes (p, 0, 0.0f, ph, p.incStart, p.incEnd, 0.49, p.limitNorm, gain, L, R, n);
            return;
        }

        constexpr int k = kOversampling;
        float hiL[kMaxBlock * k] {}, hiR[kMaxBlock * k] {};
        const double osLimit = std::min (p.limitNorm, kOsLimitBase) / k;
        renderLanes (p, warpMode, warpAmount, ph, p.incStart / k, p.incEnd / k, 0.49 / k, osLimit, nullptr, hiL, hiR, n * k);

        double bufL[kMaxBlock * k], bufR[kMaxBlock * k], midL[kMaxBlock * 2], midR[kMaxBlock * 2], outL[kMaxBlock], outR[kMaxBlock];
        for (int i = 0; i < n * k; ++i)
        {
            bufL[i] = hiL[i];
            bufR[i] = hiR[i];
        }
        dec.stage4to2[0].down (design4to2(), bufL, n * 2, midL);
        dec.stage4to2[1].down (design4to2(), bufR, n * 2, midR);
        dec.stage2to1[0].down (design2to1(), midL, n, outL);
        dec.stage2to1[1].down (design2to1(), midR, n, outR);

        for (int i = 0; i < n; ++i)
        {
            L[i] += static_cast<float> (outL[i]) * gain[i];
            R[i] += static_cast<float> (outR[i]) * gain[i];
        }
    }

    /** Adds n samples of all unison lanes. warpMode 0 applies `gain`; warped lanes are unity gain. */
    static void renderLanes (const OscRenderParams& p, int warpMode, float warpAmount, Phases& phases,
                             double incStart, double incEnd, double maxInc, double limitNorm, const float* gain,
                             float* L, float* R, int n) noexcept
    {
        const int lanes = clampTo (p.unison, 1, kMaxUnison);
        const float norm = 1.0f / std::sqrt (static_cast<float> (lanes));
        const double speed = warpSpeed (warpMode, warpAmount);
        const double maxCents = 50.0 * static_cast<double> (p.detune * p.detune);
        const double invN = 1.0 / n;

        for (int k = 0; k < lanes; ++k)
        {
            const double offset = lanes == 1 ? 0.0 : 2.0 * k / double (lanes - 1) - 1.0;
            const double ratio = std::exp2 (offset * maxCents / 1200.0);
            const double i0 = std::min (incStart * ratio, maxInc);
            const double i1 = std::min (incEnd * ratio, maxInc);
            const int level = Wavetable::chooseLevel (std::max (i0, i1) * speed, limitNorm);

            const float lanePan = clampTo (p.pan + static_cast<float> (offset) * p.width, -1.0f, 1.0f);
            const float angle = (lanePan + 1.0f) * static_cast<float> (kPi * 0.25);
            const float gl = std::cos (angle) * norm, gr = std::sin (angle) * norm;

            double ph = phases[static_cast<size_t> (k)];
            const double dInc = (i1 - i0) * invN;
            double inc = i0;

            if (warpMode == 0) // plain path: identical inner loop to v1
            {
                for (int i = 0; i < n; ++i)
                {
                    const float s = p.table->read (level, p.frame, ph) * gain[i];
                    L[i] += s * gl;
                    R[i] += s * gr;
                    ph += inc;
                    inc += dInc;
                    if (ph >= 1.0) ph -= 1.0;
                }
            }
            else // 4x path: unity gain, applied after decimation
            {
                const WarpShape warp (warpMode, warpAmount);
                for (int i = 0; i < n; ++i)
                {
                    const float s = p.table->read (level, p.frame, warp (ph));
                    L[i] += s * gl;
                    R[i] += s * gr;
                    ph += inc;
                    inc += dInc;
                    if (ph >= 1.0) ph -= 1.0;
                }
            }

            phases[static_cast<size_t> (k)] = ph;
        }
    }

    Phases phase {}, oldPhase {};
    Decimator decimator, oldDecimator;
    int mode = 0, oldMode = 0, crossfadeLeft = 0;
    float lastAmount = 0.0f, oldAmount = 0.0f;
};

} // namespace anode::dsp
