#pragma once

#include "DspCommon.h"

namespace anode::dsp
{

/** Sub oscillator one or two octaves below the voice pitch. The square uses PolyBLEP. */
class SubOsc
{
public:
    void start() noexcept { phase = 0.0; }

    /** shape 0 = sine, 1 = square. Adds gain[i] * sub to out. */
    void render (float* out, int n, double incStart, double incEnd, int shape, const float* gain) noexcept
    {
        const double dInc = (incEnd - incStart) / n;
        double inc = incStart;

        for (int i = 0; i < n; ++i)
        {
            float s;
            if (shape == 0)
            {
                s = static_cast<float> (std::sin (kTwoPi * phase));
            }
            else
            {
                double v = phase < 0.5 ? 1.0 : -1.0;
                v += blep (phase, inc);
                double t = phase + 0.5;
                if (t >= 1.0) t -= 1.0;
                v -= blep (t, inc);
                s = static_cast<float> (v) * 0.8f;
            }

            out[i] += s * gain[i];
            phase += inc;
            inc += dInc;
            if (phase >= 1.0) phase -= 1.0;
        }
    }

private:
    static double blep (double t, double dt) noexcept
    {
        if (dt <= 0.0) return 0.0;
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0;
        }
        if (t > 1.0 - dt)
        {
            t = (t - 1.0) / dt;
            return t * t + t + t + 1.0;
        }
        return 0.0;
    }

    double phase = 0.0;
};

/** White or pink noise followed by a one-pole low-pass ("tone"). */
class NoiseGen
{
public:
    void seed (uint32_t s) noexcept { rng.seed (s); }
    void reset() noexcept { b0 = b1 = b2 = b3 = b4 = b5 = b6 = lp = 0.0f; }

    /** type 0 = white, 1 = pink. coefficient: one-pole LP coefficient (0 ... 1]. */
    void render (float* out, int n, int type, float coefficient, const float* gain) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = rng.bipolar();
            float x = w;

            if (type == 1)
            {
                // Paul Kellet's refined pink filter (-3 dB/oct within 0.05 dB above 9 Hz at 44.1 kHz)
                b0 = 0.99886f * b0 + w * 0.0555179f;
                b1 = 0.99332f * b1 + w * 0.0750759f;
                b2 = 0.96900f * b2 + w * 0.1538520f;
                b3 = 0.86650f * b3 + w * 0.3104856f;
                b4 = 0.55000f * b4 + w * 0.5329522f;
                b5 = -0.7616f * b5 - w * 0.0168980f;
                x = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f) * 0.11f;
                b6 = w * 0.115926f;
            }

            lp += coefficient * (x - lp);
            out[i] += lp * gain[i];
        }
    }

private:
    Rng rng;
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, lp = 0;
};

} // namespace anode::dsp
