#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "Presets.h"
#include "InstrumentTables.h"

namespace anode
{

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        return { lo, hi,
                 [] (float s, float e, float n) { return s * std::pow (e / s, n); },
                 [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); } };
    }

    juce::StringArray names (const char* const* list, int count)
    {
        juce::StringArray a;
        for (int i = 0; i < count; ++i)
            a.add (list[i]);
        return a;
    }

    juce::String secondsText (float v, int)
    {
        return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s";
    }

    juce::String percentText (float v, int)   { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    juce::String bipolarText (float v, int)   { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    juce::String hzText (float v, int)        { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (v, v < 10 ? 2 : 0) + " Hz"; }
    juce::String dbText (float v, int)        { return juce::String (v, 1) + " dB"; }
    juce::String panText (float v, int)
    {
        if (std::abs (v) < 0.005f) return "C";
        return juce::String (juce::roundToInt (std::abs (v) * 100.0f)) + (v < 0 ? " L" : " R");
    }

    void addFloat (Layout& l, Pid id, const char* name, juce::NormalisableRange<float> range, float def,
                   juce::String (*text) (float, int))
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { kParamIds[static_cast<int> (id)], 1 }, name, range, def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (text)));
    }

    void addLinear (Layout& l, Pid id, const char* name, float lo, float hi, float def, juce::String (*text) (float, int))
    {
        addFloat (l, id, name, { lo, hi }, def, text);
    }

    void addInt (Layout& l, Pid id, const char* name, int lo, int hi, int def)
    {
        l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { kParamIds[static_cast<int> (id)], 1 }, name, lo, hi, def));
    }

    // An on/off parameter whose value is always exactly 0 or 1. juce::AudioParameterBool keeps the
    // raw value a host writes (0.85 stays 0.85 although the switch acts as "on"); the saved state
    // holds 1, so after a state restore the host could read 0.85 back (pluginval "Plugin state
    // restoration"). A two-entry choice snaps every edit to 0 or 1. isBoolean() keeps the AU unit
    // kAudioUnitParameterUnit_Boolean, the step count (VST3) and the stored state (0 / 1) are the
    // same as before, so projects and automation from earlier versions load unchanged.
    class OnOffParameter final : public juce::AudioParameterChoice
    {
    public:
        OnOffParameter (const juce::ParameterID& pid, const juce::String& paramName, bool def)
            : juce::AudioParameterChoice (pid, paramName, juce::StringArray { "Off", "On" }, def ? 1 : 0) {}

        bool isBoolean() const override { return true; }

    private:
        float getValueForText (const juce::String& text) const override
        {
            const auto t = text.trim().toLowerCase();
            if (t == "on" || t == "yes" || t == "true")
                return 1.0f;
            if (t == "off" || t == "no" || t == "false")
                return 0.0f;
            return t.getFloatValue() >= 0.5f ? 1.0f : 0.0f;
        }
    };

    void addBool (Layout& l, Pid id, const char* name, bool def)
    {
        l.add (std::make_unique<OnOffParameter> (juce::ParameterID { kParamIds[static_cast<int> (id)], 1 }, name, def));
    }

    void addChoice (Layout& l, Pid id, const char* name, const juce::StringArray& choices, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { kParamIds[static_cast<int> (id)], 1 }, name, choices, def));
    }

    Pid at (Pid base, int offset) { return static_cast<Pid> (static_cast<int> (base) + offset); }
}

