#pragma once

#include <vector>

#include "DspCommon.h"

namespace anode::dsp
{

/** Light stereo chorus (one modulated delay per side, LFOs in quadrature) plus M/S width. */
class StereoChorus
{
public:
    /** Allocates the delay lines: call from prepareToPlay only. */
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        int size = 1;
        while (size < static_cast<int> (0.05 * sampleRate) + 8)
            size <<= 1;

        lineL.assign (static_cast<size_t> (size), 0.0f);
        lineR.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;
        writePos = 0;
        phase = 0.0;

        for (auto* s : { &mix, &depth, &width })
            s->prepare (sampleRate);
        mix.snapTo (mix.getTarget());
        depth.snapTo (depth.getTarget());
        width.snapTo (width.getTarget());
    }

    void reset() noexcept
    {
        std::fill (lineL.begin(), lineL.end(), 0.0f);
        std::fill (lineR.begin(), lineR.end(), 0.0f);
    }

    /** mix 0 ... 1, rateHz 0.05 ... 5, depth 0 ... 1, stereoWidth 0 ... 2 (1 = unchanged). */
    void setParameters (float newMix, float rateHz, float newDepth, float stereoWidth) noexcept
    {
        mix.setTarget (clampTo (newMix, 0.0f, 1.0f));
        depth.setTarget (clampTo (newDepth, 0.0f, 1.0f));
        width.setTarget (clampTo (stereoWidth, 0.0f, 2.0f));
        rate = clampTo (rateHz, 0.01f, 10.0f);
    }

    void process (float* L, float* R, int n) noexcept
    {
        if (lineL.empty())
            return;

        const double inc = rate / sampleRate;
        const float size = static_cast<float> (mask + 1);

        for (int i = 0; i < n; ++i)
        {
            const float m = mix.next(), d = depth.next(), w = width.next();
            const float inL = L[i], inR = R[i];
            lineL[static_cast<size_t> (writePos)] = inL;
            lineR[static_cast<size_t> (writePos)] = inR;

            float outL = inL, outR = inR;

            if (m > 0.0f)
            {
                const float modL = static_cast<float> (std::sin (kTwoPi * phase));
                const float modR = static_cast<float> (std::cos (kTwoPi * phase));
                const float base = static_cast<float> (0.012 * sampleRate);
                const float swing = static_cast<float> (0.005 * sampleRate) * d;
                const float wetL = readDelay (lineL, static_cast<float> (writePos) - (base + swing * modL), size);
                const float wetR = readDelay (lineR, static_cast<float> (writePos) - (base + swing * modR), size);
                outL = inL * (1.0f - 0.35f * m) + wetL * 0.7f * m;
                outR = inR * (1.0f - 0.35f * m) + wetR * 0.7f * m;
            }

            const float mid = 0.5f * (outL + outR);
            const float side = 0.5f * (outL - outR) * w;
            L[i] = mid + side;
            R[i] = mid - side;

            writePos = (writePos + 1) & mask;
            phase += inc;
            if (phase >= 1.0) phase -= 1.0;
        }
    }

private:
    float readDelay (const std::vector<float>& line, float position, float size) const noexcept
    {
        if (position < 0.0f) position += size;
        const int i0 = static_cast<int> (position);
        const float f = position - static_cast<float> (i0);
        const float a = line[static_cast<size_t> (i0 & mask)];
        const float b = line[static_cast<size_t> ((i0 + 1) & mask)];
        return a + f * (b - a);
    }

    std::vector<float> lineL, lineR;
    int mask = 0, writePos = 0;
    double sampleRate = 48000.0, phase = 0.0;
    float rate = 0.4f;
    LinearSmoother mix, depth, width;
};

//==================================================================================================
/** Protection limiter with a hard guarantee: |out| < 10^(-0.3/20) = 0.9661 for every input.

    1. Peak follower (1 ms attack, 150 ms release) rides the gain down once peaks pass 0.85.
    2. Soft clipper: linear up to 80 % of the ceiling, tanh knee above, asymptotic to the ceiling.
       It catches whatever the follower's attack lets through - no lookahead, no latency.
    3. NaN / Inf are replaced by silence.
*/
class SoftLimiter
{
public:
    static constexpr float kCeiling = 0.96605088f; // -0.3 dBFS

    void prepare (double sampleRate) noexcept
    {
        attack  = static_cast<float> (1.0 - std::exp (-1.0 / (0.001 * sampleRate)));
        release = static_cast<float> (1.0 - std::exp (-1.0 / (0.150 * sampleRate)));
        envelope = 0.0f;
    }

    void reset() noexcept { envelope = 0.0f; }

    static float softClip (float x) noexcept
    {
        constexpr float knee = 0.8f * kCeiling;
        constexpr float span = kCeiling - knee;
        const float a = std::abs (x);
        if (a <= knee)
            return x;
        const float y = knee + span * std::tanh ((a - knee) / span);
        return std::copysign (std::min (y, kCeiling * 0.99999f), x);
    }

    /** Returns the number of non-finite samples that were replaced. */
    int process (float* L, float* R, int n) noexcept
    {
        int faults = 0;

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (! std::isfinite (l)) { l = 0.0f; ++faults; }
            if (! std::isfinite (r)) { r = 0.0f; ++faults; }

            const float peak = std::max (std::abs (l), std::abs (r));
            envelope += (peak > envelope ? attack : release) * (peak - envelope);
            const float gain = envelope > kThreshold ? kThreshold / envelope : 1.0f;
            gainReduction = gain;

            L[i] = softClip (l * gain);
            R[i] = softClip (r * gain);
        }

        return faults;
    }

    float getGain() const noexcept { return gainReduction; }

private:
    static constexpr float kThreshold = 0.85f;
    float attack = 0.02f, release = 0.0001f, envelope = 0.0f, gainReduction = 1.0f;
};

} // namespace anode::dsp
