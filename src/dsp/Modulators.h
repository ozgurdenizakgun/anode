#pragma once

#include "DspCommon.h"

namespace anode::dsp
{

/** Analog-style ADSR (exponential segments towards overshooting targets, after Nigel Redmon).
    A new gate restarts the attack from the current level, so retriggers never click. */
class Adsr
{
public:
    enum class Stage { idle, attack, decay, sustain, release };

    void setSampleRate (double sr) noexcept
    {
        sampleRate = sr;
        cacheA = cacheD = cacheR = -1.0f;
    }

    /** Times in seconds, sustain 0 ... 1. Coefficients are only recomputed when a value changes. */
    void setParameters (float a, float d, float s, float r) noexcept
    {
        sustain = clampTo (s, 0.0f, 1.0f);

        if (a != cacheA) { cacheA = a; attackCoef  = coefficient (a, kAttackRatio); }
        if (d != cacheD) { cacheD = d; decayCoef   = coefficient (d, kDecayRatio); }
        if (r != cacheR) { cacheR = r; releaseCoef = coefficient (r, kDecayRatio); }

        attackBase  = (1.0f + kAttackRatio) * (1.0f - attackCoef);
        decayBase   = (sustain - kDecayRatio) * (1.0f - decayCoef);
        releaseBase = -kDecayRatio * (1.0f - releaseCoef);
    }

    void gateOn() noexcept   { stage = Stage::attack; }
    void gateOff() noexcept  { if (stage != Stage::idle) stage = Stage::release; }
    void reset() noexcept    { stage = Stage::idle; level = 0.0f; }

    float next() noexcept
    {
        switch (stage)
        {
            case Stage::attack:
                level = attackBase + level * attackCoef;
                if (level >= 1.0f) { level = 1.0f; stage = Stage::decay; }
                break;
            case Stage::decay:
                level = decayBase + level * decayCoef;
                if (level <= sustain) { level = sustain; stage = Stage::sustain; }
                break;
            case Stage::sustain:
                level = sustain; // follows sustain changes immediately (sustain is smoothed upstream)
                break;
            case Stage::release:
                level = releaseBase + level * releaseCoef;
                if (level <= 1.0e-5f) { level = 0.0f; stage = Stage::idle; }
                break;
            case Stage::idle:
            default:
                break;
        }
        return level;
    }

    float advance (int n) noexcept
    {
        for (int i = 0; i < n; ++i)
            next();
        return level;
    }

    float value() const noexcept     { return level; }
    bool  isActive() const noexcept  { return stage != Stage::idle; }
    Stage getStage() const noexcept  { return stage; }

private:
    static constexpr float kAttackRatio = 0.3f;
    static constexpr float kDecayRatio  = 0.0001f;

    float coefficient (float seconds, float ratio) const noexcept
    {
        const double samples = std::max (1.0, static_cast<double> (seconds) * sampleRate);
        return static_cast<float> (std::exp (-std::log ((1.0 + ratio) / ratio) / samples));
    }

    double sampleRate = 48000.0;
    Stage stage = Stage::idle;
    float level = 0.0f, sustain = 1.0f;
    float attackCoef = 0, decayCoef = 0, releaseCoef = 0;
    float attackBase = 0, decayBase = 0, releaseBase = 0;
    float cacheA = -1, cacheD = -1, cacheR = -1;
};

//==================================================================================================
enum class LfoShape : int { sine = 0, triangle, sawUp, sawDown, square, sampleHold, count };
inline constexpr const char* kLfoShapeNames[] = { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H" };

/** Host-sync divisions, slowest first; value = length of one LFO cycle in quarter notes. */
inline constexpr int kNumDivisions = 15;
inline constexpr const char* kDivisionNames[kNumDivisions] = {
    "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4.", "1/2T", "1/4", "1/8.", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32"
};
inline constexpr double kDivisionBeats[kNumDivisions] = {
    32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 0.75, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125
};

/** Bipolar LFO evaluated at control rate. */
class Lfo
{
public:
    void seed (uint32_t s) noexcept { rng.seed (s); held = rng.bipolar(); }

    void setPhase (double p) noexcept
    {
        p -= std::floor (p);
        if (p < phase) // wrapped: S&H must pick a new value as if it had run through
            held = rng.bipolar();
        phase = p;
    }

    double getPhase() const noexcept { return phase; }

    static float shapeAt (int shape, double ph, float sh) noexcept
    {
        switch (shape)
        {
            case 1:  return static_cast<float> (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
            case 2:  return static_cast<float> (2.0 * ph - 1.0);
            case 3:  return static_cast<float> (1.0 - 2.0 * ph);
            case 4:  return ph < 0.5 ? 1.0f : -1.0f;
            case 5:  return sh;
            default: return static_cast<float> (std::sin (kTwoPi * ph));
        }
    }

    float value (int shape) const noexcept { return shapeAt (shape, phase, held); }

    void advance (double cycles) noexcept
    {
        phase += cycles;
        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            held = rng.bipolar();
        }
    }

private:
    Rng rng;
    double phase = 0.0;
    float held = 0.0f;
};

} // namespace anode::dsp