//==================================================================================================
juce::AudioProcessorValueTreeState::ParameterLayout AnodeAudioProcessor::createLayout()
{
    using namespace dsp;
    Layout l;

    juce::StringArray tableNames = names (WavetableBuilder::kBuiltinNames, WavetableBuilder::kNumBuiltins);
    tableNames.add ("User WAV");

    for (int o = 0; o < 2; ++o)
    {
        const Pid b = o == 0 ? Pid::aOn : Pid::bOn; // osc params are contiguous: on, table, pos, ...
        const juce::String p = o == 0 ? "Osc A " : "Osc B ";
        addBool   (l, at (b, 0),  (p + "On").toRawUTF8(), o == 0);
        addChoice (l, at (b, 1),  (p + "Table").toRawUTF8(), tableNames, o == 0 ? 0 : 2);
        addLinear (l, at (b, 2),  (p + "WT Pos").toRawUTF8(), 0.0f, 1.0f, 0.0f, percentText);
        addInt    (l, at (b, 3),  (p + "Octave").toRawUTF8(), -3, 3, 0);
        addInt    (l, at (b, 4),  (p + "Semi").toRawUTF8(), -12, 12, 0);
        addLinear (l, at (b, 5),  (p + "Fine").toRawUTF8(), -100.0f, 100.0f, 0.0f,
                   [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ct"; });
        addChoice (l, at (b, 6),  (p + "Warp").toRawUTF8(), names (kWarpNames, 5), 0);
        addLinear (l, at (b, 7),  (p + "Warp Amount").toRawUTF8(), 0.0f, 1.0f, 0.0f, percentText);
        addInt    (l, at (b, 8),  (p + "Unison").toRawUTF8(), 1, 7, 1);
        addLinear (l, at (b, 9),  (p + "Detune").toRawUTF8(), 0.0f, 1.0f, 0.25f, percentText);
        addLinear (l, at (b, 10), (p + "Width").toRawUTF8(), 0.0f, 1.0f, 0.6f, percentText);
        addLinear (l, at (b, 11), (p + "Level").toRawUTF8(), 0.0f, 1.0f, o == 0 ? 0.75f : 0.6f, percentText);
        addLinear (l, at (b, 12), (p + "Pan").toRawUTF8(), -1.0f, 1.0f, 0.0f, panText);
    }

    addBool   (l, Pid::subOn, "Sub On", false);
    addChoice (l, Pid::subOct, "Sub Octave", { "-1 Oct", "-2 Oct" }, 0);
    addChoice (l, Pid::subShape, "Sub Shape", { "Sine", "Square" }, 0);
    addLinear (l, Pid::subLevel, "Sub Level", 0.0f, 1.0f, 0.5f, percentText);

    addBool   (l, Pid::noiseOn, "Noise On", false);
    addChoice (l, Pid::noiseType, "Noise Type", { "White", "Pink" }, 0);
    addFloat  (l, Pid::noiseTone, "Noise Tone", logRange (200.0f, 20000.0f), 9000.0f, hzText);
    addLinear (l, Pid::noiseLevel, "Noise Level", 0.0f, 1.0f, 0.2f, percentText);

    addBool   (l, Pid::fltOn, "Filter On", true);
    addChoice (l, Pid::fltType, "Filter Type", names (kFilterNames, 4), 1);
    addFloat  (l, Pid::fltCutoff, "Cutoff", logRange (20.0f, 20000.0f), 9000.0f, hzText);
    addLinear (l, Pid::fltRes, "Resonance", 0.0f, 1.0f, 0.15f, percentText);
    addLinear (l, Pid::fltDrive, "Filter Drive", 0.0f, 1.0f, 0.0f, percentText);
    addLinear (l, Pid::fltKey, "Keytrack", 0.0f, 1.0f, 0.3f, percentText);
    addLinear (l, Pid::fltEnv, "Filter Env", -1.0f, 1.0f, 0.0f, bipolarText);

    addFloat  (l, Pid::ampA, "Amp Attack", logRange (0.0005f, 10.0f), 0.003f, secondsText);
    addFloat  (l, Pid::ampD, "Amp Decay", logRange (0.005f, 10.0f), 0.4f, secondsText);
    addLinear (l, Pid::ampS, "Amp Sustain", 0.0f, 1.0f, 0.8f, percentText);
    addFloat  (l, Pid::ampR, "Amp Release", logRange (0.005f, 15.0f), 0.35f, secondsText);
    addLinear (l, Pid::ampVel, "Velocity", 0.0f, 1.0f, 0.5f, percentText);

    addFloat  (l, Pid::modA, "Mod Attack", logRange (0.0005f, 10.0f), 0.005f, secondsText);
    addFloat  (l, Pid::modD, "Mod Decay", logRange (0.005f, 10.0f), 0.5f, secondsText);
    addLinear (l, Pid::modS, "Mod Sustain", 0.0f, 1.0f, 0.0f, percentText);
    addFloat  (l, Pid::modR, "Mod Release", logRange (0.005f, 15.0f), 0.4f, secondsText);

    for (int i = 0; i < 2; ++i)
    {
        const Pid b = i == 0 ? Pid::l1Shape : Pid::l2Shape;
        const juce::String p = "LFO " + juce::String (i + 1) + " ";
        addChoice (l, at (b, 0), (p + "Shape").toRawUTF8(), names (kLfoShapeNames, 6), 0);
        addBool   (l, at (b, 1), (p + "Sync").toRawUTF8(), false);
        addFloat  (l, at (b, 2), (p + "Rate").toRawUTF8(), logRange (0.01f, 30.0f), i == 0 ? 2.0f : 0.5f, hzText);
        addChoice (l, at (b, 3), (p + "Division").toRawUTF8(), names (kDivisionNames, kNumDivisions), 7);
        addBool   (l, at (b, 4), (p + "Retrigger").toRawUTF8(), true);
    }

    for (int s = 0; s < kNumModSlots; ++s)
    {
        const Pid b = at (Pid::m1Src, 3 * s);
        const juce::String p = "Mod " + juce::String (s + 1) + " ";
        addChoice (l, at (b, 0), (p + "Source").toRawUTF8(), names (kSourceNames, srcCount), 0);
        addChoice (l, at (b, 1), (p + "Destination").toRawUTF8(), names (kDestNames, dstCount), 0);
        addLinear (l, at (b, 2), (p + "Amount").toRawUTF8(), -1.0f, 1.0f, 0.0f, bipolarText);
    }

    addBool   (l, Pid::thOn, "Thermion On", true);
    addLinear (l, Pid::thDrive, "Thermion Drive", 0.0f, 36.0f, 6.0f, dbText);
    addLinear (l, Pid::thTape, "Thermion Tape", 0.0f, 1.0f, 0.3f, percentText);
    addLinear (l, Pid::thBias, "Thermion Bias", -1.0f, 1.0f, 0.0f, bipolarText);
    addLinear (l, Pid::thMix, "Thermion Mix", 0.0f, 1.0f, 1.0f, percentText);
    addChoice (l, Pid::thOs, "Oversampling", names (kOversamplingNames, 3), 1);
    addChoice (l, Pid::thOsFilter, "OS Filter", names (kOsFilterNames, 2), 0);

    addLinear (l, Pid::chMix, "Chorus Mix", 0.0f, 1.0f, 0.0f, percentText);
    addFloat  (l, Pid::chRate, "Chorus Rate", logRange (0.05f, 5.0f), 0.4f, hzText);
    addLinear (l, Pid::chDepth, "Chorus Depth", 0.0f, 1.0f, 0.5f, percentText);
    addLinear (l, Pid::width, "Stereo Width", 0.0f, 2.0f, 1.0f, percentText);

    addFloat  (l, Pid::glide, "Glide", logRange (0.0f + 0.0001f, 2.0f), 0.0001f, secondsText);
    addInt    (l, Pid::bend, "Bend Range", 0, 24, 2);
    addInt    (l, Pid::voices, "Voices", 1, 12, 12);
    addChoice (l, Pid::voiceMode, "Voice Mode", { "Poly", "Mono", "Legato" }, 0);
    addLinear (l, Pid::master, "Master", -36.0f, 6.0f, -6.0f, dbText);

    return l;
}

//==================================================================================================
AnodeAudioProcessor::AnodeAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ANODE", createLayout())
{
    for (int i = 0; i < kNumParams; ++i)
    {
        params[static_cast<size_t> (i)] = apvts.getParameter (kParamIds[i]);
        raw[static_cast<size_t> (i)] = apvts.getRawParameterValue (kParamIds[i]);
        jassert (params[static_cast<size_t> (i)] != nullptr && raw[static_cast<size_t> (i)] != nullptr);
    }

    ensureSelectedTablesBuilt();
    updateDisplayIfNeeded (true);
    startTimerHz (20);
}

AnodeAudioProcessor::~AnodeAudioProcessor()
{
    stopTimer();
    importPool.removeAllJobs (true, 10000);
}

bool AnodeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void AnodeAudioProcessor::prepareToPlay (double sampleRate, int)
{
    ensureSelectedTablesBuilt(); // an offline render must not start before its tables exist
    readParameters (engineParams);
    engine->setParameters (engineParams);
    engine->prepare (sampleRate);
    setLatencySamples (engine->getLatencySamples());
    currentRate = sampleRate;
    switchFadeLength = std::max (1, juce::roundToInt (0.005 * sampleRate));
    seenProgramChange = programChangeBegin.load();
    switchPending = false;
    fadeInLeft = 0;
    blockTables = { nullptr, nullptr };
}

void AnodeAudioProcessor::readParameters (dsp::EngineParams& p) const noexcept
{
    auto v = [this] (Pid id) { return plain (id); };
    auto i = [this] (Pid id) { return juce::roundToInt (plain (id)); };
    auto b = [this] (Pid id) { return plain (id) >= 0.5f; };

    for (int o = 0; o < 2; ++o)
    {
        const Pid base = o == 0 ? Pid::aOn : Pid::bOn;
        auto& s = p.osc[static_cast<size_t> (o)];
        s.on = b (at (base, 0));
        s.position = v (at (base, 2));
        s.octave = i (at (base, 3));
        s.semitone = i (at (base, 4));
        s.fine = v (at (base, 5));
        s.warpMode = i (at (base, 6));
        s.warpAmount = v (at (base, 7));
        s.unison = i (at (base, 8));
        s.detune = v (at (base, 9));
        s.width = v (at (base, 10));
        s.level = v (at (base, 11));
        s.pan = v (at (base, 12));
    }

    p.subOn = b (Pid::subOn);   p.subOctave = i (Pid::subOct);   p.subShape = i (Pid::subShape);   p.subLevel = v (Pid::subLevel);
    p.noiseOn = b (Pid::noiseOn); p.noiseType = i (Pid::noiseType); p.noiseToneHz = v (Pid::noiseTone); p.noiseLevel = v (Pid::noiseLevel);

    p.filterOn = b (Pid::fltOn);  p.filterType = i (Pid::fltType);  p.cutoffHz = v (Pid::fltCutoff);
    p.resonance = v (Pid::fltRes); p.filterDrive = v (Pid::fltDrive); p.keytrack = v (Pid::fltKey); p.filterEnv = v (Pid::fltEnv);

    p.ampA = v (Pid::ampA); p.ampD = v (Pid::ampD); p.ampS = v (Pid::ampS); p.ampR = v (Pid::ampR); p.velocity = v (Pid::ampVel);
    p.modA = v (Pid::modA); p.modD = v (Pid::modD); p.modS = v (Pid::modS); p.modR = v (Pid::modR);

    for (int l = 0; l < 2; ++l)
    {
        const Pid base = l == 0 ? Pid::l1Shape : Pid::l2Shape;
        auto& s = p.lfo[static_cast<size_t> (l)];
        s.shape = i (at (base, 0));
        s.sync = b (at (base, 1));
        s.rateHz = v (at (base, 2));
        s.division = i (at (base, 3));
        s.retrigger = b (at (base, 4));
    }

    for (int s = 0; s < dsp::kNumModSlots; ++s)
    {
        const Pid base = at (Pid::m1Src, 3 * s);
        auto& slot = p.slots[static_cast<size_t> (s)];
        slot.source = i (at (base, 0));
        slot.dest = i (at (base, 1));
        slot.amount = v (at (base, 2));
    }

    p.thermionOn = b (Pid::thOn); p.thDriveDb = v (Pid::thDrive); p.thTape = v (Pid::thTape); p.thBias = v (Pid::thBias);
    p.thMix = v (Pid::thMix);     p.thOversampling = i (Pid::thOs); p.thFilter = i (Pid::thOsFilter);

    p.chorusMix = v (Pid::chMix); p.chorusRate = v (Pid::chRate); p.chorusDepth = v (Pid::chDepth); p.width = v (Pid::width);

    const float glide = v (Pid::glide);
    p.glide = glide <= 0.0002f ? 0.0f : glide; // the bottom of the range means "off"
    p.bendRange = i (Pid::bend);
    p.voices = i (Pid::voices);
    p.voiceMode = i (Pid::voiceMode);
    p.masterDb = v (Pid::master);
}

void AnodeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);

    if (buffer.getNumChannels() < 2 || n <= 0)
    {
        buffer.clear();
        return;
    }

    // Program change since the last block? engineParams / blockTables still hold the previous
    // block's (old preset's) values: render a short fade-out with them before switching.
    const uint32_t begin = programChangeBegin.load (std::memory_order_acquire);
    const bool changeStarted = begin != seenProgramChange && blockTables[0] != nullptr;
    seenProgramChange = begin;
    const bool changeInProgress = begin != programChangeEnd.load (std::memory_order_acquire);

    const auto oldParams = engineParams;
    const auto oldTables = blockTables;

    readParameters (engineParams);
    // Wavetables: one atomic load each. Built-ins are immutable once in the cache, so a table
    // change (automation, preset) takes effect at the next block without any rebuild.
    const dsp::Wavetable* tables[2] {};
    for (int o = 0; o < 2; ++o)
    {
        const auto oi = static_cast<size_t> (o);
        const int index = juce::roundToInt (raw[static_cast<size_t> (o == 0 ? Pid::aTable : Pid::bTable)]->load (std::memory_order_relaxed));
        const dsp::Wavetable* t = index == kUserTableIndex ? userTablePtr[oi].load (std::memory_order_acquire)
                                                            : tableCache->tryGet (index);
        if (t == nullptr && index == kUserTableIndex)
            t = tableCache->tryGet (0); // "User WAV" without a file: Basic Shapes
        if (t == nullptr)
            t = lastBuiltin[oi];        // still being built: keep the previous built-in
        else if (index != kUserTableIndex)
            lastBuiltin[oi] = t;
        tables[o] = t;
    }
    blockTables = { tables[0], tables[1] };

    int count = 0;
    for (const auto metadata : midi)
    {
        if (count >= kMaxEvents)
            break;

        const auto msg = metadata.getMessage();
        dsp::MidiEvent e;
        e.sampleOffset = juce::jlimit (0, n - 1, metadata.samplePosition);

        if (msg.isNoteOn())
        {
            e.type = dsp::MidiEvent::noteOn;
            e.number = static_cast<uint8_t> (msg.getNoteNumber());
            e.value = msg.getFloatVelocity();
        }
        else if (msg.isNoteOff())
        {
            e.type = dsp::MidiEvent::noteOff;
            e.number = static_cast<uint8_t> (msg.getNoteNumber());
        }
        else if (msg.isController())
        {
            e.type = dsp::MidiEvent::controller;
            e.number = static_cast<uint8_t> (msg.getControllerNumber());
            e.value = static_cast<float> (msg.getControllerValue()) / 127.0f;
        }
        else if (msg.isPitchWheel())
        {
            e.type = dsp::MidiEvent::pitchBend;
            e.value = static_cast<float> (msg.getPitchWheelValue() - 8192) / 8192.0f;
        }
        else if (msg.isChannelPressure())
        {
            e.type = dsp::MidiEvent::channelPressure;
            e.value = static_cast<float> (msg.getChannelPressureValue()) / 127.0f;
        }
        else
        {
            continue;
        }

        events[static_cast<size_t> (count++)] = e;
    }

    dsp::Transport transport;
    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto bpm = position->getBpm())         transport.bpm = *bpm;
            if (const auto ppq = position->getPpqPosition()) transport.ppq = *ppq;
            transport.playing = position->getIsPlaying();
        }
    }

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);
    int start = 0;
    const int firstEvent = 0;

    if (changeStarted && ! switchPending)
    {
        // fade out the old preset with its own parameters. The block's MIDI goes to the new
        // preset (delayed by at most the 5 ms fade): notes sent together with a program change
        // belong to it, and a mono / poly change would otherwise drop them.
        const int m = std::min (n, switchFadeLength);
        engine->setParameters (oldParams);
        engine->setTables (oldTables[0], oldTables[1]);
        renderSegment (left, right, 0, m, 0, 0, transport);
        for (int i = 0; i < m; ++i)
        {
            const float g = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * static_cast<float> (i + 1) / static_cast<float> (m));
            left[i] *= g;
            right[i] *= g;
        }
        start = m;
        switchPending = true;
    }

    if (switchPending && changeInProgress)
    {
        // the message thread is still writing the preset: stay silent, keep the note events
        engine->setParameters (oldParams);
        engine->setTables (oldTables[0], oldTables[1]);
        renderSegment (left, right, start, n - start, firstEvent, count, transport);
        juce::FloatVectorOperations::clear (left + start, n - start);
        juce::FloatVectorOperations::clear (right + start, n - start);
        engineParams = oldParams; // fade out is done; switch once the change is complete
        blockTables = oldTables;
        return;
    }

    if (switchPending)
    {
        switchPending = false;
        fadeInLeft = switchFadeLength;
    }

    engine->setParameters (engineParams);
    engine->setTables (tables[0], tables[1]);
    renderSegment (left, right, start, n - start, firstEvent, count, transport);

    for (int i = start; i < n && fadeInLeft > 0; ++i, --fadeInLeft)
    {
        const float x = static_cast<float> (switchFadeLength - fadeInLeft + 1) / static_cast<float> (switchFadeLength);
        const float g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x);
        left[i] *= g;
        right[i] *= g;
    }
}

