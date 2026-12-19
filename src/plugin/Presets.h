#pragma once

#include <cstring>
#include <utility>
#include <vector>

namespace anode
{

/** Factory presets: overrides on top of the parameter defaults, in plain units
    (Hz, seconds, dB, choice index, 0/1 for switches).

    Table indices: 0 Basic Shapes, 1 PWM, 2 Saw Sync, 3 Harmonic Sweep, 4 FM Glass,
                   5 Vowel Formants, 6 Sine Fold, 7 Thermion Tube.
    Warp: 0 Off, 1 Bend, 2 Sync, 3 Mirror, 4 Asym.   Filter: 0 LP12, 1 LP24, 2 BP, 3 HP.
    Mod sources: 1 LFO1, 2 LFO2, 3 ModEnv, 4 AmpEnv, 5 Velocity, 6 Note, 7 ModWheel, 8 AT, 9 Random.
    Mod dests: 1 APos 2 APitch 3 AWarp 4 ALevel 5 APan 6 BPos 7 BPitch 8 BWarp 9 BLevel 10 BPan
               11 Detune 12 Sub 13 Noise 14 Cutoff 15 Res 16 Drive 17 Amp 18 LFO1Rate 19 LFO2Rate.
    Voice mode: 0 Poly, 1 Mono (retrigger), 2 Legato (glide between held keys, no retrigger).
    LFO division: 3 = 1 bar, 4 = 1/2, 7 = 1/4, 10 = 1/8, 12 = 1/16.
*/
/** Browser categories, in menu order. A preset's category only groups it in the editor's menu;
    the host sees one flat program list in which the program numbers of v1.1 never change. */
inline constexpr const char* kPresetCategories[] = {
    "Init", "Bass", "Lead", "Pad", "Pluck", "Keys", "Strings & Brass", "FX & Texture"
};
inline constexpr int kNumPresetCategories = 8;

struct Preset
{
    const char* name;
    const char* category; // one of kPresetCategories
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets = {
        { "Init", "Init", {} },

        { "Anode Supersaw", "Lead", {
            { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 0.42f }, { "a_width", 0.9f }, { "a_level", 0.8f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.667f }, { "b_oct", -1 }, { "b_uni", 5 }, { "b_detune", 0.3f }, { "b_level", 0.45f },
            { "flt_type", 1 }, { "flt_cutoff", 7000 }, { "flt_res", 0.12f },
            { "amp_a", 0.01f }, { "amp_r", 0.45f },
            { "th_drive", 8 }, { "th_tape", 0.35f }, { "ch_mix", 0.35f }, { "width", 1.25f },
            { "m1_src", 7 }, { "m1_dst", 11 }, { "m1_amt", 0.4f } } },

        { "Tube Reese Bass", "Bass", {
            { "a_pos", 0.667f }, { "a_uni", 2 }, { "a_detune", 0.35f }, { "a_width", 0.2f },
            { "b_on", 1 }, { "b_table", 7 }, { "b_pos", 0.5f }, { "b_oct", -1 }, { "b_level", 0.6f },
            { "sub_on", 1 }, { "sub_level", 0.55f },
            { "flt_type", 1 }, { "flt_cutoff", 900 }, { "flt_res", 0.25f }, { "flt_drive", 0.35f }, { "flt_env", 0.25f },
            { "menv_d", 0.35f },
            { "lfo1_sync", 1 }, { "lfo1_div", 4 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.18f },
            { "m2_src", 1 }, { "m2_dst", 6 }, { "m2_amt", 0.35f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.06f },
            { "th_drive", 18 }, { "th_tape", 0.55f }, { "th_bias", 0.25f } } },

        { "Glass Keys", "Keys", {
            { "a_table", 4 }, { "a_pos", 0.25f }, { "a_level", 0.7f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.0f }, { "b_oct", 1 }, { "b_level", 0.25f },
            { "flt_type", 0 }, { "flt_cutoff", 12000 },
            { "amp_a", 0.002f }, { "amp_d", 1.6f }, { "amp_s", 0.0f }, { "amp_r", 0.9f }, { "amp_vel", 0.8f },
            { "menv_d", 0.9f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.45f },
            { "m2_src", 5 }, { "m2_dst", 1 }, { "m2_amt", 0.25f },
            { "th_drive", 4 }, { "th_tape", 0.2f }, { "ch_mix", 0.4f } } },

        { "Vowel Pad", "Pad", {
            { "a_table", 5 }, { "a_uni", 4 }, { "a_detune", 0.25f }, { "a_width", 0.8f },
            { "b_on", 1 }, { "b_table", 5 }, { "b_pos", 0.6f }, { "b_semi", 7 }, { "b_uni", 3 }, { "b_level", 0.5f },
            { "flt_type", 0 }, { "flt_cutoff", 6000 },
            { "amp_a", 0.9f }, { "amp_d", 1.0f }, { "amp_s", 0.85f }, { "amp_r", 2.2f },
            { "lfo1_rate", 0.12f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 0 },
            { "lfo2_rate", 0.07f }, { "lfo2_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.5f },
            { "m2_src", 2 }, { "m2_dst", 6 }, { "m2_amt", 0.4f },
            { "th_drive", 5 }, { "th_tape", 0.45f }, { "ch_mix", 0.55f }, { "width", 1.4f } } },

        { "Sync Lead", "Lead", {
            { "a_table", 2 }, { "a_pos", 0.2f }, { "a_uni", 3 }, { "a_detune", 0.15f },
            { "flt_type", 1 }, { "flt_cutoff", 5000 }, { "flt_res", 0.2f },
            { "amp_a", 0.004f }, { "amp_r", 0.25f },
            { "menv_a", 0.002f }, { "menv_d", 0.6f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.6f },
            { "m2_src", 7 }, { "m2_dst", 1 }, { "m2_amt", 0.3f },
            { "lfo1_rate", 5.5f },
            { "m3_src", 1 }, { "m3_dst", 2 }, { "m3_amt", 0.006f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.08f },
            { "th_drive", 12 }, { "th_tape", 0.3f }, { "master", 0.0f } } },

        { "PWM Strings", "Strings & Brass", {
            { "a_table", 1 }, { "a_pos", 0.3f }, { "a_uni", 5 }, { "a_detune", 0.3f }, { "a_width", 0.9f },
            { "flt_type", 0 }, { "flt_cutoff", 4500 },
            { "amp_a", 0.35f }, { "amp_s", 0.9f }, { "amp_r", 1.2f },
            { "lfo1_rate", 0.45f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.35f },
            { "ch_mix", 0.6f }, { "width", 1.3f }, { "th_drive", 3 } } },

        { "Fold Pluck", "Pluck", {
            { "a_table", 6 }, { "a_pos", 0.1f },
            { "flt_type", 1 }, { "flt_cutoff", 1800 }, { "flt_res", 0.3f }, { "flt_env", 0.45f },
            { "amp_a", 0.001f }, { "amp_d", 0.45f }, { "amp_s", 0.0f }, { "amp_r", 0.3f }, { "amp_vel", 0.7f },
            { "menv_d", 0.25f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.55f },
            { "m2_src", 5 }, { "m2_dst", 14 }, { "m2_amt", 0.2f },
            { "th_drive", 9 }, { "th_tape", 0.25f }, { "ch_mix", 0.25f }, { "master", 0.0f } } },

        { "Harmonic Organ", "Keys", {
            { "a_table", 3 }, { "a_pos", 0.35f },
            { "b_on", 1 }, { "b_table", 3 }, { "b_pos", 0.15f }, { "b_oct", 1 }, { "b_level", 0.35f },
            { "flt_on", 0 },
            { "amp_a", 0.004f }, { "amp_s", 1.0f }, { "amp_r", 0.12f }, { "amp_vel", 0.1f },
            { "lfo1_rate", 6.2f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 17 }, { "m1_amt", 0.08f },
            { "m2_src", 7 }, { "m2_dst", 1 }, { "m2_amt", 0.6f },
            { "th_drive", 14 }, { "th_tape", 0.4f }, { "ch_mix", 0.5f }, { "ch_rate", 5.0f }, { "ch_depth", 0.3f } } },

        { "Wobble Bass 1/8", "Bass", {
            { "a_pos", 0.667f }, { "a_warp", 2 }, { "a_warpamt", 0.2f },
            { "b_on", 1 }, { "b_table", 6 }, { "b_pos", 0.3f }, { "b_level", 0.5f },
            { "sub_on", 1 }, { "sub_shape", 1 }, { "sub_level", 0.4f },
            { "flt_type", 1 }, { "flt_cutoff", 400 }, { "flt_res", 0.45f }, { "flt_drive", 0.4f },
            { "lfo1_sync", 1 }, { "lfo1_div", 10 }, { "lfo1_shape", 0 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.45f },
            { "m2_src", 1 }, { "m2_dst", 3 }, { "m2_amt", 0.4f },
            { "m3_src", 1 }, { "m3_dst", 6 }, { "m3_amt", 0.5f },
            { "voices", 1 }, { "voice_mode", 1 }, { "glide", 0.03f },
            { "th_drive", 16 }, { "th_tape", 0.5f }, { "th_os", 2 } } },

        { "Tape Choir", "Pad", {
            { "a_table", 5 }, { "a_pos", 0.1f }, { "a_uni", 6 }, { "a_detune", 0.2f }, { "a_width", 1.0f },
            { "noise_on", 1 }, { "noise_type", 1 }, { "noise_tone", 3000 }, { "noise_level", 0.12f },
            { "flt_type", 2 }, { "flt_cutoff", 1400 }, { "flt_res", 0.35f },
            { "amp_a", 1.2f }, { "amp_s", 0.9f }, { "amp_r", 2.5f },
            { "lfo1_rate", 0.2f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.12f },
            { "m2_src", 9 }, { "m2_dst", 1 }, { "m2_amt", 0.6f },
            { "th_drive", 6 }, { "th_tape", 0.8f }, { "th_bias", -0.3f }, { "ch_mix", 0.5f }, { "width", 1.5f }, { "master", 0.0f } } },

        { "Mirror Bell", "Keys", {
            { "a_table", 0 }, { "a_pos", 0.2f }, { "a_warp", 3 }, { "a_warpamt", 0.7f },
            { "b_on", 1 }, { "b_table", 4 }, { "b_pos", 0.6f }, { "b_semi", 12 }, { "b_fine", 7 }, { "b_level", 0.35f },
            { "flt_type", 0 }, { "flt_cutoff", 9000 },
            { "amp_a", 0.001f }, { "amp_d", 2.5f }, { "amp_s", 0.0f }, { "amp_r", 2.0f },
            { "menv_d", 1.5f },
            { "m1_src", 3 }, { "m1_dst", 3 }, { "m1_amt", -0.5f },
            { "ch_mix", 0.45f }, { "th_drive", 2 } } },

        { "Acid Squelch", "Bass", {
            { "a_table", 1 }, { "a_pos", 0.0f },
            { "flt_type", 1 }, { "flt_cutoff", 250 }, { "flt_res", 0.82f }, { "flt_drive", 0.5f }, { "flt_env", 0.55f }, { "flt_key", 0.5f },
            { "amp_a", 0.001f }, { "amp_d", 0.3f }, { "amp_s", 0.6f }, { "amp_r", 0.08f },
            { "menv_d", 0.22f },
            { "m1_src", 5 }, { "m1_dst", 14 }, { "m1_amt", 0.25f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.07f },
            { "th_drive", 20 }, { "th_tape", 0.4f }, { "th_bias", 0.4f } } },

        { "Dust Noise Sweep", "FX & Texture", {
            { "a_on", 0 },
            { "noise_on", 1 }, { "noise_type", 0 }, { "noise_tone", 16000 }, { "noise_level", 1.0f },
            { "flt_type", 2 }, { "flt_cutoff", 1800 }, { "flt_res", 0.15f },
            { "amp_a", 1.5f }, { "amp_s", 1.0f }, { "amp_r", 3.0f },
            { "lfo1_sync", 1 }, { "lfo1_div", 1 }, { "lfo1_shape", 2 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.45f },
            { "th_tape", 0.9f }, { "ch_mix", 0.6f }, { "width", 1.6f }, { "master", 6.0f } } },

        { "Analog Brass", "Strings & Brass", {
            { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 0.18f },
            { "b_on", 1 }, { "b_table", 1 }, { "b_pos", 0.25f }, { "b_fine", -6 }, { "b_level", 0.55f },
            { "flt_type", 1 }, { "flt_cutoff", 900 }, { "flt_res", 0.15f }, { "flt_env", 0.4f },
            { "amp_a", 0.05f }, { "amp_s", 0.85f }, { "amp_r", 0.3f },
            { "menv_a", 0.08f }, { "menv_d", 0.5f }, { "menv_s", 0.35f },
            { "m1_src", 5 }, { "m1_dst", 14 }, { "m1_amt", 0.15f },
            { "m2_src", 8 }, { "m2_dst", 14 }, { "m2_amt", 0.2f },
            { "th_drive", 10 }, { "th_tape", 0.35f } } },

        { "Thermion Drive Demo", "Lead", {
            { "a_table", 7 }, { "a_pos", 0.15f }, { "a_uni", 2 }, { "a_detune", 0.1f },
            { "sub_on", 1 }, { "sub_level", 0.3f },
            { "flt_type", 0 }, { "flt_cutoff", 3500 },
            { "amp_a", 0.003f }, { "amp_s", 0.9f }, { "amp_r", 0.3f },
            { "m1_src", 7 }, { "m1_dst", 1 }, { "m1_amt", 0.8f },
            { "th_drive", 26 }, { "th_tape", 0.7f }, { "th_bias", 0.5f }, { "th_os", 2 }, { "th_osfilter", 1 } } },

        // v1.1, appended so the program numbers of the 16 presets above stay the same
        { "Sub 808", "Bass", {
            { "a_pos", 0.0f }, { "a_level", 0.9f },
            { "flt_type", 1 }, { "flt_cutoff", 2500 }, { "flt_res", 0.1f },
            { "amp_a", 0.001f }, { "amp_d", 1.4f }, { "amp_s", 0.0f }, { "amp_r", 0.35f }, { "amp_vel", 0.4f },
            { "menv_a", 0.0005f }, { "menv_d", 0.07f }, { "menv_s", 0.0f },
            { "m1_src", 3 }, { "m1_dst", 2 }, { "m1_amt", 0.5f },
            { "voices", 1 }, { "voice_mode", 1 }, { "glide", 0.05f },
            { "th_drive", 14 }, { "th_tape", 0.3f }, { "master", 0.0f } } },
        // v1.2 library, appended so the program numbers of the 17 presets above stay the same.
        //--------------------------------------------------------------------------------- Bass
        { "Deep Sine Sub", "Bass", {
            { "a_pos", 0.08f }, { "a_level", 0.85f },
            { "sub_on", 1 }, { "sub_level", 0.45f },
            { "flt_type", 1 }, { "flt_cutoff", 700 }, { "flt_res", 0.05f }, { "flt_key", 0.5f },
            { "amp_a", 0.003f }, { "amp_s", 1.0f }, { "amp_r", 0.15f }, { "amp_vel", 0.3f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.04f },
            { "th_drive", 10 }, { "th_tape", 0.3f } } },

        { "Growl Bass", "Bass", {
            { "a_pos", 0.667f }, { "a_warp", 4 }, { "a_warpamt", 0.35f },
            { "b_on", 1 }, { "b_table", 6 }, { "b_pos", 0.5f }, { "b_oct", -1 }, { "b_level", 0.5f },
            { "flt_type", 1 }, { "flt_cutoff", 700 }, { "flt_res", 0.35f }, { "flt_drive", 0.5f }, { "flt_env", 0.35f },
            { "menv_d", 0.3f }, { "menv_s", 0.2f },
            { "lfo1_sync", 1 }, { "lfo1_div", 7 }, { "lfo1_retrig", 1 },
            { "m1_src", 1 }, { "m1_dst", 6 }, { "m1_amt", 0.45f },
            { "m2_src", 7 }, { "m2_dst", 3 }, { "m2_amt", 0.4f },
            { "voices", 1 }, { "voice_mode", 1 }, { "glide", 0.03f },
            { "th_drive", 18 }, { "th_tape", 0.45f } } },

        { "Square Pluck Bass", "Bass", {
            { "a_pos", 1.0f }, { "a_level", 0.7f },
            { "sub_on", 1 }, { "sub_level", 0.35f },
            { "flt_type", 1 }, { "flt_cutoff", 450 }, { "flt_res", 0.3f }, { "flt_env", 0.5f },
            { "amp_a", 0.001f }, { "amp_d", 0.35f }, { "amp_s", 0.25f }, { "amp_r", 0.1f }, { "amp_vel", 0.6f },
            { "menv_d", 0.18f },
            { "voices", 1 }, { "voice_mode", 1 },
            { "th_drive", 12 }, { "th_tape", 0.35f }, { "master", 1.5f } } },

        { "Rubber Bass", "Bass", {
            { "a_table", 1 }, { "a_pos", 0.5f },
            { "flt_type", 1 }, { "flt_cutoff", 320 }, { "flt_res", 0.5f }, { "flt_drive", 0.3f }, { "flt_env", 0.45f },
            { "amp_a", 0.002f }, { "amp_d", 0.4f }, { "amp_s", 0.6f }, { "amp_r", 0.1f },
            { "menv_d", 0.22f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.3f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.05f },
            { "th_drive", 14 }, { "th_tape", 0.4f }, { "master", -2.5f } } },

        //--------------------------------------------------------------------------------- Lead
        { "Thermion Screamer", "Lead", {
            { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 0.12f },
            { "flt_type", 1 }, { "flt_cutoff", 6000 }, { "flt_res", 0.15f },
            { "amp_a", 0.003f }, { "amp_r", 0.25f },
            { "lfo1_rate", 5.5f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 2 }, { "m1_amt", 0.005f },
            { "m2_src", 7 }, { "m2_dst", 14 }, { "m2_amt", 0.25f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.05f },
            { "th_drive", 24 }, { "th_tape", 0.5f }, { "th_bias", 0.3f }, { "th_os", 2 }, { "master", -2.0f } } },

        { "Square Lead", "Lead", {
            { "a_pos", 1.0f }, { "a_level", 0.7f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.667f }, { "b_oct", 1 }, { "b_fine", 5 }, { "b_level", 0.3f },
            { "flt_type", 0 }, { "flt_cutoff", 4500 }, { "flt_res", 0.1f },
            { "amp_a", 0.004f }, { "amp_r", 0.2f },
            { "lfo1_rate", 5.0f }, { "lfo1_retrig", 0 },
            { "m1_src", 7 }, { "m1_dst", 2 }, { "m1_amt", 0.006f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.06f },
            { "th_drive", 8 }, { "ch_mix", 0.2f } } },

        { "FM Glass Lead", "Lead", {
            { "a_table", 4 }, { "a_pos", 0.45f }, { "a_uni", 2 }, { "a_detune", 0.1f },
            { "flt_type", 0 }, { "flt_cutoff", 8000 },
            { "amp_a", 0.003f }, { "amp_s", 0.85f }, { "amp_r", 0.3f },
            { "menv_d", 0.4f }, { "menv_s", 0.2f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.35f },
            { "m2_src", 7 }, { "m2_dst", 1 }, { "m2_amt", 0.4f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.04f },
            { "th_drive", 6 }, { "ch_mix", 0.3f } } },

        { "Vowel Lead", "Lead", {
            { "a_table", 5 }, { "a_pos", 0.4f }, { "a_uni", 2 }, { "a_detune", 0.1f },
            { "flt_type", 0 }, { "flt_cutoff", 7000 },
            { "amp_a", 0.01f }, { "amp_r", 0.3f },
            { "lfo1_rate", 0.8f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 1 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.45f },
            { "m2_src", 7 }, { "m2_dst", 1 }, { "m2_amt", 0.3f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.07f },
            { "th_drive", 9 }, { "th_tape", 0.35f }, { "ch_mix", 0.3f }, { "master", 2.0f } } },

        { "Mirror Lead", "Lead", {
            { "a_pos", 0.667f }, { "a_warp", 3 }, { "a_warpamt", 0.45f }, { "a_uni", 2 }, { "a_detune", 0.1f },
            { "flt_type", 1 }, { "flt_cutoff", 4000 }, { "flt_res", 0.2f },
            { "amp_a", 0.003f }, { "amp_r", 0.25f },
            { "m1_src", 7 }, { "m1_dst", 3 }, { "m1_amt", 0.5f },
            { "m2_src", 5 }, { "m2_dst", 14 }, { "m2_amt", 0.2f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.05f },
            { "th_drive", 12 }, { "th_tape", 0.3f } } },

        //---------------------------------------------------------------------------------- Pad
        { "Warm Saw Pad", "Pad", {
            { "a_pos", 0.667f }, { "a_uni", 5 }, { "a_detune", 0.3f }, { "a_width", 0.9f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.667f }, { "b_oct", -1 }, { "b_uni", 3 }, { "b_level", 0.4f },
            { "flt_type", 1 }, { "flt_cutoff", 2200 }, { "flt_res", 0.1f },
            { "amp_a", 0.8f }, { "amp_s", 0.9f }, { "amp_r", 2.0f },
            { "lfo1_rate", 0.15f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.1f },
            { "ch_mix", 0.5f }, { "width", 1.3f }, { "th_drive", 5 }, { "th_tape", 0.4f }, { "master", -9.0f } } },

        { "Glass Atmosphere", "Pad", {
            { "a_table", 4 }, { "a_pos", 0.3f }, { "a_uni", 3 }, { "a_detune", 0.2f }, { "a_width", 1.0f },
            { "b_on", 1 }, { "b_table", 3 }, { "b_pos", 0.4f }, { "b_oct", 1 }, { "b_level", 0.3f },
            { "flt_type", 0 }, { "flt_cutoff", 7000 },
            { "amp_a", 1.5f }, { "amp_s", 0.9f }, { "amp_r", 3.0f },
            { "lfo1_rate", 0.08f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 0 },
            { "lfo2_rate", 0.11f }, { "lfo2_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.5f },
            { "m2_src", 2 }, { "m2_dst", 6 }, { "m2_amt", 0.4f },
            { "ch_mix", 0.5f }, { "width", 1.5f }, { "th_drive", 3 }, { "master", -13.0f } } },

        { "Harmonic Drift", "Pad", {
            { "a_table", 3 }, { "a_pos", 0.3f }, { "a_uni", 4 }, { "a_detune", 0.2f }, { "a_width", 0.9f },
            { "flt_type", 0 }, { "flt_cutoff", 5000 },
            { "amp_a", 1.2f }, { "amp_s", 0.9f }, { "amp_r", 2.5f },
            { "lfo1_rate", 0.05f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.6f },
            { "ch_mix", 0.45f }, { "width", 1.4f }, { "th_drive", 4 }, { "th_tape", 0.35f }, { "master", -12.0f } } },

        { "Tube Swell", "Pad", {
            { "a_table", 7 }, { "a_pos", 0.3f }, { "a_uni", 3 }, { "a_detune", 0.18f },
            { "flt_type", 1 }, { "flt_cutoff", 3000 },
            { "amp_a", 1.0f }, { "amp_s", 0.9f }, { "amp_r", 2.0f },
            { "m1_src", 4 }, { "m1_dst", 1 }, { "m1_amt", 0.4f },
            { "m2_src", 4 }, { "m2_dst", 14 }, { "m2_amt", 0.15f },
            { "ch_mix", 0.4f }, { "width", 1.3f }, { "th_drive", 16 }, { "th_tape", 0.6f }, { "master", -12.0f } } },

        { "PWM Dream", "Pad", {
            { "a_table", 1 }, { "a_pos", 0.4f }, { "a_uni", 4 }, { "a_detune", 0.2f }, { "a_width", 1.0f },
            { "flt_type", 0 }, { "flt_cutoff", 3500 },
            { "amp_a", 0.6f }, { "amp_s", 0.9f }, { "amp_r", 2.5f },
            { "lfo1_rate", 0.3f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.5f },
            { "ch_mix", 0.6f }, { "width", 1.4f }, { "th_drive", 4 }, { "th_tape", 0.5f }, { "master", -9.5f } } },

        { "Dark Choir", "Pad", {
            { "a_table", 5 }, { "a_pos", 0.7f }, { "a_uni", 5 }, { "a_detune", 0.22f }, { "a_width", 1.0f },
            { "noise_on", 1 }, { "noise_type", 1 }, { "noise_tone", 2500 }, { "noise_level", 0.06f },
            { "flt_type", 1 }, { "flt_cutoff", 1800 }, { "flt_res", 0.15f },
            { "amp_a", 1.4f }, { "amp_s", 0.9f }, { "amp_r", 2.5f },
            { "lfo1_rate", 0.1f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.35f },
            { "ch_mix", 0.5f }, { "width", 1.4f }, { "th_drive", 6 }, { "th_tape", 0.7f } } },

        //-------------------------------------------------------------------------------- Pluck
        { "Saw Pluck", "Pluck", {
            { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 0.15f },
            { "flt_type", 1 }, { "flt_cutoff", 600 }, { "flt_res", 0.2f }, { "flt_env", 0.6f },
            { "amp_a", 0.001f }, { "amp_d", 0.4f }, { "amp_s", 0.0f }, { "amp_r", 0.3f }, { "amp_vel", 0.6f },
            { "menv_d", 0.25f },
            { "ch_mix", 0.3f }, { "width", 1.2f }, { "th_drive", 8 }, { "master", 3.0f } } },

        { "Glass Pluck", "Pluck", {
            { "a_table", 4 }, { "a_pos", 0.6f },
            { "flt_type", 0 }, { "flt_cutoff", 3000 }, { "flt_env", 0.5f },
            { "amp_a", 0.001f }, { "amp_d", 0.6f }, { "amp_s", 0.0f }, { "amp_r", 0.5f }, { "amp_vel", 0.7f },
            { "menv_d", 0.2f },
            { "m1_src", 5 }, { "m1_dst", 1 }, { "m1_amt", 0.3f },
            { "ch_mix", 0.35f }, { "th_drive", 4 }, { "master", -2.0f } } },

        { "Sync Pluck", "Pluck", {
            { "a_table", 2 }, { "a_pos", 0.3f },
            { "flt_type", 1 }, { "flt_cutoff", 4000 },
            { "amp_a", 0.001f }, { "amp_d", 0.35f }, { "amp_s", 0.0f }, { "amp_r", 0.25f }, { "amp_vel", 0.6f },
            { "menv_d", 0.15f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.6f },
            { "ch_mix", 0.25f }, { "th_drive", 10 }, { "master", 3.0f } } },

        { "Mallet", "Pluck", {
            { "a_pos", 0.333f },
            { "b_on", 1 }, { "b_table", 4 }, { "b_pos", 0.3f }, { "b_oct", 2 }, { "b_level", 0.2f },
            { "flt_type", 0 }, { "flt_cutoff", 5000 },
            { "amp_a", 0.001f }, { "amp_d", 0.8f }, { "amp_s", 0.0f }, { "amp_r", 0.6f }, { "amp_vel", 0.8f },
            { "menv_d", 0.06f }, { "m1_src", 3 }, { "m1_dst", 9 }, { "m1_amt", 0.6f },
            { "ch_mix", 0.3f }, { "th_drive", 3 }, { "master", -2.5f } } },

        { "Harp Pluck", "Pluck", {
            { "a_table", 3 }, { "a_pos", 0.6f },
            { "flt_type", 0 }, { "flt_cutoff", 6000 }, { "flt_env", 0.2f },
            { "amp_a", 0.001f }, { "amp_d", 1.2f }, { "amp_s", 0.0f }, { "amp_r", 1.0f }, { "amp_vel", 0.7f },
            { "menv_d", 0.5f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", -0.4f },
            { "ch_mix", 0.35f }, { "width", 1.3f }, { "th_drive", 3 }, { "master", -1.5f } } },

        { "Kalimba", "Pluck", {
            { "a_pos", 0.05f },
            { "b_on", 1 }, { "b_table", 6 }, { "b_pos", 0.4f }, { "b_oct", 1 }, { "b_level", 0.3f },
            { "flt_type", 0 }, { "flt_cutoff", 7000 },
            { "amp_a", 0.001f }, { "amp_d", 0.7f }, { "amp_s", 0.0f }, { "amp_r", 0.5f }, { "amp_vel", 0.7f },
            { "menv_d", 0.08f },
            { "m1_src", 3 }, { "m1_dst", 9 }, { "m1_amt", 0.6f },
            { "ch_mix", 0.2f }, { "th_drive", 3 }, { "master", -4.0f } } },

        { "Tube Pluck", "Pluck", {
            { "a_table", 7 }, { "a_pos", 0.5f },
            { "flt_type", 1 }, { "flt_cutoff", 1500 }, { "flt_res", 0.25f }, { "flt_env", 0.5f },
            { "amp_a", 0.001f }, { "amp_d", 0.5f }, { "amp_s", 0.0f }, { "amp_r", 0.3f }, { "amp_vel", 0.6f },
            { "menv_d", 0.2f },
            { "ch_mix", 0.25f }, { "th_drive", 18 }, { "th_tape", 0.4f }, { "master", 0.0f } } },

        //--------------------------------------------------------------------------------- Keys
        { "Electric Keys", "Keys", {
            { "a_pos", 0.1f },
            { "b_on", 1 }, { "b_table", 4 }, { "b_pos", 0.2f }, { "b_oct", 1 }, { "b_level", 0.3f },
            { "flt_type", 0 }, { "flt_cutoff", 6000 },
            { "amp_a", 0.002f }, { "amp_d", 2.0f }, { "amp_s", 0.3f }, { "amp_r", 0.5f }, { "amp_vel", 0.7f },
            { "menv_d", 0.3f },
            { "lfo1_rate", 5.0f }, { "lfo1_retrig", 0 },
            { "m1_src", 3 }, { "m1_dst", 9 }, { "m1_amt", 0.5f },
            { "m2_src", 1 }, { "m2_dst", 17 }, { "m2_amt", 0.1f },
            { "ch_mix", 0.3f }, { "th_drive", 8 }, { "th_tape", 0.3f }, { "master", -9.0f } } },

        { "Soft Piano", "Keys", {
            { "a_pos", 0.45f },
            { "flt_type", 0 }, { "flt_cutoff", 2500 }, { "flt_key", 0.6f }, { "flt_env", 0.3f },
            { "amp_a", 0.002f }, { "amp_d", 2.5f }, { "amp_s", 0.0f }, { "amp_r", 0.6f }, { "amp_vel", 0.8f },
            { "menv_d", 0.8f },
            { "m1_src", 5 }, { "m1_dst", 14 }, { "m1_amt", 0.2f },
            { "ch_mix", 0.2f }, { "th_drive", 5 }, { "th_tape", 0.3f } } },

        { "Tine Bell", "Keys", {
            { "a_table", 4 }, { "a_pos", 0.8f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.0f }, { "b_oct", 2 }, { "b_level", 0.25f },
            { "flt_type", 0 }, { "flt_cutoff", 10000 },
            { "amp_a", 0.001f }, { "amp_d", 3.0f }, { "amp_s", 0.0f }, { "amp_r", 2.0f }, { "amp_vel", 0.7f },
            { "ch_mix", 0.4f }, { "width", 1.3f }, { "th_drive", 2 } } },

        { "Drawbar Organ", "Keys", {
            { "a_table", 3 }, { "a_pos", 0.6f },
            { "b_on", 1 }, { "b_table", 3 }, { "b_pos", 0.2f }, { "b_oct", -1 }, { "b_level", 0.4f },
            { "flt_on", 0 },
            { "amp_a", 0.004f }, { "amp_s", 1.0f }, { "amp_r", 0.08f }, { "amp_vel", 0.0f },
            { "ch_mix", 0.4f }, { "ch_rate", 4.5f }, { "ch_depth", 0.35f }, { "th_drive", 10 }, { "th_tape", 0.35f }, { "master", -10.5f } } },

        { "Clav Funk", "Keys", {
            { "a_table", 1 }, { "a_pos", 0.8f },
            { "flt_type", 0 }, { "flt_cutoff", 3500 }, { "flt_res", 0.3f }, { "flt_env", 0.4f },
            { "amp_a", 0.001f }, { "amp_d", 0.3f }, { "amp_s", 0.15f }, { "amp_r", 0.08f }, { "amp_vel", 0.8f },
            { "menv_d", 0.1f },
            { "th_drive", 10 }, { "th_tape", 0.3f }, { "master", 2.5f } } },

        //---------------------------------------------------------------------- Strings & Brass
        { "Analog Strings", "Strings & Brass", {
            { "a_pos", 0.667f }, { "a_uni", 5 }, { "a_detune", 0.25f }, { "a_width", 0.9f },
            { "flt_type", 0 }, { "flt_cutoff", 5000 },
            { "amp_a", 0.4f }, { "amp_s", 0.9f }, { "amp_r", 1.2f },
            { "lfo1_rate", 0.3f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 11 }, { "m1_amt", 0.2f },
            { "ch_mix", 0.5f }, { "width", 1.3f }, { "th_drive", 3 } } },

        { "Slow Strings", "Strings & Brass", {
            { "a_table", 1 }, { "a_pos", 0.35f }, { "a_uni", 6 }, { "a_detune", 0.3f }, { "a_width", 1.0f },
            { "flt_type", 1 }, { "flt_cutoff", 3000 },
            { "amp_a", 1.0f }, { "amp_s", 0.9f }, { "amp_r", 1.8f },
            { "ch_mix", 0.6f }, { "width", 1.4f }, { "th_drive", 3 }, { "th_tape", 0.4f }, { "master", -11.0f } } },

        { "Brass Stab", "Strings & Brass", {
            { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 0.15f },
            { "flt_type", 1 }, { "flt_cutoff", 700 }, { "flt_res", 0.15f }, { "flt_env", 0.55f },
            { "amp_a", 0.01f }, { "amp_d", 0.3f }, { "amp_s", 0.5f }, { "amp_r", 0.15f },
            { "menv_a", 0.01f }, { "menv_d", 0.25f }, { "menv_s", 0.1f },
            { "th_drive", 12 }, { "th_tape", 0.3f }, { "master", -3.0f } } },

        { "Horn Section", "Strings & Brass", {
            { "a_pos", 0.667f },
            { "b_on", 1 }, { "b_table", 1 }, { "b_pos", 0.3f }, { "b_fine", -8 }, { "b_level", 0.5f },
            { "flt_type", 1 }, { "flt_cutoff", 900 }, { "flt_res", 0.1f }, { "flt_env", 0.4f },
            { "amp_a", 0.08f }, { "amp_s", 0.85f }, { "amp_r", 0.35f },
            { "menv_a", 0.1f }, { "menv_d", 0.6f }, { "menv_s", 0.4f },
            { "m1_src", 8 }, { "m1_dst", 14 }, { "m1_amt", 0.25f },
            { "ch_mix", 0.3f }, { "th_drive", 10 }, { "th_tape", 0.35f }, { "master", -10.0f } } },

        { "Synth Cello", "Strings & Brass", {
            { "a_pos", 0.667f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.667f }, { "b_oct", -1 }, { "b_fine", 4 }, { "b_level", 0.4f },
            { "flt_type", 1 }, { "flt_cutoff", 1800 }, { "flt_res", 0.1f },
            { "amp_a", 0.15f }, { "amp_s", 0.9f }, { "amp_r", 0.5f },
            { "lfo1_rate", 5.0f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 2 }, { "m1_amt", 0.003f },
            { "ch_mix", 0.3f }, { "th_drive", 6 }, { "th_tape", 0.35f } } },

        { "Octave Brass", "Strings & Brass", {
            { "a_pos", 0.667f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.667f }, { "b_oct", 1 }, { "b_level", 0.35f },
            { "flt_type", 1 }, { "flt_cutoff", 1200 }, { "flt_env", 0.5f },
            { "amp_a", 0.03f }, { "amp_s", 0.8f }, { "amp_r", 0.25f },
            { "menv_d", 0.4f }, { "menv_s", 0.3f },
            { "th_drive", 14 }, { "th_tape", 0.35f } } },

        //------------------------------------------------------------------------- FX & Texture
        { "Riser Sweep", "FX & Texture", {
            { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 0.35f }, { "a_width", 1.0f }, { "a_level", 0.5f },
            { "noise_on", 1 }, { "noise_level", 0.5f },
            { "flt_type", 2 }, { "flt_cutoff", 600 }, { "flt_res", 0.3f },
            { "amp_a", 2.0f }, { "amp_s", 1.0f }, { "amp_r", 3.0f },
            { "lfo1_sync", 1 }, { "lfo1_div", 1 }, { "lfo1_shape", 2 }, { "lfo1_retrig", 1 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.6f },
            { "ch_mix", 0.4f }, { "width", 1.5f }, { "th_tape", 0.5f }, { "master", 5.0f } } },

        { "Wind", "FX & Texture", {
            { "a_on", 0 },
            { "noise_on", 1 }, { "noise_type", 0 }, { "noise_tone", 14000 }, { "noise_level", 1.0f },
            { "flt_type", 2 }, { "flt_cutoff", 1800 }, { "flt_res", 0.15f },
            { "amp_a", 1.0f }, { "amp_s", 1.0f }, { "amp_r", 3.0f },
            { "lfo1_rate", 0.15f }, { "lfo1_retrig", 0 },
            { "lfo2_rate", 0.4f }, { "lfo2_shape", 5 }, { "lfo2_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.35f },
            { "m2_src", 2 }, { "m2_dst", 15 }, { "m2_amt", 0.2f },
            { "ch_mix", 0.5f }, { "width", 1.6f }, { "th_tape", 0.6f }, { "master", 0.0f } } },

        { "Random Bleeps", "FX & Texture", {
            { "a_table", 4 }, { "a_pos", 0.5f },
            { "flt_type", 0 }, { "flt_cutoff", 3000 }, { "flt_res", 0.3f },
            { "amp_a", 0.001f }, { "amp_d", 0.15f }, { "amp_s", 0.0f }, { "amp_r", 0.15f },
            { "lfo1_sync", 1 }, { "lfo1_div", 12 }, { "lfo1_shape", 5 }, { "lfo1_retrig", 0 },
            { "m1_src", 9 }, { "m1_dst", 1 }, { "m1_amt", 0.8f },
            { "m2_src", 1 }, { "m2_dst", 14 }, { "m2_amt", 0.4f },
            { "ch_mix", 0.4f }, { "width", 1.5f }, { "th_drive", 6 }, { "master", 1.0f } } },

        { "Tape Warble", "FX & Texture", {
            { "a_table", 1 }, { "a_pos", 0.3f }, { "a_uni", 3 }, { "a_detune", 0.15f },
            { "flt_type", 0 }, { "flt_cutoff", 3000 },
            { "amp_a", 0.3f }, { "amp_s", 0.9f }, { "amp_r", 1.5f },
            { "lfo1_rate", 0.4f }, { "lfo1_retrig", 0 },
            { "lfo2_rate", 0.13f }, { "lfo2_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 2 }, { "m1_amt", 0.004f },
            { "m2_src", 2 }, { "m2_dst", 14 }, { "m2_amt", 0.1f },
            { "ch_mix", 0.4f }, { "th_drive", 6 }, { "th_tape", 0.9f }, { "th_bias", -0.4f }, { "master", -10.0f } } },

        { "Metallic Drone", "FX & Texture", {
            { "a_table", 6 }, { "a_pos", 0.7f }, { "a_warp", 3 }, { "a_warpamt", 0.6f }, { "a_uni", 4 }, { "a_detune", 0.2f },
            { "b_on", 1 }, { "b_table", 4 }, { "b_pos", 0.5f }, { "b_semi", 7 }, { "b_level", 0.4f },
            { "flt_type", 1 }, { "flt_cutoff", 4000 },
            { "amp_a", 2.0f }, { "amp_s", 1.0f }, { "amp_r", 4.0f },
            { "lfo1_rate", 0.05f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 3 }, { "m1_amt", 0.4f },
            { "ch_mix", 0.5f }, { "width", 1.5f }, { "th_drive", 20 }, { "th_tape", 0.6f }, { "master", -11.5f } } },

        { "Sub Drop", "FX & Texture", {
            { "a_pos", 0.0f }, { "a_level", 0.9f },
            { "flt_type", 1 }, { "flt_cutoff", 3000 },
            { "amp_a", 0.001f }, { "amp_d", 1.5f }, { "amp_s", 0.0f }, { "amp_r", 0.4f }, { "amp_vel", 0.3f },
            { "menv_a", 0.0005f }, { "menv_d", 1.2f }, { "menv_s", 0.0f },
            { "m1_src", 3 }, { "m1_dst", 2 }, { "m1_amt", 0.5f },
            { "voices", 1 }, { "voice_mode", 1 },
            { "th_drive", 14 }, { "th_tape", 0.3f }, { "master", -2.0f } } },

        { "Glitch Gate", "FX & Texture", {
            { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 0.15f },
            { "flt_type", 1 }, { "flt_cutoff", 3000 }, { "flt_res", 0.2f },
            { "amp_s", 1.0f }, { "amp_r", 0.2f },
            { "lfo1_sync", 1 }, { "lfo1_div", 12 }, { "lfo1_shape", 4 }, { "lfo1_retrig", 1 },
            { "m1_src", 1 }, { "m1_dst", 17 }, { "m1_amt", 0.8f },
            { "ch_mix", 0.3f }, { "th_drive", 10 }, { "master", -10.0f } } },
    };
    return presets;
}

/** Category index of a preset (kNumPresetCategories if the name is not in the list). */
inline int presetCategoryIndex (const Preset& p)
{
    for (int c = 0; c < kNumPresetCategories; ++c)
        if (std::strcmp (p.category, kPresetCategories[c]) == 0)
            return c;
    return kNumPresetCategories;
}

/** Program numbers in browsing order: by category, then by program number. The < / > buttons
    and the editor's menu follow this order; the host's program list keeps program-number order. */
inline const std::vector<int>& presetBrowseOrder()
{
    static const std::vector<int> order = []
    {
        std::vector<int> o;
        const auto& presets = factoryPresets();
        for (int c = 0; c <= kNumPresetCategories; ++c)
            for (int i = 0; i < static_cast<int> (presets.size()); ++i)
                if (presetCategoryIndex (presets[static_cast<size_t> (i)]) == c)
                    o.push_back (i);
        return o;
    }();
    return order;
}

} // namespace anode
