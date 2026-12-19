#pragma once

// Anode DSP core: small shared utilities. JUCE-independent, header-only, C++17.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#if defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
 #include <xmmintrin.h>
#endif

namespace anode::dsp
{

inline constexpr double kPi    = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;

template <typename T>
inline T clampTo (T x, T lo, T hi) noexcept { return std::min (std::max (x, lo), hi); }

/** Pade approximant of tanh, exact limits at |x| = 3, monotonic, max error ~2 %. */
inline float fastTanh (float x) noexcept
{
    if (x > 3.0f)  return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline double noteToHz (double note) noexcept { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }
inline float  dbToGain (float db) noexcept    { return std::pow (10.0f, db * 0.05f); }

/** xorshift32: deterministic, allocation-free, good enough for audio noise and random phases. */
struct Rng
{
    uint32_t state = 0x9E3779B9u;

    void seed (uint32_t s) noexcept { state = s != 0 ? s : 0x9E3779B9u; }

    uint32_t next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    float uniform01() noexcept { return static_cast<float> (next() >> 8) * (1.0f / 16777216.0f); }
    float bipolar() noexcept   { return uniform01() * 2.0f - 1.0f; }
};

/** Linear ramp to the target over a fixed time (default 30 ms). No allocation, no branches on
    the steady state beyond one compare. */
class LinearSmoother
{
public:
    void prepare (double sampleRate, double seconds = 0.03) noexcept
    {
        rampLength = std::max (1, static_cast<int> (sampleRate * seconds));
        remaining = 0;
        current = target;
    }

    void snapTo (float v) noexcept
    {
        current = target = v;
        remaining = 0;
    }

    void setTarget (float t) noexcept
    {
        if (t == target)
            return;

        target = t;
        remaining = rampLength;
        step = (target - current) / static_cast<float> (rampLength);
    }

    float next() noexcept
    {
        if (remaining > 0)
        {
            current += step;
            if (--remaining == 0)
                current = target;
        }
        return current;
    }

    float advance (int n) noexcept
    {
        if (remaining > 0)
        {
            if (n >= remaining)
            {
                current = target;
                remaining = 0;
            }
            else
            {
                current += step * static_cast<float> (n);
                remaining -= n;
            }
        }
        return current;
    }

    float value() const noexcept     { return current; }
    float getTarget() const noexcept { return target; }
    bool  isRamping() const noexcept { return remaining > 0; }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int rampLength = 1440, remaining = 0;
};

/** Flush-to-zero / denormals-are-zero for the current thread, restored on destruction.
    The plug-in uses juce::ScopedNoDenormals; this one exists so that headless tests and
    benchmarks run under identical floating-point conditions. */
class ScopedFlushDenormals
{
public:
    ScopedFlushDenormals() noexcept
    {
       #if defined(__aarch64__)
        asm volatile ("mrs %0, fpcr" : "=r"(saved));
        const uint64_t flushed = saved | (uint64_t (1) << 24); // FZ
        asm volatile ("msr fpcr, %0" :: "r"(flushed));
       #elif defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
        saved = _mm_getcsr();
        _mm_setcsr (static_cast<unsigned> (saved) | 0x8040u); // FTZ | DAZ
       #endif
    }

    ~ScopedFlushDenormals()
    {
       #if defined(__aarch64__)
        asm volatile ("msr fpcr, %0" :: "r"(saved));
       #elif defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
        _mm_setcsr (static_cast<unsigned> (saved));
       #endif
    }

    ScopedFlushDenormals (const ScopedFlushDenormals&) = delete;
    ScopedFlushDenormals& operator= (const ScopedFlushDenormals&) = delete;

private:
    uint64_t saved = 0;
};

/** In-place iterative radix-2 complex FFT. n must be a power of two. The inverse transform is
    scaled by 1/n. Used only off the audio thread (wavetable building, tests). */
inline void fftInPlace (double* re, double* im, int n, bool inverse) noexcept
{
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;

        if (i < j)
        {
            std::swap (re[i], re[j]);
            std::swap (im[i], im[j]);
        }
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const double angle = (inverse ? kTwoPi : -kTwoPi) / static_cast<double> (len);
        const int half = len / 2;

        for (int k = 0; k < half; ++k)
        {
            // Direct twiddles (no recurrence) keep the error at the 1e-15 level for n = 8192.
            const double wr = std::cos (angle * k), wi = std::sin (angle * k);

            for (int i = 0; i < n; i += len)
            {
                const int a = i + k, b = a + half;
                const double tr = re[b] * wr - im[b] * wi;
                const double ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }

    if (inverse)
    {
        const double s = 1.0 / static_cast<double> (n);
        for (int i = 0; i < n; ++i)
        {
            re[i] *= s;
            im[i] *= s;
        }
    }
}

/** Single-producer / single-consumer scope tap. The audio thread writes, the UI reads the most
    recent samples. Every element is an atomic (relaxed), so a torn read can at worst show a
    sample from the next lap - never undefined behaviour. */
class ScopeBuffer
{
public:
    static constexpr int kSize = 4096; // power of two

    void push (float x) noexcept
    {
        const int w = writeIndex.load (std::memory_order_relaxed);
        data[static_cast<size_t> (w)].store (x, std::memory_order_relaxed);
        writeIndex.store ((w + 1) & (kSize - 1), std::memory_order_release);
    }

    /** Copies the newest `count` samples, oldest first. */
    void readLatest (float* dest, int count) const noexcept
    {
        count = std::min (count, kSize);
        const int w = writeIndex.load (std::memory_order_acquire);
        for (int i = 0; i < count; ++i)
            dest[i] = data[static_cast<size_t> ((w - count + i) & (kSize - 1))].load (std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<float>, kSize> data {};
    std::atomic<int> writeIndex { 0 };
};

} // namespace anode::dsp
