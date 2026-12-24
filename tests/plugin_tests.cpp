// Tests that need the real AnodeAudioProcessor (JUCE): factory-preset level audit, fast preset
// switching, project state round trip with an embedded user wavetable, and the asynchronous
// .wav import.
//
//   plugin_tests <results-dir>
//
// Writes <results-dir>/presets_audit.json and <results-dir>/plugin_tests.json.
// Exit code 0 only if every check passes.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "ParamSpec.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Presets.h"
#include "InstrumentTables.h"

static int gChecks = 0, gFailures = 0;

#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        ++gChecks;                                                             \
        if (! (cond)) {                                                        \
            ++gFailures;                                                       \
            std::printf ("    FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond);   \
            std::printf (__VA_ARGS__);                                         \
            std::printf ("\n");                                                \
        }                                                                      \
    } while (false)

static void section (const char* name) { std::printf ("\n[%s]\n", name); }

using Clock = std::chrono::steady_clock;
static double msSince (Clock::time_point t) { return std::chrono::duration<double, std::milli> (Clock::now() - t).count(); }

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;

/** Renders `blocks` blocks; `midiAt (block, midi)` adds the events of a block. */
template <typename MidiFn>
static std::vector<float> render (anode::AnodeAudioProcessor& p, int blocks, MidiFn&& midiAt, std::vector<float>* right = nullptr,
                                  std::vector<float>* limiterGain = nullptr)
{
    std::vector<float> out;
    juce::AudioBuffer<float> buffer (2, kBlock);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        midi.clear();
        midiAt (b, midi);
        buffer.clear();
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + kBlock);
        if (right != nullptr)
            right->insert (right->end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + kBlock);
        if (limiterGain != nullptr)
            limiterGain->push_back (p.getEngine().getLimiterGain());
    }
    return out;
}

static double maxStep (const std::vector<float>& x, size_t from, size_t to)
{
    double m = 0.0;
    for (size_t i = std::max<size_t> (1, from); i < std::min (to, x.size()); ++i)
        m = std::max (m, static_cast<double> (std::abs (x[i] - x[i - 1])));
    return m;
}

static double db (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-12)); }

// The same test chord for every preset: C3 E3 G3 C4 (mono presets play the last key, C4),
// velocity 0.8, held 2 s, then 1 s of release.
static const int kChord[] = { 48, 52, 55, 60 };
static void chordAt (int block, juce::MidiBuffer& midi)
{
    if (block == 0)
        for (int n : kChord) midi.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
    if (block == static_cast<int> (2.0 * kRate / kBlock))
        for (int n : kChord) midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
}

//==================================================================================================
struct PresetStats { std::string name; double loudDb, heldRmsDb, peakDb, dc, limiterPct, steadyStep, attackStep; };

static std::vector<PresetStats> testPresetAudit (const juce::File& resultsDir)
{
    section ("Factory presets: level, peak, DC and limiter activity for one fixed chord");
    std::vector<PresetStats> stats;
    const auto& presets = anode::factoryPresets();
    const int blocks = static_cast<int> (3.0 * kRate / kBlock);
    const size_t heldFrom = static_cast<size_t> (0.25 * kRate), heldTo = static_cast<size_t> (2.0 * kRate);

    for (int i = 0; i < static_cast<int> (presets.size()); ++i)
    {
        anode::AnodeAudioProcessor p;
        p.setCurrentProgram (i);
        p.prepareToPlay (kRate, kBlock);
        std::vector<float> R, gains;
        const auto L = render (p, blocks, chordAt, &R, &gains);

        double e = 0.0, sum = 0.0, peak = 0.0;
        for (size_t k = heldFrom; k < heldTo; ++k)
        {
            const double m = 0.5 * (L[k] + R[k]);
            e += 0.5 * (double (L[k]) * L[k] + double (R[k]) * R[k]);
            sum += m;
        }
        for (size_t k = 0; k < L.size(); ++k)
            peak = std::max ({ peak, static_cast<double> (std::abs (L[k])), static_cast<double> (std::abs (R[k])) });

        const size_t n = heldTo - heldFrom;

        // loudest 400 ms window (100 ms hop) over the whole 3 s: fair to plucks and sweeps,
        // whose held-part RMS says little about how loud they sound when played
        const size_t win = static_cast<size_t> (0.4 * kRate), hop = static_cast<size_t> (0.1 * kRate);
        double loud = 0.0;
        for (size_t w = 0; w + win <= L.size(); w += hop)
        {
            double we = 0.0;
            for (size_t k = w; k < w + win; ++k)
                we += 0.5 * (double (L[k]) * L[k] + double (R[k]) * R[k]);
            loud = std::max (loud, we / win);
        }
        int limiting = 0;
        for (float g : gains)
            if (g < 0.9886f) ++limiting; // more than 0.1 dB of gain reduction in that block

        stats.push_back ({ presets[static_cast<size_t> (i)].name, db (std::sqrt (loud)), db (std::sqrt (e / n)), db (peak), sum / n,
                           100.0 * limiting / gains.size(), maxStep (L, heldFrom, heldTo),
                           maxStep (L, 0, static_cast<size_t> (0.3 * kRate)) });
    }

    std::vector<double> levels;
    for (const auto& s : stats) levels.push_back (s.loudDb);
    std::sort (levels.begin(), levels.end());
    const double median = 0.5 * (levels[levels.size() / 2 - 1] + levels[levels.size() / 2]);

    std::printf ("    %-22s %9s %9s %7s %9s %10s %8s\n", "preset", "loud dBFS", "held RMS", "peak", "DC", "limiter %", "vs med.");
    for (const auto& s : stats)
        std::printf ("    %-22s %9.1f %9.1f %7.1f %9.5f %9.1f%% %+7.1f\n", s.name.c_str(), s.loudDb, s.heldRmsDb, s.peakDb, s.dc,
                     s.limiterPct, s.loudDb - median);
    std::printf ("    median %.1f dBFS. loud = loudest 400 ms RMS window; held RMS / DC = 0.25 - 2.0 s; L/R power average;\n"
                 "    limiter %% = blocks with > 0.1 dB gain reduction\n", median);

    for (const auto& s : stats)
    {
        CHECK (std::abs (s.loudDb - median) <= 6.0, "%s is %.1f dB from the median level", s.name.c_str(), s.loudDb - median);
        CHECK (std::abs (s.dc) < 1.0e-3, "%s has a DC offset of %.5f", s.name.c_str(), s.dc);
        CHECK (s.peakDb <= -0.29, "%s peaks at %.2f dBFS", s.name.c_str(), s.peakDb);
    }

    std::ofstream json (resultsDir.getChildFile ("presets_audit.json").getFullPathName().toStdString());
    json << "{\n  \"sample_rate\": " << kRate << ", \"block\": " << kBlock
         << ",\n  \"input\": \"C3 E3 G3 C4 (mono presets: C4), velocity 0.8, held 2 s, released 1 s\""
         << ",\n  \"level\": \"loudest 400 ms RMS window (100 ms hop) over 3 s, L/R power average; held RMS / DC over 0.25 - 2.0 s; peak over 3 s\""
         << ",\n  \"median_loud_dbfs\": " << median << ",\n  \"presets\": [\n";
    for (size_t i = 0; i < stats.size(); ++i)
    {
        const auto& s = stats[i];
        json << (i ? ",\n" : "") << "    {\"name\": \"" << s.name << "\", \"loud_dbfs\": " << s.loudDb << ", \"held_rms_dbfs\": " << s.heldRmsDb
             << ", \"peak_dbfs\": " << s.peakDb << ", \"dc\": " << s.dc << ", \"limiter_blocks_pct\": " << s.limiterPct
             << ", \"loud_vs_median_db\": " << s.loudDb - median << "}";
    }
    json << "\n  ]\n}\n";
    return stats;
}