void AnodeAudioProcessor::renderSegment (float* l, float* r, int start, int length, int firstEvent, int lastEvent,
                                         dsp::Transport transport) noexcept
{
    if (length <= 0)
        return;
    for (int e = firstEvent; e < lastEvent; ++e)
        events[static_cast<size_t> (e)].sampleOffset = std::max (0, events[static_cast<size_t> (e)].sampleOffset - start);
    if (start > 0 && transport.bpm > 0.0)
        transport.ppq += static_cast<double> (start) / currentRate * transport.bpm / 60.0;
    engine->process (l + start, r + start, length, events.data() + firstEvent, lastEvent - firstEvent, transport);
}

//==================================================================================================
void AnodeAudioProcessor::timerCallback()
{
    applyFinishedImports();
    updateDisplayIfNeeded();

    // free replaced user tables once the audio thread has certainly moved on (it re-reads the
    // pointer every block; two seconds is many orders of magnitude more than one block)
    const auto now = juce::Time::getMillisecondCounter();
    retired.erase (std::remove_if (retired.begin(), retired.end(), [&] (const Retired& r)
    {
        const bool inUse = r.table.get() == userTablePtr[0].load() || r.table.get() == userTablePtr[1].load();
        return ! inUse && now - r.since > 2000;
    }), retired.end());

    const int latency = engine->getLatencySamples();
    if (latency != getLatencySamples())
        setLatencySamples (latency);
}

