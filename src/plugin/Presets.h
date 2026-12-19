#pragma once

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
struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets = {
        { "Init", {} },

        { "Anode Supersaw", {
            { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 0.42f }, { "a_width", 0.9f }, { "a_level", 0.8f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.667f }, { "b_oct", -1 }, { "b_uni", 5 }, { "b_detune", 0.3f }, { "b_level", 0.45f },
            { "flt_type", 1 }, { "flt_cutoff", 7000 }, { "flt_res", 0.12f },
            { "amp_a", 0.01f }, { "amp_r", 0.45f },
            { "th_drive", 8 }, { "th_tape", 0.35f }, { "ch_mix", 0.35f }, { "width", 1.25f },
            { "m1_src", 7 }, { "m1_dst", 11 }, { "m1_amt", 0.4f } } },

        { "Tube Reese Bass", {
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

        { "Glass Keys", {
            { "a_table", 4 }, { "a_pos", 0.25f }, { "a_level", 0.7f },
            { "b_on", 1 }, { "b_table", 0 }, { "b_pos", 0.0f }, { "b_oct", 1 }, { "b_level", 0.25f },
            { "flt_type", 0 }, { "flt_cutoff", 12000 },
            { "amp_a", 0.002f }, { "amp_d", 1.6f }, { "amp_s", 0.0f }, { "amp_r", 0.9f }, { "amp_vel", 0.8f },
            { "menv_d", 0.9f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.45f },
            { "m2_src", 5 }, { "m2_dst", 1 }, { "m2_amt", 0.25f },
            { "th_drive", 4 }, { "th_tape", 0.2f }, { "ch_mix", 0.4f } } },

        { "Vowel Pad", {
            { "a_table", 5 }, { "a_uni", 4 }, { "a_detune", 0.25f }, { "a_width", 0.8f },
            { "b_on", 1 }, { "b_table", 5 }, { "b_pos", 0.6f }, { "b_semi", 7 }, { "b_uni", 3 }, { "b_level", 0.5f },
            { "flt_type", 0 }, { "flt_cutoff", 6000 },
            { "amp_a", 0.9f }, { "amp_d", 1.0f }, { "amp_s", 0.85f }, { "amp_r", 2.2f },
            { "lfo1_rate", 0.12f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 0 },
            { "lfo2_rate", 0.07f }, { "lfo2_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.5f },
            { "m2_src", 2 }, { "m2_dst", 6 }, { "m2_amt", 0.4f },
            { "th_drive", 5 }, { "th_tape", 0.45f }, { "ch_mix", 0.55f }, { "width", 1.4f } } },

        { "Sync Lead", {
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

        { "PWM Strings", {
            { "a_table", 1 }, { "a_pos", 0.3f }, { "a_uni", 5 }, { "a_detune", 0.3f }, { "a_width", 0.9f },
            { "flt_type", 0 }, { "flt_cutoff", 4500 },
            { "amp_a", 0.35f }, { "amp_s", 0.9f }, { "amp_r", 1.2f },
            { "lfo1_rate", 0.45f }, { "lfo1_shape", 1 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 1 }, { "m1_amt", 0.35f },
            { "ch_mix", 0.6f }, { "width", 1.3f }, { "th_drive", 3 } } },

        { "Fold Pluck", {
            { "a_table", 6 }, { "a_pos", 0.1f },
            { "flt_type", 1 }, { "flt_cutoff", 1800 }, { "flt_res", 0.3f }, { "flt_env", 0.45f },
            { "amp_a", 0.001f }, { "amp_d", 0.45f }, { "amp_s", 0.0f }, { "amp_r", 0.3f }, { "amp_vel", 0.7f },
            { "menv_d", 0.25f },
            { "m1_src", 3 }, { "m1_dst", 1 }, { "m1_amt", 0.55f },
            { "m2_src", 5 }, { "m2_dst", 14 }, { "m2_amt", 0.2f },
            { "th_drive", 9 }, { "th_tape", 0.25f }, { "ch_mix", 0.25f }, { "master", 0.0f } } },

        { "Harmonic Organ", {
            { "a_table", 3 }, { "a_pos", 0.35f },
            { "b_on", 1 }, { "b_table", 3 }, { "b_pos", 0.15f }, { "b_oct", 1 }, { "b_level", 0.35f },
            { "flt_on", 0 },
            { "amp_a", 0.004f }, { "amp_s", 1.0f }, { "amp_r", 0.12f }, { "amp_vel", 0.1f },
            { "lfo1_rate", 6.2f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 17 }, { "m1_amt", 0.08f },
            { "m2_src", 7 }, { "m2_dst", 1 }, { "m2_amt", 0.6f },
            { "th_drive", 14 }, { "th_tape", 0.4f }, { "ch_mix", 0.5f }, { "ch_rate", 5.0f }, { "ch_depth", 0.3f } } },

        { "Wobble Bass 1/8", {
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

        { "Tape Choir", {
            { "a_table", 5 }, { "a_pos", 0.1f }, { "a_uni", 6 }, { "a_detune", 0.2f }, { "a_width", 1.0f },
            { "noise_on", 1 }, { "noise_type", 1 }, { "noise_tone", 3000 }, { "noise_level", 0.12f },
            { "flt_type", 2 }, { "flt_cutoff", 1400 }, { "flt_res", 0.35f },
            { "amp_a", 1.2f }, { "amp_s", 0.9f }, { "amp_r", 2.5f },
            { "lfo1_rate", 0.2f }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.12f },
            { "m2_src", 9 }, { "m2_dst", 1 }, { "m2_amt", 0.6f },
            { "th_drive", 6 }, { "th_tape", 0.8f }, { "th_bias", -0.3f }, { "ch_mix", 0.5f }, { "width", 1.5f }, { "master", 0.0f } } },

        { "Mirror Bell", {
            { "a_table", 0 }, { "a_pos", 0.2f }, { "a_warp", 3 }, { "a_warpamt", 0.7f },
            { "b_on", 1 }, { "b_table", 4 }, { "b_pos", 0.6f }, { "b_semi", 12 }, { "b_fine", 7 }, { "b_level", 0.35f },
            { "flt_type", 0 }, { "flt_cutoff", 9000 },
            { "amp_a", 0.001f }, { "amp_d", 2.5f }, { "amp_s", 0.0f }, { "amp_r", 2.0f },
            { "menv_d", 1.5f },
            { "m1_src", 3 }, { "m1_dst", 3 }, { "m1_amt", -0.5f },
            { "ch_mix", 0.45f }, { "th_drive", 2 } } },

        { "Acid Squelch", {
            { "a_table", 1 }, { "a_pos", 0.0f },
            { "flt_type", 1 }, { "flt_cutoff", 250 }, { "flt_res", 0.82f }, { "flt_drive", 0.5f }, { "flt_env", 0.55f }, { "flt_key", 0.5f },
            { "amp_a", 0.001f }, { "amp_d", 0.3f }, { "amp_s", 0.6f }, { "amp_r", 0.08f },
            { "menv_d", 0.22f },
            { "m1_src", 5 }, { "m1_dst", 14 }, { "m1_amt", 0.25f },
            { "voices", 1 }, { "voice_mode", 2 }, { "glide", 0.07f },
            { "th_drive", 20 }, { "th_tape", 0.4f }, { "th_bias", 0.4f } } },

        { "Dust Noise Sweep", {
            { "a_on", 0 },
            { "noise_on", 1 }, { "noise_type", 0 }, { "noise_tone", 16000 }, { "noise_level", 1.0f },
            { "flt_type", 2 }, { "flt_cutoff", 1800 }, { "flt_res", 0.15f },
            { "amp_a", 1.5f }, { "amp_s", 1.0f }, { "amp_r", 3.0f },
            { "lfo1_sync", 1 }, { "lfo1_div", 1 }, { "lfo1_shape", 2 }, { "lfo1_retrig", 0 },
            { "m1_src", 1 }, { "m1_dst", 14 }, { "m1_amt", 0.45f },
            { "th_tape", 0.9f }, { "ch_mix", 0.6f }, { "width", 1.6f }, { "master", 6.0f } } },

        { "Analog Brass", {
            { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 0.18f },
            { "b_on", 1 }, { "b_table", 1 }, { "b_pos", 0.25f }, { "b_fine", -6 }, { "b_level", 0.55f },
            { "flt_type", 1 }, { "flt_cutoff", 900 }, { "flt_res", 0.15f }, { "flt_env", 0.4f },
            { "amp_a", 0.05f }, { "amp_s", 0.85f }, { "amp_r", 0.3f },
            { "menv_a", 0.08f }, { "menv_d", 0.5f }, { "menv_s", 0.35f },
            { "m1_src", 5 }, { "m1_dst", 14 }, { "m1_amt", 0.15f },
            { "m2_src", 8 }, { "m2_dst", 14 }, { "m2_amt", 0.2f },
            { "th_drive", 10 }, { "th_tape", 0.35f } } },

        { "Thermion Drive Demo", {
            { "a_table", 7 }, { "a_pos", 0.15f }, { "a_uni", 2 }, { "a_detune", 0.1f },
            { "sub_on", 1 }, { "sub_level", 0.3f },
            { "flt_type", 0 }, { "flt_cutoff", 3500 },
            { "amp_a", 0.003f }, { "amp_s", 0.9f }, { "amp_r", 0.3f },
            { "m1_src", 7 }, { "m1_dst", 1 }, { "m1_amt", 0.8f },
            { "th_drive", 26 }, { "th_tape", 0.7f }, { "th_bias", 0.5f }, { "th_os", 2 }, { "th_osfilter", 1 } } },

        // v1.1, appended so the program numbers of the 16 presets above stay the same
        { "Sub 808", {
            { "a_pos", 0.0f }, { "a_level", 0.9f },
            { "flt_type", 1 }, { "flt_cutoff", 2500 }, { "flt_res", 0.1f },
            { "amp_a", 0.001f }, { "amp_d", 1.4f }, { "amp_s", 0.0f }, { "amp_r", 0.35f }, { "amp_vel", 0.4f },
            { "menv_a", 0.0005f }, { "menv_d", 0.07f }, { "menv_s", 0.0f },
            { "m1_src", 3 }, { "m1_dst", 2 }, { "m1_amt", 0.5f },
            { "voices", 1 }, { "voice_mode", 1 }, { "glide", 0.05f },
            { "th_drive", 14 }, { "th_tape", 0.3f }, { "master", 0.0f } } },
    };
    return presets;
}

} // namespace anode
