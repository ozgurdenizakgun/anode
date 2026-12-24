// Renders the Anode demo clips: factory presets, each playing a short fixed MIDI phrase,
// through the real AnodeAudioProcessor (offline, 512-sample blocks), as 48 kHz / 24-bit stereo WAV.
//
//   anode_render_demo [out-dir]        (default: docs/demos)
//
// Nothing is normalised or processed afterwards: the files are the plug-in's own output at the
// preset's own level. Writes <out-dir>/demos.json with the level of every clip.

#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

#include "PluginProcessor.h"
#include "Presets.h"

namespace
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 512;

struct Note { double beat, length; int number; float velocity; };
struct Cc   { double beat; int controller, value; };
struct Bend { double beat; float value; }; // -1 ... 1

struct Demo
{
    const char* file;
    const char* preset;
    const char* description;
    double bpm, lengthBeats;
    std::vector<Note> notes;
    std::vector<Cc> ccs;
    std::vector<Bend> bends;
};

int findPreset (const char* name)
{
    const auto& presets = anode::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].name == name)
            return static_cast<int> (i);
    return -1;
}

std::vector<Demo> demos()
{
    std::vector<Demo> d;

    // 1. Sub / 808: a 140 bpm pattern; the overlapping notes in bar 2 slide (mono + glide)
    d.push_back ({ "anode_sub_808.wav", "Sub 808", "808-style sub: pitch-drop attack, mono glide, Thermion 14 dB",
                   140.0, 18.0,
                   { { 0.0, 1.4, 33, 1.0f }, { 1.5, 0.4, 33, 0.8f }, { 2.0, 1.8, 36, 0.95f },
                     { 4.0, 1.2, 33, 1.0f }, { 5.0, 1.0, 40, 0.9f },                 // overlap -> glide up
                     { 6.0, 1.9, 31, 1.0f },
                     { 8.0, 1.4, 33, 1.0f }, { 9.5, 0.4, 33, 0.8f }, { 10.0, 1.8, 36, 0.95f },
                     { 12.0, 1.2, 28, 1.0f }, { 13.0, 2.5, 33, 1.0f } },          // overlap -> glide
                   {}, {} });

    // 2. Reese bass: legato line at 120 bpm, mod wheel opens the filter LFO in the second half
    d.push_back ({ "anode_reese_bass.wav", "Tube Reese Bass", "Legato reese: detuned saws, wavetable B, Thermion 18 dB",
                   120.0, 17.0,
                   { { 0.0, 3.0, 36, 0.9f }, { 2.9, 1.1, 39, 0.9f }, { 3.9, 4.1, 34, 0.9f },
                     { 8.0, 3.0, 36, 0.9f }, { 10.9, 1.1, 41, 0.9f }, { 11.9, 4.1, 39, 0.9f } },
                   { { 0.0, 1, 0 }, { 8.0, 1, 40 }, { 12.0, 1, 90 } }, {} });

    // 3. Pad: four slow chords, poly
    d.push_back ({ "anode_vowel_pad.wav", "Vowel Pad", "Poly pad: four chords, formant wavetable sweep",
                   90.0, 18.0,
                   { { 0.0, 3.8, 48, 0.7f }, { 0.0, 3.8, 55, 0.7f }, { 0.0, 3.8, 60, 0.7f }, { 0.0, 3.8, 63, 0.7f },
                     { 4.0, 3.8, 44, 0.7f }, { 4.0, 3.8, 51, 0.7f }, { 4.0, 3.8, 60, 0.7f }, { 4.0, 3.8, 63, 0.7f },
                     { 8.0, 3.8, 46, 0.7f }, { 8.0, 3.8, 53, 0.7f }, { 8.0, 3.8, 58, 0.7f }, { 8.0, 3.8, 62, 0.7f },
                     { 12.0, 4.0, 43, 0.7f }, { 12.0, 4.0, 50, 0.7f }, { 12.0, 4.0, 55, 0.7f }, { 12.0, 4.0, 62, 0.7f } },
                   {}, {} });

    // 4. Lead: legato melody, a pitch-bend scoop, mod wheel vibrato on the long note
    d.push_back ({ "anode_sync_lead.wav", "Sync Lead", "Legato sync lead: glide, pitch bend, mod-wheel vibrato",
                   128.0, 17.0,
                   { { 0.0, 1.0, 72, 0.9f }, { 0.95, 0.55, 75, 0.85f }, { 1.45, 0.55, 77, 0.85f }, { 1.95, 2.0, 79, 0.9f },
                     { 4.0, 0.5, 77, 0.85f }, { 4.45, 0.55, 75, 0.85f }, { 4.95, 1.05, 72, 0.85f }, { 5.95, 2.0, 70, 0.85f },
                     { 8.0, 1.0, 72, 0.9f }, { 8.95, 1.05, 75, 0.85f }, { 9.95, 1.05, 79, 0.9f }, { 10.95, 5.0, 84, 0.95f } },
                   { { 0.0, 1, 0 }, { 12.5, 1, 70 }, { 14.0, 1, 110 } },
                   { { 10.95, -0.5f }, { 11.1, -0.3f }, { 11.25, -0.12f }, { 11.4, 0.0f } } });

    // 5.-7. Live instruments (v1.4)
    d.push_back ({ "anode_grand_piano.wav", "Grand Piano", "Live instrument: broken chords in C major, played softer and louder",
                   84.0, 18.0,
                   { { 0.0, 3.9, 48, 0.7f }, { 0.5, 3.4, 55, 0.5f }, { 1.0, 2.9, 64, 0.6f }, { 1.5, 0.5, 67, 0.55f }, { 2.0, 1.0, 72, 0.8f }, { 3.0, 1.0, 71, 0.6f },
                     { 4.0, 3.9, 45, 0.7f }, { 4.5, 3.4, 52, 0.5f }, { 5.0, 2.9, 60, 0.6f }, { 5.5, 0.5, 64, 0.55f }, { 6.0, 1.0, 69, 0.8f }, { 7.0, 1.0, 67, 0.6f },
                     { 8.0, 3.9, 41, 0.75f }, { 8.5, 3.4, 53, 0.5f }, { 9.0, 2.9, 57, 0.6f }, { 9.5, 0.5, 65, 0.6f }, { 10.0, 1.0, 72, 0.9f }, { 11.0, 1.0, 69, 0.65f },
                     { 12.0, 1.9, 43, 0.7f }, { 12.5, 1.4, 55, 0.5f }, { 13.0, 0.9, 62, 0.6f }, { 13.5, 0.5, 65, 0.55f },
                     { 14.0, 4.0, 36, 0.7f }, { 14.0, 4.0, 52, 0.55f }, { 14.0, 4.0, 60, 0.55f }, { 14.0, 4.0, 64, 0.65f } },
                   {}, {} });
    d.push_back ({ "anode_solo_violin.wav", "Solo Violin", "Live instrument: a slow line in A minor",
                   72.0, 17.0,
                   { { 0.0, 2.0, 69, 0.6f }, { 2.0, 1.0, 72, 0.65f }, { 3.0, 1.0, 74, 0.7f }, { 4.0, 3.0, 76, 0.8f }, { 7.0, 1.0, 74, 0.65f },
                     { 8.0, 1.5, 72, 0.7f }, { 9.5, 0.5, 71, 0.6f }, { 10.0, 2.0, 69, 0.65f }, { 12.0, 1.0, 71, 0.6f }, { 13.0, 3.5, 69, 0.55f } },
                   {}, {} });
    d.push_back ({ "anode_baglama.wav", "Baglama", "Live instrument: a phrase in Hicaz on D",
                   104.0, 18.0,
                   { { 0.0, 1.0, 62, 0.85f }, { 1.0, 0.5, 63, 0.6f }, { 1.5, 0.5, 62, 0.6f }, { 2.0, 1.0, 66, 0.75f }, { 3.0, 1.0, 67, 0.7f },
                     { 4.0, 1.5, 69, 0.85f }, { 5.5, 0.5, 67, 0.6f }, { 6.0, 1.0, 66, 0.75f }, { 7.0, 1.0, 63, 0.65f },
                     { 8.0, 1.0, 69, 0.85f }, { 9.0, 0.5, 70, 0.65f }, { 9.5, 0.5, 69, 0.6f }, { 10.0, 1.0, 67, 0.75f }, { 11.0, 1.0, 66, 0.7f },
                     { 12.0, 0.5, 67, 0.75f }, { 12.5, 0.5, 66, 0.6f }, { 13.0, 0.5, 63, 0.65f }, { 13.5, 0.5, 66, 0.6f }, { 14.0, 3.5, 62, 0.85f }, { 14.0, 3.5, 50, 0.6f } },
                   {}, {} });
    return d;
}