//==================================================================================================
static double testFastPresetSwitching (const std::vector<PresetStats>& stats)
{
    section ("Fast preset switching while the chord is held (every 5 blocks = 53 ms)");
    const int count = static_cast<int> (anode::factoryPresets().size());
    const int every = 5, blocks = every * (count * 2 + 2);

    // Renders the whole switching sequence; `skipBlock` (if > 0) leaves out that one program
    // change, so the same signal can be compared with and without it.
    auto run = [&] (int skipBlock, std::vector<int>& programAt, int endBlock)
    {
        anode::AnodeAudioProcessor p;
        p.setCurrentProgram (0);
        p.prepareToPlay (kRate, kBlock);
        juce::AudioBuffer<float> buffer (2, kBlock);
        juce::MidiBuffer midi;
        std::vector<float> out;
        programAt.clear();
        for (int b = 0; b < endBlock; ++b)
        {
            midi.clear();
            if (b == 0)
                for (int n : kChord) midi.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
            if (b > 0 && b % every == 0)
            {
                if (b != skipBlock)
                    p.setCurrentProgram ((b / every) % count); // as a host would, between two blocks
                for (int n : kChord) midi.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0); // mono presets released their key stack
            }
            programAt.push_back (p.getCurrentProgram());
            buffer.clear();
            p.processBlock (buffer, midi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + kBlock);
        }
        return out;
    };

    // The switch mechanism acts in [switch, switch + 10 ms] (5 ms fade-out with the old preset,
    // 5 ms fade-in with the new one). Its largest step is compared with the same signal's largest
    // step in the 1500 samples before the switch and after the fade-in: a discontinuity caused by
    // the switch stands out against both, while the signal's own content (attacks, the release
    // tails of the previous preset's voices) is in the reference too.
    const int fade = static_cast<int> (0.005 * kRate);
    auto window = [&] (const std::vector<float>& out, int b, double& step, double& reference)
    {
        const auto sw = static_cast<size_t> (b * kBlock);
        const auto mechEnd = sw + static_cast<size_t> (2 * fade + 16);
        step = maxStep (out, sw, mechEnd);
        reference = std::max (maxStep (out, sw - 1500, sw), maxStep (out, mechEnd, mechEnd + 1500));
    };

    std::vector<int> programAt;
    const auto out = run (0, programAt, blocks);
    double worst = 0.0, rawMax = 0.0;
    int worstAt = every;
    std::vector<int> flagged;
    for (int b = every; b < blocks; b += every)
    {
        double step, reference;
        window (out, b, step, reference);
        rawMax = std::max (rawMax, step);
        const double ratio = step / reference;
        if (ratio > worst) { worst = ratio; worstAt = b; }
        if (ratio >= 1.25) flagged.push_back (b);
    }
    auto name = [&] (const std::vector<int>& at, int b) { return stats[static_cast<size_t> (at[static_cast<size_t> (b)])].name; };
    std::printf ("    %d switches; largest step in a switch window %.4f; worst ratio to the surrounding signal %.3f (%s -> %s)\n",
                 (blocks - 1) / every, rawMax, worst, name (programAt, worstAt - 1).c_str(), name (programAt, worstAt).c_str());

    // Over the limit means "look closer": notes that are held through the switch go on with the new
    // preset, and a bright one is steeper than its surroundings without any discontinuity. The
    // switch itself can only break the signal at its three seams (start of the fade-out, change of
    // preset, end of the fade-in), so a click is a step there that stands out against the 5 ms on
    // either side of the seam, and against the same 10 ms without that program change.
    for (int b : flagged)
    {
        std::vector<int> unusedProgramAt;
        const auto without = run (b, unusedProgramAt, b + 2);
        const auto sw = static_cast<size_t> (b * kBlock);
        constexpr size_t near = 12;
        double worstSeam = 0.0;
        for (size_t seam : { sw, sw + static_cast<size_t> (fade), sw + static_cast<size_t> (2 * fade) })
        {
            const double step = maxStep (out, seam - near, seam + near);
            const double around = std::max ({ maxStep (out, seam - static_cast<size_t> (fade), seam - near), maxStep (out, seam + near, seam + static_cast<size_t> (fade)),
                                              maxStep (without, sw, sw + static_cast<size_t> (2 * fade + 16)) });
            worstSeam = std::max (worstSeam, step / around);
        }
        double step, reference;
        window (out, b, step, reference);
        std::printf ("    %s -> %s: ratio %.3f; at the seams of the switch %.3f\n",
                     name (programAt, b - 1).c_str(), name (programAt, b).c_str(), step / reference, worstSeam);
        CHECK (worstSeam <= 1.05, "preset switch click: the step at a seam is %.2fx its surroundings (%s -> %s)",
               worstSeam, name (programAt, b - 1).c_str(), name (programAt, b).c_str());
    }
    return worst;
}