int AnodeAudioProcessor::selectedTable (int osc) const noexcept
{
    return juce::roundToInt (plain (osc == 0 ? Pid::aTable : Pid::bTable));
}

void AnodeAudioProcessor::ensureSelectedTablesBuilt()
{
    (void) tableCache->get (0);
    for (int o = 0; o < 2; ++o)
        if (selectedTable (o) < kUserTableIndex)
            (void) tableCache->get (selectedTable (o));
}

void AnodeAudioProcessor::updateDisplayIfNeeded (bool force)
{
    for (int o = 0; o < 2; ++o)
    {
        const auto oi = static_cast<size_t> (o);
        int index = selectedTable (o);
        if (index == kUserTableIndex && userTables[oi] == nullptr)
            index = 0; // no file loaded yet: Basic Shapes

        if (! force && index == displayedIndex[oi] && (index != kUserTableIndex || userVersion[oi] == displayedUserVersion[oi]))
            continue;

        const dsp::Wavetable* wt = index == kUserTableIndex ? userTables[oi].get()
                                 : force ? tableCache->get (index) : tableCache->tryGet (index);
        if (wt == nullptr)
            continue; // still being built in the background: try again on the next tick

        displayedIndex[oi] = index;
        displayedUserVersion[oi] = userVersion[oi];
        tableNames[oi] = juce::String (wt->name);
        auto& d = display[oi];
        d.resize (static_cast<size_t> (dsp::Wavetable::kFrames * kDisplayPoints));
        for (int f = 0; f < dsp::Wavetable::kFrames; ++f)
            for (int i = 0; i < kDisplayPoints; ++i)
                d[static_cast<size_t> (f * kDisplayPoints + i)] = wt->read (4, static_cast<float> (f), i / double (kDisplayPoints));
        ++displayVersion[oi];
    }
}

