#pragma once

#include "DspCommon.h"

namespace anode::dsp
{

/** Zero-delay-feedback state-variable filter (trapezoidal integrators, Simper / Zavalishin form).

        g = tan (pi fc / fs),  k = 1 / Q
        a1 = 1 / (1 + g (g + k)),  a2 = g a1,  a3 = g a2
        v3 = v0 - ic2;  v1 = a1 ic1 + a2 v3;  v2 = ic2 + a2 ic1 + a3 v3
        ic1 = 2 v1 - ic1;  ic2 = 2 v2 - ic2
        LP = v2,  BP = v1,  HP = v0 - k v1 - v2

    Unconditionally stable for g > 0 and k > 0, including under audio-rate coefficient changes.
*/
class ZdfSvf
{
public:
    struct Out { float lp, bp, hp; };

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    Out process (float v0, float g, float k) noexcept
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return { v2, v1, v0 - k * v1 - v2 };
    }

private:
    float ic1 = 0.0f, ic2 = 0.0f;
};

enum class FilterType : int { lp12 = 0, lp24, bp12, hp12, count };
inline constexpr const char* kFilterNames[] = { "LP 12", "LP 24", "BP 12", "HP 12" };

/** Stereo voice filter: LP12 / LP24 / BP / HP with pre-filter drive.

    LP24 is two cascaded sections with the Q pair of a 4th-order Butterworth (0.541, 1.307) at
    resonance 0; resonance raises the Q of the second section towards self-oscillation.
    The cutoff is ramped per sample by interpolating g, so envelope sweeps do not zipper.
*/
class VoiceFilter
{
public:
    void reset() noexcept
    {
        for (auto& s : first)  s.reset();
        for (auto& s : second) s.reset();
    }

    static float gFromHz (float hz, double sampleRate) noexcept
    {
        const double fc = clampTo (static_cast<double> (hz), 10.0, 0.45 * sampleRate);
        return static_cast<float> (std::tan (kPi * fc / sampleRate));
    }

    /** resonance 0 ... 1, drive 0 ... 1. */
    void process (float* L, float* R, int n, int type, float gStart, float gEnd, float resonance, float drive) noexcept
    {
        resonance = clampTo (resonance, 0.0f, 1.0f);
        const float r = resonance * resonance * (3.0f - 2.0f * resonance); // smoothstep: finer near the top
        const float kSingle = 1.41421356f * (1.0f - r) + 0.02f * r;          // Q 0.707 -> 50
        const float kFirst  = 1.84775907f;                                   // Q 0.541
        const float kSecond = 0.76536686f * (1.0f - r) + 0.02f * r;          // Q 1.307 -> 50

        const float d = 1.0f + 9.0f * drive * drive;
        const float driveNorm = 1.0f / std::sqrt (d);
        const bool driven = drive > 1.0e-4f;
        const float dg = (gEnd - gStart) / static_cast<float> (n);
        float g = gStart;

        float* io[2] = { L, R };

        for (int i = 0; i < n; ++i)
        {
            for (size_t c = 0; c < 2; ++c)
            {
                float x = io[c][i];
                if (driven) // crossfade keeps drive = 0 exactly linear and the control continuous
                    x += drive * (fastTanh (x * d) * driveNorm * 1.6f - x);

                float y;
                switch (type)
                {
                    case 1:
                    {
                        const float s1 = first[c].process (x, g, kFirst).lp;
                        y = second[c].process (s1, g, kSecond).lp;
                        break;
                    }
                    case 2:  y = first[c].process (x, g, kSingle).bp * kSingle; break; // unity at the peak
                    case 3:  y = first[c].process (x, g, kSingle).hp; break;
                    default: y = first[c].process (x, g, kSingle).lp; break;
                }
                io[c][i] = y;
            }
            g += dg;
        }
    }

private:
    std::array<ZdfSvf, 2> first, second;
};

} // namespace anode::dsp
