#pragma once

#include <cmath>
#include <cstring>
#include <vector>

#include "Wavetable.h"

namespace anode::dsp
{

/** Wavetables of acoustic instruments, computed from simple models of their spectra (no samples,
    nothing recorded). They are not part of the eight built-in tables: a factory preset that needs
    one gets it in the "User WAV" slot of its oscillator, so the table parameter, old projects and
    the memory of everybody who does not use them stay as they were.

    Two kinds, by what the WT position means:
      - Register (bowed, blown, sung): position 0 ... 1 = C2 ... C7. The harmonics follow the pitch
        while the body resonances / formants stay at their frequencies, as in the real instrument.
        Presets map Note -> WT Pos with position 0.4 and amount 1 (note 60 -> 0.4).
      - Brightness (struck, plucked): position 0 = the dull end of the decay, 1 = the attack.
        Presets map Mod Env (and velocity) -> WT Pos.
*/
namespace InstrumentTables
{
    inline constexpr int kFramesPerTable = 16;
    inline constexpr int kFrameLength = Wavetable::kBaseSize;

    inline constexpr const char* kNames[] = {
        "Piano", "Harpsichord", "Pipe Organ", "Accordion",                             // brightness (organ: stops)
        "Nylon String", "Steel String", "Electric Guitar", "Bass String",              // brightness
        "Violin", "Cello", "Choir Aah", "Choir Ooh",                                   // register
        "Flute", "Clarinet", "Oboe", "Bassoon", "Saxophone", "Trumpet", "Low Brass",   // register
        "Mallet Partials",                                                             // marimba -> vibes -> xylophone
        "Sitar", "Harmonica",                                                          // brightness / register
        "Baglama", "Ud", "Kanun",                                                      // brightness
        "Ney", "Zurna", "Kemence"                                                      // register
    };
    inline constexpr int kCount = static_cast<int> (sizeof (kNames) / sizeof (kNames[0]));

    /** Index of a table name, -1 if there is none. */
    inline int indexOf (const char* name) noexcept
    {
        if (name != nullptr)
            for (int i = 0; i < kCount; ++i)
                if (std::strcmp (kNames[i], name) == 0)
                    return i;
        return -1;
    }

    /** One resonance: 1 at `centre`, falling off over `width` Hz. */
    inline double peak (double f, double centre, double width) noexcept
    {
        const double d = (f - centre) / width;
        return 1.0 / (1.0 + d * d);
    }

    /** Low-pass with `slope` in 6 dB/octave steps above fc. */
    inline double rolloff (double f, double fc, double slope) noexcept
    {
        return std::pow (1.0 + (f / fc) * (f / fc), -0.5 * slope);
    }

    /** String excited at the fraction `at` of its length: harmonics with a node there are weak.
        `floor` keeps a little of them (a finger or a hammer is not a point). */
    inline double comb (int h, double at, double floor) noexcept
    {
        return floor + (1.0 - floor) * std::abs (std::sin (kPi * h * at));
    }