std::shared_ptr<const dsp::Wavetable> AnodeAudioProcessor::makeUserTable (const std::vector<float>& frames, int count, const juce::String& name)
{
    auto wt = std::make_shared<dsp::Wavetable>();
    dsp::WavetableBuilder::fromFrames (*wt, frames, dsp::Wavetable::kBaseSize, count);
    wt->name = name.toStdString();
    return wt;
}

void AnodeAudioProcessor::installUserTable (int osc, std::shared_ptr<const dsp::Wavetable> table)
{
    const auto oi = static_cast<size_t> (osc);
    if (userTables[oi] != nullptr)
        retired.push_back ({ userTables[oi], juce::Time::getMillisecondCounter() });
    userTables[oi] = std::move (table);
    userTablePtr[oi].store (userTables[oi].get(), std::memory_order_release);
    ++userVersion[oi];
}

AnodeAudioProcessor::ImportResult AnodeAudioProcessor::importFile (int osc, const juce::File& file)
{
    ImportResult r;
    r.osc = osc;
    r.name = file.getFileNameWithoutExtension();

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
    {
        r.message = "Unsupported or unreadable audio file.";
        return r;
    }

    constexpr int frameLength = dsp::Wavetable::kBaseSize;
    const int length = static_cast<int> (std::min<juce::int64> (reader->lengthInSamples, dsp::Wavetable::kFrames * frameLength));
    if (length < 8)
    {
        r.message = "The file is too short.";
        return r;
    }

    juce::AudioBuffer<float> buffer (static_cast<int> (reader->numChannels), length);
    reader->read (&buffer, 0, length, 0, true, true);

    std::vector<float> mono (static_cast<size_t> (length), 0.0f);
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < length; ++i)
            mono[static_cast<size_t> (i)] += buffer.getSample (ch, i) / static_cast<float> (buffer.getNumChannels());

    if (length >= frameLength)
    {
        r.frameCount = length / frameLength;
        r.frames.assign (mono.begin(), mono.begin() + r.frameCount * frameLength);
    }
    else
    {
        // a single cycle of arbitrary length: periodic linear resampling to 2048
        r.frameCount = 1;
        r.frames.resize (frameLength);
        for (int i = 0; i < frameLength; ++i)
        {
            const double pos = i * static_cast<double> (length) / frameLength;
            const int i0 = static_cast<int> (pos);
            const double t = pos - i0;
            r.frames[static_cast<size_t> (i)] = static_cast<float> ((1.0 - t) * mono[static_cast<size_t> (i0 % length)]
                                                                    + t * mono[static_cast<size_t> ((i0 + 1) % length)]);
        }
    }

    r.table = makeUserTable (r.frames, r.frameCount, r.name);
    r.ok = true;
    r.message = "Loaded \"" + file.getFileName() + "\" into OSC " + (osc == 0 ? "A" : "B");
    return r;
}

