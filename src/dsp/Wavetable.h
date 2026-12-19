#pragma once

#include <complex>
#include <string>
#include <vector>

#include "DspCommon.h"

#ifndef ANODE_WT_POINTS_PER_HARMONIC
 #define ANODE_WT_POINTS_PER_HARMONIC 32
#endif
#ifndef ANODE_WT_MAX_STORED
 #define ANODE_WT_MAX_STORED 4096
#endif
#ifndef ANODE_WT_HERMITE
 #define ANODE_WT_HERMITE 1
#endif

namespace anode::dsp
{

/** 64-frame wavetable with one band-limited mip level per octave.

    Level L keeps the harmonics 1 ... H_L, H_L = min (1023, 1024 >> L), i.e. 1023, 512, 256 ... 1.
    Source frames are 2048-sample single cycles. Each level is *stored* with 32 points per period
    of its highest harmonic (capped at 4096, floor 64) and read with 4-point Hermite interpolation:
    measured in tests/dsp_tests.cpp, plain linear interpolation at 8 points per harmonic left
    interpolation images at -52 dB, this layout reaches -87 dB (saw, 20 Hz - 18 kHz, 48 kHz).
    Cost: ~5.3 MB per table.

    The playback rule (chooseLevel) picks the richest level whose highest harmonic stays below
    `limit`. With limit = max (fs/2, fs - 18 kHz) partials may exceed Nyquist, but their mirror
    images can only land above 18 kHz - the usual trade-off that keeps the top octave bright.
    Memory is allocated only in the constructor; reading is lock- and allocation-free.
*/
class Wavetable
{
public:
    static constexpr int kFrames      = 64;
    static constexpr int kBaseSize    = 2048;
    static constexpr int kMaxHarmonic = 1023;
    static constexpr int kNumLevels   = 11;
    static constexpr int kPointsPerHarmonic = ANODE_WT_POINTS_PER_HARMONIC;
    static constexpr int kMaxStoredSize     = ANODE_WT_MAX_STORED;
    static constexpr int kGuard = 3; // x[N-1] before the row, x[0], x[1] after it (4-point Hermite)

    Wavetable()
    {
        int offset = 0;
        for (int l = 0; l < kNumLevels; ++l)
        {
            const int size = clampTo (kPointsPerHarmonic * (1024 >> l), 64, kMaxStoredSize);
            sizes[static_cast<size_t> (l)] = size;
            offsets[static_cast<size_t> (l)] = offset;
            offset += kFrames * (size + kGuard);
        }
        data.assign (static_cast<size_t> (offset), 0.0f);
    }

    static constexpr int harmonicsAt (int level) noexcept
    {
        return (1024 >> level) < kMaxHarmonic ? (1024 >> level) : kMaxHarmonic;
    }

    int sizeAt (int level) const noexcept { return sizes[static_cast<size_t> (level)]; }

    /** Sample memory of one table in bytes (the object itself adds a few hundred). */
    std::size_t bytes() const noexcept { return data.size() * sizeof (float); }

    /** incEff: fundamental in cycles per sample (times any warp speed-up);
        limitNorm: highest permitted partial in cycles per sample. */
    static int chooseLevel (double incEff, double limitNorm) noexcept
    {
        if (incEff <= 0.0)
            return 0;

        const double maxHarmonic = limitNorm / incEff;
        for (int l = 0; l < kNumLevels; ++l)
            if (static_cast<double> (harmonicsAt (l)) <= maxHarmonic)
                return l;

        return kNumLevels - 1;
    }

    /** frame: 0 ... kFrames - 1 (fractional), phase: [0, 1). 4-point Hermite in time,
        linear between the two neighbouring frames. */
    float read (int level, float frame, double phase) const noexcept
    {
        const auto l = static_cast<size_t> (level);
        const int size = sizes[l];
        const int stride = size + kGuard;
        const float* base = data.data() + offsets[l];

        int f0 = static_cast<int> (frame);
        f0 = clampTo (f0, 0, kFrames - 2);
        const float ff = clampTo (frame - static_cast<float> (f0), 0.0f, 1.0f);

        const double x = phase * static_cast<double> (size);
        int i = static_cast<int> (x);
        i = clampTo (i, 0, size - 1);
        const float t = static_cast<float> (x - static_cast<double> (i));

        const float* a = base + f0 * stride + i; // a[0] = x[i - 1] thanks to the leading guard
        const float* b = a + stride;
       #if ANODE_WT_HERMITE
        const float sa = hermite (a, t);
        const float sb = hermite (b, t);
       #else
        const float sa = a[1] + t * (a[2] - a[1]);
        const float sb = b[1] + t * (b[2] - b[1]);
       #endif
        return sa + ff * (sb - sa);
    }

    static float hermite (const float* p, float t) noexcept
    {
        const float c1 = 0.5f * (p[2] - p[0]);
        const float c2 = p[0] - 2.5f * p[1] + 2.0f * p[2] - 0.5f * p[3];
        const float c3 = 0.5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
        return ((c3 * t + c2) * t + c1) * t + p[1];
    }