/** Gives the processor the demo's tempo, so tempo-synced LFOs follow it. */
struct DemoPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setIsPlaying (true);
        return info;
    }
};

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (kRate).withNumChannels (2).withBitsPerSample (24);
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, options);
    return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "docs/demos");
    outDir.createDirectory();

    std::ofstream json (outDir.getChildFile ("demos.json").getFullPathName().toStdString());
    json << "{\n  \"sample_rate\": " << kRate << ", \"bits\": 24, \"channels\": 2, \"block\": " << kBlock
         << ",\n  \"note\": \"raw plug-in output at the preset's level, no normalisation or post-processing\",\n  \"clips\": [\n";

    int failures = 0;
    const auto list = demos();
    for (size_t di = 0; di < list.size(); ++di)
    {
        const auto& demo = list[di];
        const int program = findPreset (demo.preset);
        if (program < 0)
        {
            std::fprintf (stderr, "preset not found: %s\n", demo.preset);
            ++failures;
            continue;
        }

        anode::AnodeAudioProcessor processor;
        processor.setCurrentProgram (program);
        processor.prepareToPlay (kRate, kBlock);
        DemoPlayHead playHead;
        playHead.bpm = demo.bpm;
        processor.setPlayHead (&playHead);

        const double samplesPerBeat = kRate * 60.0 / demo.bpm;
        auto at = [&] (double beat) { return static_cast<int64_t> (std::llround (beat * samplesPerBeat)); };

        juce::MidiBuffer all; // whole phrase, sample positions from 0
        for (const auto& n : demo.notes)
        {
            all.addEvent (juce::MidiMessage::noteOn (1, n.number, n.velocity), static_cast<int> (at (n.beat)));
            all.addEvent (juce::MidiMessage::noteOff (1, n.number), static_cast<int> (at (n.beat + n.length)));
        }
        for (const auto& c : demo.ccs)
            all.addEvent (juce::MidiMessage::controllerEvent (1, c.controller, c.value), static_cast<int> (at (c.beat)));
        for (const auto& b : demo.bends)
            all.addEvent (juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, juce::roundToInt (8192.0f + b.value * 8192.0f))),
                          static_cast<int> (at (b.beat)));

        const int total = static_cast<int> (at (demo.lengthBeats));
        juce::AudioBuffer<float> out (2, total), block (2, kBlock);
        juce::MidiBuffer midi;
        for (int pos = 0; pos < total; pos += kBlock)
        {
            const int n = std::min (kBlock, total - pos);
            midi.clear();
            midi.addEvents (all, pos, n, -pos);
            block.setSize (2, n, false, false, true);
            block.clear();
            playHead.ppq = pos / samplesPerBeat;
            processor.processBlock (block, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, pos, block, ch, 0, n);
        }

        double peak = 0.0, energy = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < total; ++i)
            {
                const double v = out.getSample (ch, i);
                peak = std::max (peak, std::abs (v));
                energy += v * v;
            }
        const double rmsDb = 10.0 * std::log10 (std::max (energy / (2.0 * total), 1.0e-20));
        const double peakDb = 20.0 * std::log10 (std::max (peak, 1.0e-10));

        const auto file = outDir.getChildFile (demo.file);
        const bool ok = writeWav (file, out);
        failures += ok ? 0 : 1;
        std::printf ("%-24s %-16s %5.1f s  peak %6.1f dBFS  RMS %6.1f dBFS  %s\n", demo.file, demo.preset,
                     total / kRate, peakDb, rmsDb, ok ? "written" : "WRITE FAILED");

        json << (di ? ",\n" : "") << "    {\"file\": \"" << demo.file << "\", \"preset\": \"" << demo.preset << "\", \"description\": \""
             << demo.description << "\", \"bpm\": " << demo.bpm << ", \"seconds\": " << total / kRate
             << ", \"peak_dbfs\": " << peakDb << ", \"rms_dbfs\": " << rmsDb << "}";
    }
    json << "\n  ]\n}\n";
    return failures == 0 ? 0 : 1;
}