void AnodeAudioProcessor::requestWavetableFile (int osc, const juce::File& file)
{
    ++importsPending;
    importStatus = "Building \"" + file.getFileName() + "\" ...";
    ++importStatusVersion;

    importPool.addJob ([this, osc, file]
    {
        auto result = importFile (osc, file);
        {
            const std::lock_guard<std::mutex> lock (importMutex);
            importsDone.push_back (std::move (result));
        }
    });
}

void AnodeAudioProcessor::applyFinishedImports()
{
    std::vector<ImportResult> done;
    {
        const std::lock_guard<std::mutex> lock (importMutex);
        done.swap (importsDone);
    }

    for (auto& r : done)
    {
        --importsPending;
        importStatus = r.message;
        ++importStatusVersion;
        if (! r.ok)
            continue;

        const auto oi = static_cast<size_t> (r.osc);
        userFrames[oi] = std::move (r.frames);
        userFrameCount[oi] = r.frameCount;
        userNames[oi] = r.name;
        installUserTable (r.osc, std::move (r.table));

        auto* p = param (r.osc == 0 ? Pid::aTable : Pid::bTable);
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (kUserTableIndex)));
    }

    if (! done.empty())
        updateDisplayIfNeeded();
}

void AnodeAudioProcessor::waitForImports()
{
    while (importsPending.load() > 0)
    {
        juce::Thread::sleep (2);
        applyFinishedImports();
    }
}