//==================================================================================================
static bool writeTestWav (const juce::File& file, int frames)
{
    // `frames` single cycles of 2048 samples: a sine that gains odd harmonics frame by frame
    juce::AudioBuffer<float> data (1, frames * 2048);
    for (int f = 0; f < frames; ++f)
        for (int i = 0; i < 2048; ++i)
        {
            double v = 0.0;
            for (int h = 1; h <= 1 + 2 * f; h += 2)
                v += std::sin (juce::MathConstants<double>::twoPi * h * i / 2048.0) / h;
            data.setSample (0, f * 2048 + i, static_cast<float> (0.6 * v));
        }
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24);
    auto writer = wav.createWriterFor (stream, options);
    return writer != nullptr && writer->writeFromAudioSampleBuffer (data, 0, data.getNumSamples());
}

struct ImportTiming { double requestMs, readyMs, messageLoopMaxGapMs; int messageCallbacks; };

static ImportTiming testAsyncImport (anode::AnodeAudioProcessor& p, const juce::File& wav)
{
    section ("Async .wav import: the request returns at once, the message thread keeps running");
    ImportTiming t {};

    // a "UI" tick every 2 ms on the message thread, to see whether it ever stalls
    std::vector<double> ticks;
    const auto start = Clock::now();
    std::function<void()> tick;
    std::atomic<bool> stop { false };
    tick = [&]
    {
        ticks.push_back (msSince (start));
        if (! stop.load())
            juce::Timer::callAfterDelay (2, tick);
    };
    tick();

    const auto r0 = Clock::now();
    p.requestWavetableFile (1, wav);
    t.requestMs = msSince (r0);

    const auto w0 = Clock::now();
    while (p.isImportRunning() && msSince (w0) < 10000.0)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1); // the editor's timer would apply it
    t.readyMs = msSince (w0);
    stop = true;
    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

    double gap = 0.0;
    for (size_t i = 1; i < ticks.size(); ++i)
        gap = std::max (gap, ticks[i] - ticks[i - 1]);
    t.messageLoopMaxGapMs = gap;
    t.messageCallbacks = static_cast<int> (ticks.size());

    std::printf ("    requestWavetableFile() returned after %.3f ms; table applied after %.1f ms\n", t.requestMs, t.readyMs);
    std::printf ("    message thread meanwhile: %d timer callbacks, largest gap %.1f ms (2 ms timer)\n", t.messageCallbacks, gap);
    std::printf ("    status: \"%s\", OSC B table: \"%s\"\n", p.getImportStatus().toRawUTF8(), p.getTableName (1).toRawUTF8());
    CHECK (t.requestMs < 5.0, "the request blocked the caller for %.1f ms", t.requestMs);
    CHECK (! p.isImportRunning(), "import did not finish");
    CHECK (p.getTableName (1) == wav.getFileNameWithoutExtension(), "user table not installed");
    CHECK (juce::roundToInt (p.plain (anode::Pid::bTable)) == anode::kUserTableIndex, "table parameter not switched to User WAV");
    return t;
}

//==================================================================================================
struct RoundTrip { double maxDiff; bool tableRestored; size_t stateBytes; };

