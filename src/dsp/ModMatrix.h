#pragma once

#include "DspCommon.h"

namespace anode::dsp
{

enum ModSource : int
{
    srcNone = 0, srcLfo1, srcLfo2, srcModEnv, srcAmpEnv, srcVelocity, srcNote, srcModWheel, srcAftertouch, srcRandom,
    srcCount
};

inline constexpr const char* kSourceNames[srcCount] = {
    "-", "LFO 1", "LFO 2", "Mod Env", "Amp Env", "Velocity", "Note", "Mod Wheel", "Aftertouch", "Random"
};

/** Destinations. All offsets are in *normalised parameter units* (the same 0 ... 1 range as the
    knob), except pitch (1.0 = 24 semitones) and amp (gain factor 1 + offset). That keeps the UI
    ring exact: ring = knob position + summed slot amounts. */
enum ModDest : int
{
    dstNone = 0,
    dstAPos, dstAPitch, dstAWarp, dstALevel, dstAPan,
    dstBPos, dstBPitch, dstBWarp, dstBLevel, dstBPan,
    dstDetune, dstSubLevel, dstNoiseLevel,
    dstCutoff, dstResonance, dstDrive,
    dstAmp, dstLfo1Rate, dstLfo2Rate,
    dstCount
};

inline constexpr const char* kDestNames[dstCount] = {
    "-",
    "A WT Pos", "A Pitch", "A Warp", "A Level", "A Pan",
    "B WT Pos", "B Pitch", "B Warp", "B Level", "B Pan",
    "Detune", "Sub Level", "Noise Level",
    "Cutoff", "Resonance", "Flt Drive",
    "Amp", "LFO1 Rate", "LFO2 Rate"
};

inline constexpr int kNumModSlots = 6;
inline constexpr double kPitchModSemitones = 24.0;

struct ModSlot
{
    int source = srcNone;
    int dest = dstNone;
    float amount = 0.0f; // -1 ... 1
};

using ModSources = std::array<float, srcCount>;
using ModOffsets = std::array<float, dstCount>;

/** Six-slot router. Pure function of its inputs: trivially real-time safe. */
inline void evaluateMatrix (const ModSources& sources, const ModSlot* slots, ModOffsets& out) noexcept
{
    out.fill (0.0f);

    for (int i = 0; i < kNumModSlots; ++i)
    {
        const auto& s = slots[i];
        if (s.source > srcNone && s.source < srcCount && s.dest > dstNone && s.dest < dstCount)
            out[static_cast<size_t> (s.dest)] += sources[static_cast<size_t> (s.source)] * s.amount;
    }
}

} // namespace anode::dsp