    /** Pointer to x[0] of a frame row; x[-1], x[N] and x[N + 1] are valid guard samples. */
    float* frameData (int level, int frame) noexcept
    {
        const auto l = static_cast<size_t> (level);
        return data.data() + offsets[l] + frame * (sizes[l] + kGuard) + 1;
    }

    const float* frameData (int level, int frame) const noexcept
    {
        const auto l = static_cast<size_t> (level);
        return data.data() + offsets[l] + frame * (sizes[l] + kGuard) + 1;
    }

    std::string name;

private:
    std::array<int, kNumLevels> sizes {}, offsets {};
    std::vector<float> data;
};

//==================================================================================================
/** Builders. They allocate and run FFTs, so they belong on a background or message thread. */
namespace WavetableBuilder
{
    /** c[k], k = 0 ... 1023, with x(t) = 2 Re sum_{k>=1} c[k] exp (i 2 pi k t). c[0] is ignored (no DC). */
    using Spectrum = std::vector<std::complex<double>>;

    inline void fromSpectra (Wavetable& wt, const std::vector<Spectrum>& spectra)
    {
        std::vector<double> re, im;

        for (int f = 0; f < Wavetable::kFrames; ++f)
        {
            const auto& c = spectra[static_cast<size_t> (std::min<int> (f, static_cast<int> (spectra.size()) - 1))];
            double scale = 1.0;

            for (int l = 0; l < Wavetable::kNumLevels; ++l)
            {
                const int n = wt.sizeAt (l);
                const int h = std::min ({ Wavetable::harmonicsAt (l), n / 2 - 1, static_cast<int> (c.size()) - 1 });
                re.assign (static_cast<size_t> (n), 0.0);
                im.assign (static_cast<size_t> (n), 0.0);

                for (int k = 1; k <= h; ++k)
                {
                    const auto v = c[static_cast<size_t> (k)] * static_cast<double> (n);
                    re[static_cast<size_t> (k)] = v.real();
                    im[static_cast<size_t> (k)] = v.imag();
                    re[static_cast<size_t> (n - k)] = v.real();
                    im[static_cast<size_t> (n - k)] = -v.imag();
                }

                fftInPlace (re.data(), im.data(), n, true);

                if (l == 0)
                {
                    // Per-frame peak normalisation on the full-bandwidth level, shared by all levels.
                    double peak = 0.0;
                    for (int i = 0; i < n; ++i)
                        peak = std::max (peak, std::abs (re[static_cast<size_t> (i)]));
                    scale = peak > 1.0e-9 ? 1.0 / peak : 0.0;
                }

                float* row = wt.frameData (l, f);
                for (int i = 0; i < n; ++i)
                    row[i] = static_cast<float> (re[static_cast<size_t> (i)] * scale);
                row[-1] = row[n - 1];
                row[n] = row[0];
                row[n + 1] = row[1];
            }
        }
    }

    /** samples: numFrames consecutive single-cycle frames of frameLength (power of two, >= 2048).
        Fewer than 64 source frames are spread over the table by spectral (= time-domain) crossfades. */
    inline void fromFrames (Wavetable& wt, const std::vector<float>& samples, int frameLength, int numFrames)
    {
        numFrames = std::max (1, numFrames);
        std::vector<Spectrum> source (static_cast<size_t> (numFrames), Spectrum (1024));
        std::vector<double> re (static_cast<size_t> (frameLength)), im (static_cast<size_t> (frameLength));

        for (int f = 0; f < numFrames; ++f)
        {
            for (int i = 0; i < frameLength; ++i)
            {
                re[static_cast<size_t> (i)] = samples[static_cast<size_t> (f * frameLength + i)];
                im[static_cast<size_t> (i)] = 0.0;
            }

            fftInPlace (re.data(), im.data(), frameLength, false);

            for (int k = 1; k < 1024 && k < frameLength / 2; ++k)
                source[static_cast<size_t> (f)][static_cast<size_t> (k)]
                    = std::complex<double> (re[static_cast<size_t> (k)], im[static_cast<size_t> (k)]) / static_cast<double> (frameLength);
        }

        std::vector<Spectrum> frames (Wavetable::kFrames, Spectrum (1024));

        for (int f = 0; f < Wavetable::kFrames; ++f)
        {
            const double pos = numFrames == 1 ? 0.0 : f * (numFrames - 1) / double (Wavetable::kFrames - 1);
            const int i0 = std::min (static_cast<int> (pos), numFrames - 1);
            const int i1 = std::min (i0 + 1, numFrames - 1);
            const double t = pos - i0;

            for (size_t k = 0; k < 1024; ++k)
                frames[static_cast<size_t> (f)][k] = (1.0 - t) * source[static_cast<size_t> (i0)][k] + t * source[static_cast<size_t> (i1)][k];
        }

        fromSpectra (wt, frames);
    }

    //----------------------------------------------------------------------------------------------
    inline constexpr int kNumBuiltins = 8;
    inline const char* const kBuiltinNames[kNumBuiltins] = {
        "Basic Shapes", "PWM", "Saw Sync", "Harmonic Sweep", "FM Glass", "Vowel Formants", "Sine Fold", "Thermion Tube"
    };