static RoundTrip testStateRoundTrip (anode::AnodeAudioProcessor& a)
{
    section ("Project state round trip: parameters + embedded user .wav -> fresh processor -> identical audio");
    // a few non-default parameters on top of the preset
    auto set = [&] (anode::Pid id, float v) { auto* q = a.param (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    set (anode::Pid::bPos, 0.4f);
    set (anode::Pid::bLevel, 0.8f);
    set (anode::Pid::fltCutoff, 3500.0f);
    set (anode::Pid::voiceMode, 2.0f);
    set (anode::Pid::glide, 0.08f);
    set (anode::Pid::bend, 12.0f);
    set (anode::Pid::thOs, 2.0f);

    juce::MemoryBlock state;
    a.getStateInformation (state);

    anode::AnodeAudioProcessor b;
    b.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    RoundTrip r {};
    r.stateBytes = state.getSize();
    r.tableRestored = b.getTableName (1) == a.getTableName (1) && b.getDisplayFrames (1) == a.getDisplayFrames (1);

    // Normalised values are compared with a 1e-6 tolerance: APVTS stores plain values, and the
    // float log mappings do not round-trip bit-exactly (measured: up to ~1.2e-7, e.g. amp_d).
    int mismatched = 0;
    double worstParam = 0.0;
    for (int i = 0; i < anode::kNumParams; ++i)
    {
        auto* pa = a.param (static_cast<anode::Pid> (i));
        auto* pb = b.param (static_cast<anode::Pid> (i));
        const double d = std::abs (static_cast<double> (pa->getValue()) - pb->getValue());
        worstParam = std::max (worstParam, d);
        if (d > 1.0e-6)
        {
            ++mismatched;
            std::printf ("    differs: %s  a = %.9g (%s), b = %.9g (%s)\n", anode::kParamIds[i], pa->getValue(),
                         pa->getCurrentValueAsText().toRawUTF8(), pb->getValue(), pb->getCurrentValueAsText().toRawUTF8());
        }
    }

    // same MIDI phrase through both, each from a freshly prepared engine
    auto phrase = [] (int block, juce::MidiBuffer& m)
    {
        if (block == 0)  m.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 17);
        if (block == 20) m.addEvent (juce::MidiMessage::noteOn (1, 55, 0.7f), 300);  // legato glide
        if (block == 40) m.addEvent (juce::MidiMessage::pitchWheel (1, 12000), 0);
        if (block == 60) m.addEvent (juce::MidiMessage::noteOff (1, 55), 0);
        if (block == 80) m.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
    };
    a.prepareToPlay (kRate, kBlock);
    b.prepareToPlay (kRate, kBlock);
    std::vector<float> ra, rb;
    const auto la = render (a, 140, phrase, &ra);
    const auto lb = render (b, 140, phrase, &rb);

    double diff = 0.0, peak = 0.0;
    for (size_t i = 0; i < la.size(); ++i)
    {
        diff = std::max ({ diff, static_cast<double> (std::abs (la[i] - lb[i])), static_cast<double> (std::abs (ra[i] - rb[i])) });
        peak = std::max (peak, static_cast<double> (std::abs (la[i])));
    }
    r.maxDiff = diff;

    std::printf ("    state: %zu bytes (XML, user table base64-embedded); parameters differing by > 1e-6 after load: %d of %d"
                 " (largest normalised difference %.3g)\n", r.stateBytes, mismatched, anode::kNumParams, worstParam);
    std::printf ("    user table restored (name + all display frames equal): %s (\"%s\")\n", r.tableRestored ? "yes" : "NO", b.getTableName (1).toRawUTF8());
    std::printf ("    3 s phrase (legato, glide, pitch bend +-12): largest |a - b| = %.3g (output peak %.3f)\n", diff, peak);
    CHECK (mismatched == 0, "%d parameters differ after the round trip", mismatched);
    CHECK (r.tableRestored, "embedded user wavetable not restored");
    CHECK (peak > 0.01, "the phrase rendered silence (peak %.4f)", peak);
    CHECK (diff <= 1.0e-6, "restored processor renders differently (max diff %.3g)", diff);
    return r;
}

//==================================================================================================
// Every preset value must name a real parameter and lie inside its range: setCurrentProgram()
// skips unknown ids silently, so a typo would otherwise go unnoticed.
static void testPresetDefinitions()
{
    section ("Factory preset definitions: parameter ids, ranges, categories, program numbers");
    anode::AnodeAudioProcessor p;
    const auto& presets = anode::factoryPresets();
    int badIds = 0, outOfRange = 0, duplicates = 0, badCategories = 0;
    std::set<std::string> names;
    for (const auto& preset : presets)
    {
        CHECK (names.insert (preset.name).second, "duplicate preset name %s", preset.name);
        if (anode::presetCategoryIndex (preset) >= anode::kNumPresetCategories)
        {
            ++badCategories;
            std::printf ("    %s: unknown category '%s'\n", preset.name, preset.category);
        }
        std::set<std::string> ids;
        for (const auto& [id, value] : preset.values)
        {
            if (! ids.insert (id).second) { ++duplicates; std::printf ("    %s: %s set twice\n", preset.name, id); }
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id));
            if (ranged == nullptr) { ++badIds; std::printf ("    %s: unknown parameter '%s'\n", preset.name, id); continue; }
            const auto& range = ranged->getNormalisableRange();
            if (value < range.start - 1.0e-6f || value > range.end + 1.0e-6f)
            {
                ++outOfRange;
                std::printf ("    %s: %s = %g outside [%g, %g]\n", preset.name, id, value, range.start, range.end);
            }
        }
    }
    std::printf ("    %d presets in %d categories\n", static_cast<int> (presets.size()), anode::kNumPresetCategories);
    for (int c = 0; c < anode::kNumPresetCategories; ++c)
    {
        int n = 0;
        for (const auto& preset : presets) n += anode::presetCategoryIndex (preset) == c ? 1 : 0;
        std::printf ("      %-16s %d\n", anode::kPresetCategories[c], n);
    }
    CHECK (badIds == 0, "%d unknown parameter ids", badIds);
    CHECK (outOfRange == 0, "%d values outside their parameter's range", outOfRange);
    CHECK (duplicates == 0, "%d parameters set twice within one preset", duplicates);
    CHECK (badCategories == 0, "%d presets with an unknown category", badCategories);

    auto order = anode::presetBrowseOrder();
    std::sort (order.begin(), order.end());
    bool permutation = order.size() == presets.size();
    for (size_t i = 0; permutation && i < order.size(); ++i) permutation = order[i] == static_cast<int> (i);
    CHECK (permutation, "the browse order is not a permutation of the program numbers");

    // Program numbers of v1.1 must not move: hosts and projects may refer to them.
    static const char* const v11[] = { "Init", "Anode Supersaw", "Tube Reese Bass", "Glass Keys", "Vowel Pad", "Sync Lead",
                                       "PWM Strings", "Fold Pluck", "Harmonic Organ", "Wobble Bass 1/8", "Tape Choir",
                                       "Mirror Bell", "Acid Squelch", "Dust Noise Sweep", "Analog Brass", "Thermion Drive Demo", "Sub 808" };
    bool stable = presets.size() >= 17;
    for (int i = 0; stable && i < 17; ++i) stable = std::string (presets[static_cast<size_t> (i)].name) == v11[i];
    CHECK (stable, "the first 17 program numbers no longer match v1.1");
    CHECK (presets.size() > 57 && std::string (presets[56].name) == "Glitch Gate" && std::string (presets[57].name) == "Grand Piano",
           "the program numbers of the 57 presets of v1.2 moved");
}