    /** Harmonic h >= 1 of table `index` at position t in [0, 1]. */
    inline double amplitude (int index, double t, int h) noexcept
    {
        const double n = h;
        const double f = 65.406 * std::pow (2.0, 5.0 * t) * n; // register tables: this harmonic's frequency
        auto decay = [&] (double dull, double bright) { return std::exp (-(n - 1.0) * dull * std::pow (bright / dull, t)); };

        switch (index)
        {
            case 0:  return comb (h, 0.12, 0.25) * std::pow (n, -0.75) * decay (0.95, 0.075);
            case 1:  return comb (h, 0.11, 0.15) * std::pow (n, -0.25) * decay (0.30, 0.045);
            case 2:  // stops drawn one after the other: 8', 4', 2 2/3', 2', mixture
            {
                double a = 0.0;
                const int rank[5] = { 1, 2, 3, 4, 8 };
                const double level[5] = { 1.0, 0.7, 0.4, 0.5, 0.35 };
                for (int k = 0; k < 5; ++k)
                    if (h % rank[k] == 0)
                        a += level[k] * clampTo (t * 5.0 - k + 1.0, 0.0, 1.0) * std::pow (static_cast<double> (h / rank[k]), -2.1);
                return a;
            }
            case 3:  return std::pow (n, -0.8) * (0.5 + 0.8 * std::exp (-0.5 * std::pow ((n - 6.0) / 4.0, 2.0))) * decay (0.22, 0.035);

            case 4:  return comb (h, 0.24, 0.12) * std::pow (n, -0.9) * decay (0.85, 0.13);
            case 5:  return comb (h, 0.14, 0.10) * std::pow (n, -0.7) * decay (0.55, 0.05);
            case 6:  return comb (h, 0.22, 0.10) * comb (h, 0.17, 0.2) * std::pow (n, -0.55) * decay (0.60, 0.075);
            case 7:  return comb (h, 0.21, 0.15) * std::pow (n, -0.6) * (h == 1 ? 0.75 : 1.0) * decay (0.95, 0.09);

            case 8:  return std::pow (n, -0.9) * rolloff (f, 4200.0, 2.5)
                          * (0.22 + 0.9 * peak (f, 285.0, 45.0) + 0.8 * peak (f, 470.0, 70.0) + 0.55 * peak (f, 900.0, 180.0) + 0.95 * peak (f, 2600.0, 750.0));
            case 9:  return std::pow (n, -0.9) * rolloff (f, 2600.0, 2.5)
                          * (0.25 + 0.7 * peak (f, 105.0, 25.0) + 0.9 * peak (f, 185.0, 40.0) + 0.6 * peak (f, 400.0, 110.0) + 0.6 * peak (f, 1500.0, 500.0));
            case 10: return std::pow (n, -0.5) * rolloff (f, 4500.0, 3.0)
                          * (0.05 + peak (f, 760.0, 120.0) + 0.65 * peak (f, 1180.0, 130.0) + 0.28 * peak (f, 2800.0, 250.0) + 0.16 * peak (f, 3700.0, 300.0));
            case 11: return std::pow (n, -0.8) * rolloff (f, 3500.0, 3.0)
                          * (0.04 + peak (f, 340.0, 110.0) + 0.35 * peak (f, 720.0, 120.0) + 0.06 * peak (f, 2600.0, 250.0));

            case 12: return h == 1 ? 1.0 : (h == 2 ? 0.75 - 0.5 * t : std::pow (n, -1.3) * (1.0 - 0.6 * t)) * rolloff (f, 2600.0, 2.0);
            case 13: // closed at one end: the even harmonics only appear above about 1.5 kHz
            {
                const double even = 0.06 + 0.75 * clampTo ((f - 1100.0) / 1600.0, 0.0, 1.0);
                return ((h & 1) != 0 ? 1.0 : even) * std::pow (n, -0.75) * rolloff (f, 2300.0, 2.5);
            }
            case 14: return std::pow (n, -0.35) * rolloff (f, 3800.0, 3.0) * (0.16 + peak (f, 1080.0, 260.0) + 0.55 * peak (f, 2900.0, 450.0));
            case 15: return std::pow (n, -0.5) * rolloff (f, 2000.0, 2.5) * (0.15 + peak (f, 470.0, 110.0) + 0.35 * peak (f, 1150.0, 250.0));
            case 16: return std::pow (n, -0.65) * rolloff (f, 3400.0, 2.5)
                          * (0.3 + 0.9 * peak (f, 560.0, 200.0) + 0.6 * peak (f, 1250.0, 300.0) + 0.45 * peak (f, 2700.0, 600.0));
            case 17: return std::pow (n, -0.35) * rolloff (f, 3000.0, 3.0) * (0.25 + 0.95 * peak (f, 1300.0, 650.0));
            case 18: return std::pow (n, -0.5) * rolloff (f, 1300.0, 2.6) * (0.35 + 0.9 * peak (f, 480.0, 260.0));

            case 19: // only the partials above the fundamental, which the preset's other oscillator plays
            {
                const double marimba = h == 4 ? 1.0 : (h == 10 ? 0.45 : 0.0);
                const double vibes   = h == 4 ? 1.0 : (h == 9 ? 0.18 : 0.0);
                const double xylo    = h == 3 ? 1.0 : (h == 6 ? 0.55 : (h == 11 ? 0.35 : 0.0));
                return t < 0.5 ? marimba + 2.0 * t * (vibes - marimba) : vibes + (2.0 * t - 1.0) * (xylo - vibes);
            }

            case 20: // the string grazes the bridge: a band of high harmonics sweeps down as it decays
                return comb (h, 0.10, 0.25) * std::pow (n, -0.8) * decay (0.35, 0.05) + 0.16 * std::exp (-0.5 * std::pow ((n - 4.0 - 20.0 * t) / 3.5, 2.0));
            case 21: return std::pow (n, -0.45) * rolloff (f, 4200.0, 2.5) * (0.35 + 0.8 * peak (f, 1900.0, 700.0));

            case 22: return comb (h, 0.09, 0.12) * std::pow (n, -0.45) * (0.45 + std::exp (-0.5 * std::pow ((n - 5.0) / 3.0, 2.0))) * decay (0.42, 0.045);
            case 23: return comb (h, 0.20, 0.10) * std::pow (n, -0.7) * (h == 1 ? 0.8 : 1.0) * decay (0.75, 0.12);
            case 24: return comb (h, 0.07, 0.12) * std::pow (n, -0.35) * decay (0.45, 0.05);

            case 25: return (h == 1 ? 0.35 + 0.65 * t : h == 2 ? 1.0 - 0.45 * t : h == 3 ? 0.55 - 0.3 * t : 0.9 * std::pow (n, -1.5)) * rolloff (f, 2800.0, 2.0);
            case 26: return std::pow (n, -0.15) * rolloff (f, 4300.0, 3.0) * (0.12 + peak (f, 1450.0, 350.0) + 0.75 * peak (f, 3100.0, 600.0));
            default: return std::pow (n, -0.75) * rolloff (f, 3300.0, 2.5)
                          * (0.2 + 0.8 * peak (f, 420.0, 70.0) + peak (f, 830.0, 130.0) + 0.75 * peak (f, 1900.0, 450.0));
        }
    }

