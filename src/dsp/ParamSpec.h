#pragma once

// Anode parameter table without JUCE: IDs, names, ranges, defaults and choice lists of all host
// parameters, plus the mapping from plain values to EngineParams. The plug-in keeps its own JUCE
// layout (PluginProcessor.cpp); this copy is for targets without JUCE (the web build).
// plugin_tests checks that both agree: same order, IDs, names, ranges, defaults, choices, and the
// same EngineParams for every factory preset. Order = ANODE_PARAMS order (PluginProcessor.h).

#include <cmath>
#include <cstring>

#include "SynthEngine.h"

namespace anode::spec
{

enum class Kind : int { linear = 0, logarithmic, integer, choice, onOff };

struct ParamInfo
{
    const char* id;
    const char* name;
    Kind  kind;
    float lo, hi, def;               // plain units; choice / onOff: 0 ... count - 1
    const char* const* choices;      // choice / onOff only, (hi + 1) entries
};

inline constexpr const char* kOnOff[]       = { "Off", "On" };
inline constexpr const char* kTableChoices[] = {
    "Basic Shapes", "PWM", "Saw Sync", "Harmonic Sweep", "FM Glass", "Vowel Formants", "Sine Fold", "Thermion Tube",
    "User WAV"
};
inline constexpr int kUserTableIndex = 8;
inline constexpr const char* kSubOctChoices[]   = { "-1 Oct", "-2 Oct" };
inline constexpr const char* kSubShapeChoices[] = { "Sine", "Square" };
inline constexpr const char* kNoiseChoices[]    = { "White", "Pink" };
inline constexpr const char* kVoiceModeChoices[] = { "Poly", "Mono", "Legato" };

#define ANODE_SPEC_OSC(P, p, on, table, level)                                                          \
    { p "_on",     "Osc " P " On",          Kind::onOff,       0.0f, 1.0f, on, kOnOff },                \
    { p "_table",  "Osc " P " Table",       Kind::choice,      0.0f, 8.0f, table, kTableChoices },      \
    { p "_pos",    "Osc " P " WT Pos",      Kind::linear,      0.0f, 1.0f, 0.0f, nullptr },             \
    { p "_oct",    "Osc " P " Octave",      Kind::integer,    -3.0f, 3.0f, 0.0f, nullptr },             \
    { p "_semi",   "Osc " P " Semi",        Kind::integer,   -12.0f, 12.0f, 0.0f, nullptr },            \
    { p "_fine",   "Osc " P " Fine",        Kind::linear,   -100.0f, 100.0f, 0.0f, nullptr },           \
    { p "_warp",   "Osc " P " Warp",        Kind::choice,      0.0f, 4.0f, 0.0f, dsp::kWarpNames },     \
    { p "_warpamt","Osc " P " Warp Amount", Kind::linear,      0.0f, 1.0f, 0.0f, nullptr },             \
    { p "_uni",    "Osc " P " Unison",      Kind::integer,     1.0f, 7.0f, 1.0f, nullptr },             \
    { p "_detune", "Osc " P " Detune",      Kind::linear,      0.0f, 1.0f, 0.25f, nullptr },            \
    { p "_width",  "Osc " P " Width",       Kind::linear,      0.0f, 1.0f, 0.6f, nullptr },             \
    { p "_level",  "Osc " P " Level",       Kind::linear,      0.0f, 1.0f, level, nullptr },            \
    { p "_pan",    "Osc " P " Pan",         Kind::linear,     -1.0f, 1.0f, 0.0f, nullptr }

#define ANODE_SPEC_LFO(N, rate)                                                                         \
    { "lfo" N "_shape",  "LFO " N " Shape",     Kind::choice,      0.0f, 5.0f, 0.0f, dsp::kLfoShapeNames }, \
    { "lfo" N "_sync",   "LFO " N " Sync",      Kind::onOff,       0.0f, 1.0f, 0.0f, kOnOff },            \
    { "lfo" N "_rate",   "LFO " N " Rate",      Kind::logarithmic, 0.01f, 30.0f, rate, nullptr },          \
    { "lfo" N "_div",    "LFO " N " Division",  Kind::choice,      0.0f, float (dsp::kNumDivisions - 1), 7.0f, dsp::kDivisionNames }, \
    { "lfo" N "_retrig", "LFO " N " Retrigger", Kind::onOff,       0.0f, 1.0f, 1.0f, kOnOff }

#define ANODE_SPEC_SLOT(N)                                                                              \
    { "m" N "_src", "Mod " N " Source",      Kind::choice, 0.0f, float (dsp::srcCount - 1), 0.0f, dsp::kSourceNames }, \
    { "m" N "_dst", "Mod " N " Destination", Kind::choice, 0.0f, float (dsp::dstCount - 1), 0.0f, dsp::kDestNames },   \
    { "m" N "_amt", "Mod " N " Amount",      Kind::linear, -1.0f, 1.0f, 0.0f, nullptr }

inline constexpr ParamInfo kParams[] = {
    ANODE_SPEC_OSC ("A", "a", 1.0f, 0.0f, 0.75f),
    ANODE_SPEC_OSC ("B", "b", 0.0f, 2.0f, 0.6f),

    { "sub_on",      "Sub On",      Kind::onOff,  0.0f, 1.0f, 0.0f, kOnOff },
    { "sub_oct",     "Sub Octave",  Kind::choice, 0.0f, 1.0f, 0.0f, kSubOctChoices },
    { "sub_shape",   "Sub Shape",   Kind::choice, 0.0f, 1.0f, 0.0f, kSubShapeChoices },
    { "sub_level",   "Sub Level",   Kind::linear, 0.0f, 1.0f, 0.5f, nullptr },

    { "noise_on",    "Noise On",    Kind::onOff,       0.0f, 1.0f, 0.0f, kOnOff },
    { "noise_type",  "Noise Type",  Kind::choice,      0.0f, 1.0f, 0.0f, kNoiseChoices },
    { "noise_tone",  "Noise Tone",  Kind::logarithmic, 200.0f, 20000.0f, 9000.0f, nullptr },
    { "noise_level", "Noise Level", Kind::linear,      0.0f, 1.0f, 0.2f, nullptr },

    { "flt_on",     "Filter On",    Kind::onOff,       0.0f, 1.0f, 1.0f, kOnOff },
    { "flt_type",   "Filter Type",  Kind::choice,      0.0f, 3.0f, 1.0f, dsp::kFilterNames },
    { "flt_cutoff", "Cutoff",       Kind::logarithmic, 20.0f, 20000.0f, 9000.0f, nullptr },
    { "flt_res",    "Resonance",    Kind::linear,      0.0f, 1.0f, 0.15f, nullptr },
    { "flt_drive",  "Filter Drive", Kind::linear,      0.0f, 1.0f, 0.0f, nullptr },
    { "flt_key",    "Keytrack",     Kind::linear,      0.0f, 1.0f, 0.3f, nullptr },
    { "flt_env",    "Filter Env",   Kind::linear,     -1.0f, 1.0f, 0.0f, nullptr },

    { "amp_a",   "Amp Attack",  Kind::logarithmic, 0.0005f, 10.0f, 0.003f, nullptr },
    { "amp_d",   "Amp Decay",   Kind::logarithmic, 0.005f, 10.0f, 0.4f, nullptr },
    { "amp_s",   "Amp Sustain", Kind::linear,      0.0f, 1.0f, 0.8f, nullptr },
    { "amp_r",   "Amp Release", Kind::logarithmic, 0.005f, 15.0f, 0.35f, nullptr },
    { "amp_vel", "Velocity",    Kind::linear,      0.0f, 1.0f, 0.5f, nullptr },

    { "menv_a", "Mod Attack",  Kind::logarithmic, 0.0005f, 10.0f, 0.005f, nullptr },
    { "menv_d", "Mod Decay",   Kind::logarithmic, 0.005f, 10.0f, 0.5f, nullptr },
    { "menv_s", "Mod Sustain", Kind::linear,      0.0f, 1.0f, 0.0f, nullptr },
    { "menv_r", "Mod Release", Kind::logarithmic, 0.005f, 15.0f, 0.4f, nullptr },

    ANODE_SPEC_LFO ("1", 2.0f),
    ANODE_SPEC_LFO ("2", 0.5f),

    ANODE_SPEC_SLOT ("1"), ANODE_SPEC_SLOT ("2"), ANODE_SPEC_SLOT ("3"),
    ANODE_SPEC_SLOT ("4"), ANODE_SPEC_SLOT ("5"), ANODE_SPEC_SLOT ("6"),

    { "th_on",       "Thermion On",    Kind::onOff,  0.0f, 1.0f, 1.0f, kOnOff },
    { "th_drive",    "Thermion Drive", Kind::linear, 0.0f, 36.0f, 6.0f, nullptr },
    { "th_tape",     "Thermion Tape",  Kind::linear, 0.0f, 1.0f, 0.3f, nullptr },
    { "th_bias",     "Thermion Bias",  Kind::linear, -1.0f, 1.0f, 0.0f, nullptr },
    { "th_mix",      "Thermion Mix",   Kind::linear, 0.0f, 1.0f, 1.0f, nullptr },
    { "th_os",       "Oversampling",   Kind::choice, 0.0f, 2.0f, 1.0f, dsp::kOversamplingNames },
    { "th_osfilter", "OS Filter",      Kind::choice, 0.0f, 1.0f, 0.0f, dsp::kOsFilterNames },

    { "ch_mix",   "Chorus Mix",   Kind::linear,      0.0f, 1.0f, 0.0f, nullptr },
    { "ch_rate",  "Chorus Rate",  Kind::logarithmic, 0.05f, 5.0f, 0.4f, nullptr },
    { "ch_depth", "Chorus Depth", Kind::linear,      0.0f, 1.0f, 0.5f, nullptr },
    { "width",    "Stereo Width", Kind::linear,      0.0f, 2.0f, 1.0f, nullptr },

    { "glide",      "Glide",      Kind::logarithmic, 0.0001f, 2.0f, 0.0001f, nullptr },
    { "bend_range", "Bend Range", Kind::integer,     0.0f, 24.0f, 2.0f, nullptr },
    { "voices",     "Voices",     Kind::integer,     1.0f, 12.0f, 12.0f, nullptr },
    { "master",     "Master",     Kind::linear,     -36.0f, 6.0f, -6.0f, nullptr },
    { "voice_mode", "Voice Mode", Kind::choice,      0.0f, 2.0f, 0.0f, kVoiceModeChoices },
};

#undef ANODE_SPEC_OSC
#undef ANODE_SPEC_LFO
#undef ANODE_SPEC_SLOT

inline constexpr int kNumParams = static_cast<int> (sizeof (kParams) / sizeof (kParams[0]));

/** Index of a parameter ID, -1 if unknown. Not for the audio thread's inner loop (linear search). */
inline int indexOf (const char* id) noexcept
{
    for (int i = 0; i < kNumParams; ++i)
        if (std::strcmp (kParams[i].id, id) == 0)
            return i;
    return -1;
}

/** Clamp to the range; integer, choice and on/off values snap to whole numbers (as the host would). */
inline float legalise (int index, float v) noexcept
{
    const auto& p = kParams[index];
    if (! std::isfinite (v))
        return p.def;
    v = dsp::clampTo (v, p.lo, p.hi);
    if (p.kind == Kind::integer || p.kind == Kind::choice || p.kind == Kind::onOff)
        v = std::round (v);
    return v;
}

inline void setDefaults (float* values) noexcept
{
    for (int i = 0; i < kNumParams; ++i)
        values[i] = kParams[i].def;
}

/** Plain values (kNumParams floats, ANODE_PARAMS order) -> EngineParams. Mirrors
    AnodeAudioProcessor::readParameters; plugin_tests checks that both give the same result. */
inline void toEngineParams (const float* values, dsp::EngineParams& p) noexcept
{
    int k = 0;
    auto v = [&] { return values[k++]; };
    auto i = [&] { return static_cast<int> (std::lround (values[k++])); };
    auto b = [&] { return values[k++] >= 0.5f; };

    for (auto& s : p.osc)
    {
        s.on = b();
        (void) v(); // table: chosen by the caller (setTables), not part of EngineParams
        s.position = v();  s.octave = i();  s.semitone = i();  s.fine = v();
        s.warpMode = i();  s.warpAmount = v();
        s.unison = i();    s.detune = v();  s.width = v();     s.level = v();  s.pan = v();
    }

    p.subOn = b();   p.subOctave = i();  p.subShape = i();     p.subLevel = v();
    p.noiseOn = b(); p.noiseType = i();  p.noiseToneHz = v();  p.noiseLevel = v();

    p.filterOn = b(); p.filterType = i(); p.cutoffHz = v();
    p.resonance = v(); p.filterDrive = v(); p.keytrack = v(); p.filterEnv = v();

    p.ampA = v(); p.ampD = v(); p.ampS = v(); p.ampR = v(); p.velocity = v();
    p.modA = v(); p.modD = v(); p.modS = v(); p.modR = v();

    for (auto& l : p.lfo)
    {
        l.shape = i(); l.sync = b(); l.rateHz = v(); l.division = i(); l.retrigger = b();
    }

    for (auto& slot : p.slots)
    {
        slot.source = i(); slot.dest = i(); slot.amount = v();
    }

    p.thermionOn = b(); p.thDriveDb = v(); p.thTape = v(); p.thBias = v();
    p.thMix = v();      p.thOversampling = i(); p.thFilter = i();

    p.chorusMix = v(); p.chorusRate = v(); p.chorusDepth = v(); p.width = v();

    const float glide = v();
    p.glide = glide <= 0.0002f ? 0.0f : glide; // the bottom of the range means "off"
    p.bendRange = i();
    p.voices = i();
    p.masterDb = v();
    p.voiceMode = i();
}

/** Table choice of oscillator 0 / 1 (index into kTableChoices). */
inline int tableChoice (const float* values, int osc) noexcept
{
    return static_cast<int> (std::lround (values[osc == 0 ? indexOf ("a_table") : indexOf ("b_table")]));
}

} // namespace anode::spec