//==================================================================================================
int AnodeAudioProcessor::getNumPrograms()
{
    return static_cast<int> (factoryPresets().size());
}

const juce::String AnodeAudioProcessor::getProgramName (int index)
{
    const auto& presets = factoryPresets();
    return juce::isPositiveAndBelow (index, static_cast<int> (presets.size())) ? juce::String (presets[static_cast<size_t> (index)].name) : juce::String();
}

void AnodeAudioProcessor::setCurrentProgram (int index)
{
    const auto& presets = factoryPresets();
    if (! juce::isPositiveAndBelow (index, static_cast<int> (presets.size())))
        return;

    // Instrument tables are built first (~20 ms each), so the fade below stays short.
    const auto& preset = presets[static_cast<size_t> (index)];
    std::array<std::vector<float>, 2> frames;
    std::array<std::shared_ptr<const dsp::Wavetable>, 2> tables;
    for (int o = 0; o < 2; ++o)
        if (const int t = dsp::InstrumentTables::indexOf (preset.table (o)); t >= 0)
        {
            const auto oi = static_cast<size_t> (o);
            frames[oi] = dsp::InstrumentTables::frames (t);
            tables[oi] = makeUserTable (frames[oi], dsp::InstrumentTables::kFramesPerTable, preset.table (o));
        }

    currentProgram = index;
    programChangeBegin.fetch_add (1, std::memory_order_acq_rel);

    for (int o = 0; o < 2; ++o)
    {
        const auto oi = static_cast<size_t> (o);
        if (tables[oi] == nullptr)
            continue; // the slot keeps what it holds
        userFrames[oi] = std::move (frames[oi]);
        userFrameCount[oi] = dsp::InstrumentTables::kFramesPerTable;
        userNames[oi] = preset.table (o);
        installUserTable (o, std::move (tables[oi]));
    }

    for (auto* p : params)
        p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& [id, value] : preset.values)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        else
            jassertfalse; // typo in Presets.h
    }
    programChangeEnd.store (programChangeBegin.load(), std::memory_order_release);

    ensureSelectedTablesBuilt();
    updateDisplayIfNeeded();
}