//--------------------------------------------------------------------------------------------------
// Live instruments: the preset brings its own wavetable in the "User WAV" slot, the project state
// carries it, and a preset without one leaves the slot alone.
static void testInstrumentPresets()
{
    section ("Live instruments: wavetable of the preset, state round trip");
    const auto& presets = anode::factoryPresets();
    int withTable = 0, badNames = 0, badValues = 0, wrongTable = 0, different = 0;
    std::set<int> used;
    for (int i = 0; i < static_cast<int> (presets.size()); ++i)
    {
        const auto& preset = presets[static_cast<size_t> (i)];
        for (int o = 0; o < 2; ++o)
        {
            const char* id = o == 0 ? "a_table" : "b_table";
            float choice = -1.0f;
            for (const auto& [key, value] : preset.values)
                if (std::string (key) == id) choice = value;
            if ((preset.table (o) != nullptr) != (choice == static_cast<float> (anode::kUserTableIndex))) ++badValues;
            const int t = anode::dsp::InstrumentTables::indexOf (preset.table (o));
            if (preset.table (o) != nullptr && t < 0) { ++badNames; std::printf ("    %s: no table '%s'\n", preset.name, preset.table (o)); }
            if (t >= 0) used.insert (t);
        }
        if (preset.tableA == nullptr && preset.tableB == nullptr)
            continue;

        ++withTable;
        anode::AnodeAudioProcessor a, b;
        a.setCurrentProgram (i);
        const int osc = preset.tableA != nullptr ? 0 : 1;
        if (a.getTableName (osc) != juce::String (preset.table (osc))) ++wrongTable;
        juce::MemoryBlock state;
        a.getStateInformation (state);
        b.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        a.prepareToPlay (kRate, kBlock);
        b.prepareToPlay (kRate, kBlock);
        const auto x = render (a, 40, chordAt), y = render (b, 40, chordAt);
        float worst = 0.0f;
        for (size_t k = 0; k < x.size(); ++k) worst = std::max (worst, std::abs (x[k] - y[k]));
        if (worst > 1.0e-4f) { // -80 dB: parameters are stored normalised (rounding ~1e-7), detuned voices drift by that
            ++different; std::printf ("    %s: %.2g after restoring its state\n", preset.name, worst); }
    }
    std::printf ("    %d presets with an instrument table, %d of %d tables used\n", withTable, static_cast<int> (used.size()), anode::dsp::InstrumentTables::kCount);
    CHECK (badNames == 0, "%d unknown instrument tables", badNames);
    CHECK (badValues == 0, "%d oscillators where the table name and a_table / b_table disagree", badValues);
    CHECK (wrongTable == 0, "%d presets did not install their table", wrongTable);
    CHECK (different == 0, "%d presets sound different after a state round trip", different);
    CHECK (static_cast<int> (used.size()) == anode::dsp::InstrumentTables::kCount, "an instrument table is not used by any preset");

    // back to a preset with built-in tables: identical to a fresh instance
    anode::AnodeAudioProcessor a, b;
    a.setCurrentProgram (57);
    a.setCurrentProgram (5);
    b.setCurrentProgram (5);
    a.prepareToPlay (kRate, kBlock);
    b.prepareToPlay (kRate, kBlock);
    CHECK (render (a, 40, chordAt) == render (b, 40, chordAt), "Sync Lead differs after an instrument preset");
}

//==================================================================================================
// The sequence of pluginval's "Plugin state restoration" test: read the state, set one parameter
// to a random normalised value, restore the state, expect the parameter's value back. Host edits
// reach the processor as setValueNotifyingHost (that is what the JUCE VST3 wrapper calls), so the
// test uses it too. A discrete parameter must also report a quantised value after any edit.