    /** kFramesPerTable consecutive frames of 2048 samples, every frame peaking at 0.98: the form
        in which user wavetables are imported and stored. Allocates; not for the audio thread. */
    inline std::vector<float> frames (int index)
    {
        index = clampTo (index, 0, kCount - 1);
        std::vector<float> out (static_cast<size_t> (kFramesPerTable * kFrameLength));
        std::vector<double> re, im;
        for (int f = 0; f < kFramesPerTable; ++f)
        {
            const double t = f / double (kFramesPerTable - 1);
            re.assign (static_cast<size_t> (kFrameLength), 0.0);
            im.assign (static_cast<size_t> (kFrameLength), 0.0);
            for (int h = 1; h <= 512; ++h)
            {
                // Fixed scattered phases, equal in all frames: a low crest factor, and frames
                // that crossfade without cancelling.
                const double phase = kTwoPi * WavetableBuilder::frac (0.6180339887 * h * (h - 1) * 0.5);
                const double a = 0.5 * amplitude (index, t, h), c = a * std::cos (phase), s = a * std::sin (phase);
                re[static_cast<size_t> (h)] = c;
                im[static_cast<size_t> (h)] = s;
                re[static_cast<size_t> (kFrameLength - h)] = c;
                im[static_cast<size_t> (kFrameLength - h)] = -s;
            }
            fftInPlace (re.data(), im.data(), kFrameLength, true);
            double top = 1.0e-12;
            for (double v : re) top = std::max (top, std::abs (v));
            for (int i = 0; i < kFrameLength; ++i)
                out[static_cast<size_t> (f * kFrameLength + i)] = static_cast<float> (0.98 * re[static_cast<size_t> (i)] / top);
        }
        return out;
    }
} // namespace InstrumentTables

} // namespace anode::dsp