juce::ValueTree AnodeAudioProcessor::createStateTree()
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("USER_TABLES"), nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    if (editorWidth.load() > 0)
        state.setProperty ("editorWidth", editorWidth.load(), nullptr);
    else
        state.removeProperty ("editorWidth", nullptr);

    juce::ValueTree user ("USER_TABLES");
    for (int o = 0; o < 2; ++o)
    {
        const auto oi = static_cast<size_t> (o);
        if (userFrames[oi].empty())
            continue;

        juce::MemoryBlock block (userFrames[oi].data(), userFrames[oi].size() * sizeof (float));
        juce::ValueTree t ("TABLE");
        t.setProperty ("osc", o, nullptr);
        t.setProperty ("name", userNames[oi], nullptr);
        t.setProperty ("frames", userFrameCount[oi], nullptr);
        t.setProperty ("data", block.toBase64Encoding(), nullptr);
        user.appendChild (t, nullptr);
    }
    state.appendChild (user, nullptr);
    return state;
}

void AnodeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = createStateTree().createXml())
        copyXmlToBinary (*xml, destData);
}

void AnodeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    applyStateTree (juce::ValueTree::fromXml (*xml));
    editorWidth.store (juce::jmax (0, xml->getIntAttribute ("editorWidth", 0)));
}

void AnodeAudioProcessor::applyStateTree (juce::ValueTree state)
{
    const auto user = state.getChildWithName ("USER_TABLES");

    for (int i = 0; i < user.getNumChildren(); ++i)
    {
        const auto t = user.getChild (i);
        const int o = t["osc"];
        if (o < 0 || o > 1)
            continue;

        juce::MemoryBlock block;
        if (! block.fromBase64Encoding (t["data"].toString()))
            continue;

        const auto oi = static_cast<size_t> (o);
        const int frames = juce::jlimit (1, dsp::Wavetable::kFrames, static_cast<int> (t["frames"]));
        const size_t expected = static_cast<size_t> (frames * dsp::Wavetable::kBaseSize);
        if (block.getSize() != expected * sizeof (float))
            continue;

        userFrames[oi].resize (expected);
        std::memcpy (userFrames[oi].data(), block.getData(), block.getSize());
        userFrameCount[oi] = frames;
        userNames[oi] = t["name"].toString();
        // synchronous on purpose: a host may render offline right after restoring a project
        installUserTable (o, makeUserTable (userFrames[oi], frames, userNames[oi]));
    }

    currentProgram = state.getProperty ("program", 0);
    state.removeChild (user, nullptr);
    apvts.replaceState (state);
    ensureSelectedTablesBuilt();
    updateDisplayIfNeeded (true);
}

juce::Result AnodeAudioProcessor::savePresetFile (const juce::File& file)
{
    auto state = createStateTree();
    state.removeProperty ("editorWidth", nullptr); // a window size is not part of a sound
    const auto xml = state.createXml();
    if (xml == nullptr || ! xml->writeTo (file))
        return juce::Result::fail ("Could not write \"" + file.getFileName() + "\".");
    return juce::Result::ok();
}

juce::Result AnodeAudioProcessor::loadPresetFile (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return juce::Result::fail ("\"" + file.getFileName() + "\" is not an Anode preset.");

    programChangeBegin.fetch_add (1, std::memory_order_acq_rel);
    applyStateTree (juce::ValueTree::fromXml (*xml));
    programChangeEnd.store (programChangeBegin.load(), std::memory_order_release);
    return juce::Result::ok();
}

juce::AudioProcessorEditor* AnodeAudioProcessor::createEditor()
{
    return new AnodeEditor (*this);
}

} // namespace anode

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new anode::AnodeAudioProcessor();
}