//--------------------------------------------------------------------------------------------------
// ParamSpec.h (no JUCE, used by the web build) must describe exactly the plug-in's parameters.
static void testParamSpecMatchesPlugin()
{
    section ("ParamSpec.h vs the plug-in's APVTS: ids, names, ranges, defaults, choices, preset EngineParams");
    namespace spec = anode::spec;

    anode::AnodeAudioProcessor p;
    p.prepareToPlay (kRate, kBlock);

    CHECK (spec::kNumParams == anode::kNumParams, "ParamSpec has %d parameters, the plug-in %d", spec::kNumParams, anode::kNumParams);

    auto close = [] (double a, double b) { return std::abs (a - b) <= 1.0e-5 * std::max (1.0, std::abs (a)); };
    int badId = 0, badName = 0, badRange = 0, badDefault = 0, badKind = 0, badChoices = 0;

    for (int i = 0; i < std::min (spec::kNumParams, anode::kNumParams); ++i)
    {
        const auto& s = spec::kParams[i];
        if (std::strcmp (s.id, anode::kParamIds[i]) != 0) { ++badId; std::printf ("  id %d: %s vs %s\n", i, s.id, anode::kParamIds[i]); continue; }

        auto* param = p.apvts.getParameter (s.id);
        if (param == nullptr) { ++badId; continue; }

        if (param->getName (100) != juce::String (s.name)) { ++badName; std::printf ("  name %s: %s vs %s\n", s.id, s.name, param->getName (100).toRawUTF8()); }

        const auto& range = param->getNormalisableRange();
        if (! close (range.start, s.lo) || ! close (range.end, s.hi)) { ++badRange; std::printf ("  range %s\n", s.id); }

        if (! close (param->convertFrom0to1 (param->getDefaultValue()), s.def)) { ++badDefault; std::printf ("  default %s\n", s.id); }

        const bool isChoice = dynamic_cast<juce::AudioParameterChoice*> (param) != nullptr;
        const bool isInt    = dynamic_cast<juce::AudioParameterInt*> (param) != nullptr;
        const bool isFloat  = dynamic_cast<juce::AudioParameterFloat*> (param) != nullptr;
        bool kindOk = false;
        switch (s.kind)
        {
            case spec::Kind::choice:      kindOk = isChoice && ! param->isBoolean(); break;
            case spec::Kind::onOff:       kindOk = isChoice && param->isBoolean(); break;
            case spec::Kind::integer:     kindOk = isInt; break;
            case spec::Kind::linear:      kindOk = isFloat && close (param->convertFrom0to1 (0.5f), s.lo + 0.5 * (s.hi - s.lo)); break;
            case spec::Kind::logarithmic: kindOk = isFloat && close (param->convertFrom0to1 (0.5f), s.lo * std::sqrt (double (s.hi) / s.lo)); break;
        }
        if (! kindOk) { ++badKind; std::printf ("  kind %s\n", s.id); }

        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (param))
        {
            bool same = c->choices.size() == static_cast<int> (s.hi) + 1 && s.choices != nullptr;
            for (int k = 0; same && k < c->choices.size(); ++k)
                same = c->choices[k] == juce::String (s.choices[k]);
            if (! same) { ++badChoices; std::printf ("  choices %s\n", s.id); }
        }
    }
    CHECK (badId == 0, "%d parameter ids differ (order or spelling)", badId);
    CHECK (badName == 0, "%d parameter names differ", badName);
    CHECK (badRange == 0, "%d ranges differ", badRange);
    CHECK (badDefault == 0, "%d defaults differ", badDefault);
    CHECK (badKind == 0, "%d parameter kinds / range shapes differ", badKind);
    CHECK (badChoices == 0, "%d choice lists differ", badChoices);

    // Every factory preset: plug-in path (setCurrentProgram -> APVTS -> readParameters) versus
    // the web path (defaults + preset values -> legalise -> toEngineParams).
    const auto& presets = anode::factoryPresets();
    int presetMismatches = 0, tableMismatches = 0;
    for (int k = 0; k < static_cast<int> (presets.size()); ++k)
    {
        p.setCurrentProgram (k);
        anode::dsp::EngineParams a, b;
        p.readParameters (a);

        std::vector<float> values (static_cast<size_t> (spec::kNumParams));
        spec::setDefaults (values.data());
        for (const auto& [id, value] : presets[static_cast<size_t> (k)].values)
        {
            const int idx = spec::indexOf (id);
            if (idx >= 0)
                values[static_cast<size_t> (idx)] = spec::legalise (idx, value);
        }
        spec::toEngineParams (values.data(), b);

        int diffs = 0;
        auto cmp = [&] (const char* field, double x, double y)
        {
            if (! close (x, y)) { ++diffs; std::printf ("  %s: %s plug-in %.7g, ParamSpec %.7g\n", presets[static_cast<size_t> (k)].name, field, x, y); }
        };
        for (size_t o = 0; o < 2; ++o)
        {
            const auto &x = a.osc[o], &y = b.osc[o];
            cmp ("osc.on", x.on, y.on); cmp ("osc.position", x.position, y.position); cmp ("osc.octave", x.octave, y.octave);
            cmp ("osc.semitone", x.semitone, y.semitone); cmp ("osc.fine", x.fine, y.fine); cmp ("osc.warpMode", x.warpMode, y.warpMode);
            cmp ("osc.warpAmount", x.warpAmount, y.warpAmount); cmp ("osc.unison", x.unison, y.unison); cmp ("osc.detune", x.detune, y.detune);
            cmp ("osc.width", x.width, y.width); cmp ("osc.level", x.level, y.level); cmp ("osc.pan", x.pan, y.pan);
            if (juce::roundToInt (p.plain (o == 0 ? anode::Pid::aTable : anode::Pid::bTable)) != spec::tableChoice (values.data(), static_cast<int> (o)))
                ++tableMismatches;
        }
        cmp ("subOn", a.subOn, b.subOn); cmp ("subOctave", a.subOctave, b.subOctave); cmp ("subShape", a.subShape, b.subShape); cmp ("subLevel", a.subLevel, b.subLevel);
        cmp ("noiseOn", a.noiseOn, b.noiseOn); cmp ("noiseType", a.noiseType, b.noiseType); cmp ("noiseToneHz", a.noiseToneHz, b.noiseToneHz); cmp ("noiseLevel", a.noiseLevel, b.noiseLevel);
        cmp ("filterOn", a.filterOn, b.filterOn); cmp ("filterType", a.filterType, b.filterType); cmp ("cutoffHz", a.cutoffHz, b.cutoffHz);
        cmp ("resonance", a.resonance, b.resonance); cmp ("filterDrive", a.filterDrive, b.filterDrive); cmp ("keytrack", a.keytrack, b.keytrack); cmp ("filterEnv", a.filterEnv, b.filterEnv);
        cmp ("ampA", a.ampA, b.ampA); cmp ("ampD", a.ampD, b.ampD); cmp ("ampS", a.ampS, b.ampS); cmp ("ampR", a.ampR, b.ampR); cmp ("velocity", a.velocity, b.velocity);
        cmp ("modA", a.modA, b.modA); cmp ("modD", a.modD, b.modD); cmp ("modS", a.modS, b.modS); cmp ("modR", a.modR, b.modR);
        for (size_t l = 0; l < 2; ++l)
        {
            cmp ("lfo.shape", a.lfo[l].shape, b.lfo[l].shape); cmp ("lfo.sync", a.lfo[l].sync, b.lfo[l].sync); cmp ("lfo.rateHz", a.lfo[l].rateHz, b.lfo[l].rateHz);
            cmp ("lfo.division", a.lfo[l].division, b.lfo[l].division); cmp ("lfo.retrigger", a.lfo[l].retrigger, b.lfo[l].retrigger);
        }
        for (size_t m = 0; m < a.slots.size(); ++m)
        {
            cmp ("slot.source", a.slots[m].source, b.slots[m].source); cmp ("slot.dest", a.slots[m].dest, b.slots[m].dest); cmp ("slot.amount", a.slots[m].amount, b.slots[m].amount);
        }
        cmp ("thermionOn", a.thermionOn, b.thermionOn); cmp ("thDriveDb", a.thDriveDb, b.thDriveDb); cmp ("thTape", a.thTape, b.thTape); cmp ("thBias", a.thBias, b.thBias);
        cmp ("thMix", a.thMix, b.thMix); cmp ("thOversampling", a.thOversampling, b.thOversampling); cmp ("thFilter", a.thFilter, b.thFilter);
        cmp ("chorusMix", a.chorusMix, b.chorusMix); cmp ("chorusRate", a.chorusRate, b.chorusRate); cmp ("chorusDepth", a.chorusDepth, b.chorusDepth); cmp ("width", a.width, b.width);
        cmp ("glide", a.glide, b.glide); cmp ("bendRange", a.bendRange, b.bendRange); cmp ("voices", a.voices, b.voices);
        cmp ("masterDb", a.masterDb, b.masterDb); cmp ("voiceMode", a.voiceMode, b.voiceMode);
        if (diffs > 0)
            ++presetMismatches;
    }
    CHECK (presetMismatches == 0, "%d of %d presets give different EngineParams through ParamSpec.h", presetMismatches, static_cast<int> (presets.size()));
    CHECK (tableMismatches == 0, "%d oscillator table choices differ", tableMismatches);
}