    inline double frac (double x) noexcept { return x - std::floor (x); }

    /** Generates a time-domain table at 8192 samples per frame; the FFT then discards everything
        above harmonic 1023, so naive discontinuities do not alias into the stored table. */
    template <typename Fn>
    inline void fromFunction (Wavetable& wt, Fn&& fn)
    {
        constexpr int len = 8192;
        std::vector<float> samples (static_cast<size_t> (len * Wavetable::kFrames));

        for (int f = 0; f < Wavetable::kFrames; ++f)
        {
            const double t = f / double (Wavetable::kFrames - 1);
            for (int i = 0; i < len; ++i)
                samples[static_cast<size_t> (f * len + i)] = static_cast<float> (fn (t, i / double (len)));
        }

        fromFrames (wt, samples, len, Wavetable::kFrames);
    }

    /** Additive table from sine amplitudes a[h] (h = 1 ...). */
    template <typename Fn>
    inline void fromHarmonics (Wavetable& wt, int maxHarmonic, Fn&& amplitude)
    {
        std::vector<Spectrum> frames (Wavetable::kFrames, Spectrum (1024));

        for (int f = 0; f < Wavetable::kFrames; ++f)
        {
            const double t = f / double (Wavetable::kFrames - 1);
            for (int h = 1; h <= maxHarmonic && h < 1024; ++h)
                frames[static_cast<size_t> (f)][static_cast<size_t> (h)] = std::complex<double> (0.0, -0.5 * amplitude (t, h));
        }

        fromSpectra (wt, frames);
    }

    inline void builtin (Wavetable& wt, int index)
    {
        index = clampTo (index, 0, kNumBuiltins - 1);
        wt.name = kBuiltinNames[index];

        switch (index)
        {
            case 0: // sine -> triangle -> saw -> square
                fromFunction (wt, [] (double t, double x)
                {
                    const double shapes[4] = {
                        std::sin (kTwoPi * x),
                        x < 0.25 ? 4.0 * x : (x < 0.75 ? 2.0 - 4.0 * x : 4.0 * x - 4.0),
                        2.0 * frac (x + 0.5) - 1.0,
                        x < 0.5 ? 1.0 : -1.0
                    };
                    const double s = t * 3.0;
                    const int i = std::min (static_cast<int> (s), 2);
                    const double w = s - i;
                    return (1.0 - w) * shapes[i] + w * shapes[i + 1];
                });
                break;

            case 1: // pulse width 50 % -> 4 %
                fromFunction (wt, [] (double t, double x) { return x < 0.5 - 0.46 * t ? 1.0 : -1.0; });
                break;

            case 2: // hard-sync saw, slave ratio 1 -> 8
                fromFunction (wt, [] (double t, double x) { return 2.0 * frac (x * (1.0 + 7.0 * t)) - 1.0; });
                break;

            case 3: // harmonics fade in one by one (1 -> 64)
                fromHarmonics (wt, 64, [] (double t, int h)
                {
                    const double count = 1.0 + 63.0 * t;
                    return clampTo (count - h + 1.0, 0.0, 1.0) / std::pow (static_cast<double> (h), 0.8);
                });
                break;

            case 4: // two-operator FM, modulator 3:1, index 0 -> 7
                fromFunction (wt, [] (double t, double x)
                {
                    return std::sin (kTwoPi * x + 7.0 * t * std::sin (kTwoPi * 3.0 * x));
                });
                break;

            case 5: // A - E - I - O - U formant morph on a 110 Hz harmonic grid
            {
                static constexpr double formants[5][3] = {
                    { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 }
                };
                fromHarmonics (wt, 96, [] (double t, int h)
                {
                    const double s = t * 4.0;
                    const int i = std::min (static_cast<int> (s), 3);
                    const double w = s - i;
                    const double gains[3] = { 1.0, 0.55, 0.3 };
                    const double widths[3] = { 90.0, 110.0, 150.0 };
                    const double f = 110.0 * h;
                    double a = 0.015 / h;
                    for (int k = 0; k < 3; ++k)
                    {
                        const double centre = (1.0 - w) * formants[i][k] + w * formants[i + 1][k];
                        const double d = (f - centre) / widths[k];
                        a += gains[k] * std::exp (-0.5 * d * d);
                    }
                    return (h & 1) ? a : -a;
                });
                break;
            }

            case 6: // sine wavefolder
                fromFunction (wt, [] (double t, double x)
                {
                    return std::sin (kPi * (0.5 + 5.5 * t) * std::sin (kTwoPi * x));
                });
                break;

            default: // asymmetric tube-like saturation of a sine, drive 1 -> 15
                fromFunction (wt, [] (double t, double x)
                {
                    const double g = 1.0 + 14.0 * t, bias = 0.35;
                    return std::tanh (g * (std::sin (kTwoPi * x) + bias)) - std::tanh (g * bias);
                });
                break;
        }
    }
} // namespace WavetableBuilder

} // namespace anode::dsp