static void testHostParameterRestore()
{
    section ("Host parameter restore: random host edit, then setStateInformation (pluginval sequence)");

    anode::AnodeAudioProcessor p;
    p.prepareToPlay (kRate, kBlock);
    p.setCurrentProgram (1);

    juce::MemoryBlock state;
    p.getStateInformation (state);

    juce::Random rng (20261219);
    int notRestored = 0, unquantised = 0;
    for (auto* param : p.getParameters())
    {
        const float original = param->getValue();
        for (int trial = 0; trial < 8; ++trial)
        {
            const float v = rng.nextFloat();
            param->setValueNotifyingHost (v);

            if (param->isDiscrete())
            {
                const float got = param->getValue();
                const int steps = param->getNumSteps();
                const float snapped = std::round (got * (float) (steps - 1)) / (float) (steps - 1);
                if (std::abs (got - snapped) > 1.0e-6f)
                {
                    ++unquantised;
                    CHECK (false, "%s: an edit to %.3f left the unquantised value %.3f",
                           param->getName (64).toRawUTF8(), v, got);
                    break;
                }
            }

            p.setStateInformation (state.getData(), (int) state.getSize());
            if (std::abs (param->getValue() - original) > 1.0e-6f)
            {
                ++notRestored;
                CHECK (false, "%s not restored: %.3f instead of %.3f",
                       param->getName (64).toRawUTF8(), param->getValue(), original);
                break;
            }
        }
    }
    CHECK (unquantised == 0, "%d discrete parameters keep unquantised values", unquantised);
    CHECK (notRestored == 0, "%d parameters not restored by setStateInformation", notRestored);
}

/** Projects saved by released versions (tests/fixtures, written by the builds of those tags with
    every parameter set to a random value and a 3-frame user wavetable on oscillator B). */
static void testOldProjects()
{
    section ("Projects saved by v1.1.0, v1.2.0 and v1.2.1 load with the same values");
    const juce::File folder (ANODE_FIXTURES);
    for (const char* version : { "v1.1.0", "v1.2.0", "v1.2.1" })
    {
        juce::MemoryBlock state;
        const bool found = folder.getChildFile (juce::String ("state-") + version + ".state").loadFileAsData (state);
        CHECK (found, "no fixture for %s", version);
        if (! found)
            continue;

        anode::AnodeAudioProcessor p;
        p.setCurrentProgram (3);
        p.prepareToPlay (kRate, kBlock);
        p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

        juce::StringArray lines;
        lines.addLines (folder.getChildFile (juce::String ("state-") + version + ".txt").loadFileAsString());
        int compared = 0, different = 0;
        for (const auto& line : lines)
        {
            if (line.trim().isEmpty())
                continue;
            const auto id = line.upToFirstOccurrenceOf (" ", false, false);
            const float expected = line.fromFirstOccurrenceOf (" ", false, false).getFloatValue();
            auto* param = p.apvts.getParameter (id);
            CHECK (param != nullptr, "%s: parameter %s no longer exists", version, id.toRawUTF8());
            if (param == nullptr)
                continue;
            ++compared;
            const float got = p.apvts.getRawParameterValue (id)->load();
            const auto range = param->getNormalisableRange();
            const bool onOff = param->isBoolean(); // before v1.3 a switch could hold any value; >= 0.5 is "on"
            const bool same = onOff ? (expected >= 0.5f) == (got >= 0.5f)
                                    : std::abs (got - expected) <= 1.0e-4f * std::max (1.0f, range.end - range.start);
            if (! same)
            {
                ++different;
                std::printf ("    %s: %s is %.6f, was saved as %.6f\n", version, id.toRawUTF8(), got, expected);
            }
        }
        CHECK (compared == anode::kNumParams, "%s: %d of %d parameters in the fixture", version, compared, anode::kNumParams);
        CHECK (different == 0, "%s: %d parameters differ", version, different);
        CHECK (p.getCurrentProgram() == 7, "%s: program %d instead of 7", version, p.getCurrentProgram());
        CHECK (p.getTableName (1) == "fixture_table", "%s: user table is \"%s\"", version, p.getTableName (1).toRawUTF8());

        const auto out = render (p, 60, chordAt);
        float peak = 0.0f;
        bool finite = true;
        for (float x : out) { peak = std::max (peak, std::abs (x)); finite = finite && std::isfinite (x); }
        CHECK (finite && peak <= 1.0f, "%s: bad output, peak %.3f", version, peak);
        std::printf ("  %s: %d parameters, user wavetable and program restored\n", version, compared);
    }
}

static void testPresetFiles()
{
    section ("Preset files (.anodepreset): save, load, reject other files");
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("anode_test.anodepreset");
    file.deleteFile();

    anode::AnodeAudioProcessor a, b;
    a.setCurrentProgram (5);
    juce::Random rng (99);
    for (auto* q : a.getParameters())
        q->setValueNotifyingHost (rng.nextFloat());
    a.setEditorWidth (1500);
    CHECK (a.savePresetFile (file).wasOk(), "save failed");

    b.setCurrentProgram (1);
    b.setEditorWidth (900);
    b.prepareToPlay (kRate, kBlock);
    render (b, 20, chordAt);
    CHECK (b.loadPresetFile (file).wasOk(), "load failed");
    int different = 0;
    for (int i = 0; i < anode::kNumParams; ++i)
        if (std::abs (a.param (static_cast<anode::Pid> (i))->getValue() - b.param (static_cast<anode::Pid> (i))->getValue()) > 1.0e-5f)
            ++different;
    CHECK (different == 0, "%d parameters differ after loading", different);
    CHECK (b.getCurrentProgram() == 5, "program %d", b.getCurrentProgram());
    CHECK (b.getEditorWidth() == 900, "loading a sound changed the window size to %d", b.getEditorWidth());

    juce::MemoryBlock before, after;
    b.getStateInformation (before);
    file.replaceWithText ("<OTHER/>");
    CHECK (b.loadPresetFile (file).failed(), "a foreign XML file was accepted");
    file.replaceWithText ("not xml at all");
    CHECK (b.loadPresetFile (file).failed(), "a text file was accepted");
    CHECK (b.loadPresetFile (file.getSiblingFile ("does_not_exist.anodepreset")).failed(), "a missing file was accepted");
    b.getStateInformation (after);
    CHECK (before == after, "a rejected file changed the state");
    file.deleteFile();
}

static void testEditorSize()
{
    section ("Editor: resizable with fixed proportions, size saved with the project");
    anode::AnodeAudioProcessor a, b;
    juce::MemoryBlock state;
    {
        std::unique_ptr<juce::AudioProcessorEditor> e (a.createEditor());
        CHECK (e->getWidth() == 1060 && e->getHeight() == 660, "default size %d x %d", e->getWidth(), e->getHeight());
        CHECK (e->isResizable(), "not resizable");
        e->setSize (1590, 990);

        // every part must stay inside the window and keep its place in the layout
        int outside = 0;
        for (auto* c : e->getChildren())
            if (c->isVisible() && ! e->getLocalBounds().expanded (1).contains (e->getLocalArea (c, c->getLocalBounds())))
                ++outside;
        CHECK (outside == 0, "%d components outside the scaled window", outside);
    }
    a.getStateInformation (state);
    b.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    std::unique_ptr<juce::AudioProcessorEditor> e (b.createEditor());
    CHECK (e->getWidth() == 1590 && e->getHeight() == 990, "restored size %d x %d", e->getWidth(), e->getHeight());
}

//==================================================================================================
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    const juce::File resultsDir = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : ".");
    resultsDir.createDirectory();
    std::printf ("Anode plug-in tests (JUCE %s)\n", juce::SystemStats::getJUCEVersion().toRawUTF8());

    testPresetDefinitions();
    testInstrumentPresets();
    testHostParameterRestore();
    testOldProjects();
    testPresetFiles();
    testEditorSize();
    testParamSpecMatchesPlugin();
    const auto stats = testPresetAudit (resultsDir);
    const double switchRatio = testFastPresetSwitching (stats);

    const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("anode_test_table.wav");
    CHECK (writeTestWav (wav, 8), "could not write the test .wav");

    anode::AnodeAudioProcessor a;
    a.setCurrentProgram (4); // Vowel Pad
    a.prepareToPlay (kRate, kBlock);
    const auto timing = testAsyncImport (a, wav);
    const auto trip = testStateRoundTrip (a);
    wav.deleteFile();

    std::ofstream json (resultsDir.getChildFile ("plugin_tests.json").getFullPathName().toStdString());
    json << "{\n  \"fast_preset_switch_worst_ratio\": " << switchRatio
         << ",\n  \"async_import\": {\"request_ms\": " << timing.requestMs << ", \"applied_after_ms\": " << timing.readyMs
         << ", \"message_thread_max_gap_ms\": " << timing.messageLoopMaxGapMs << ", \"message_callbacks\": " << timing.messageCallbacks << "}"
         << ",\n  \"state_round_trip\": {\"state_bytes\": " << trip.stateBytes << ", \"user_table_restored\": " << (trip.tableRestored ? "true" : "false")
         << ", \"max_abs_diff\": " << trip.maxDiff << "}\n}\n";

    std::printf ("\n%d checks, %d failed\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
