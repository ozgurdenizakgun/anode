// Anode web build: a thin extern "C" layer over the JUCE-free DSP core (src/dsp/) for
// WebAssembly. Single-threaded: no std::thread, no locks. WavetableCache (which starts a thread)
// is not used; built-in tables are built one call at a time by anode_build_table() before audio
// starts, and user tables arrive ready-made (built by a Web Worker running this same module).
//
// Every function runs on the thread that owns the instance (the AudioWorklet's, or a Worker's).
// anode_process() does not allocate; functions that do (init, table building, user-table import
// buffers) are called from message handlers, never from inside process().

#include <emscripten/emscripten.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "InstrumentTables.h"
#include "ParamSpec.h"
#include "SynthEngine.h"
#include "../../src/plugin/Presets.h"

using namespace anode;

namespace
{
constexpr int kMaxEvents = 512;
constexpr int kNumBuiltins = dsp::WavetableBuilder::kNumBuiltins;

struct State
{
    std::unique_ptr<dsp::SynthEngine> engine;
    float values[spec::kNumParams] {};
    bool  paramsDirty = true;
    int   maxVoices = 8;
    dsp::EngineParams engineParams;
    dsp::Transport transport;

    std::unique_ptr<dsp::Wavetable> builtins[kNumBuiltins];
    std::unique_ptr<dsp::Wavetable> user[2], userPending[2]; // per oscillator, double-buffered

    dsp::MidiEvent events[kMaxEvents];
    int numEvents = 0;

    std::unique_ptr<dsp::Wavetable> importScratch; // Worker side of the import
};

State& st()
{
    static State s;
    return s;
}

void pushEvent (dsp::MidiEvent::Type type, int number, float value)
{
    auto& s = st();
    if (s.numEvents >= kMaxEvents)
        return; // a flood of events within one 128-frame block: drop the rest
    auto& e = s.events[s.numEvents++];
    e.type = type;
    e.number = static_cast<uint8_t> (dsp::clampTo (number, 0, 127));
    e.value = std::isfinite (value) ? value : 0.0f;
    e.sampleOffset = 0;
}

const dsp::Wavetable* tableFor (int osc)
{
    auto& s = st();
    const int choice = spec::tableChoice (s.values, osc);
    if (choice == spec::kUserTableIndex)
        return s.user[osc].get();
    return choice >= 0 && choice < kNumBuiltins ? s.builtins[choice].get() : nullptr;
}

float* rawSamples (dsp::Wavetable& wt) { return wt.frameData (0, 0) - 1; } // level 0 starts at offset 0
int    rawCount (const dsp::Wavetable& wt) { return static_cast<int> (wt.bytes() / sizeof (float)); }

/** Mono PCM -> frames of 2048, exactly as the plug-in's importFile(): whole frames if the file
    is at least one frame long, else one cycle resampled (periodic linear) to 2048. */
int framesFromPcm (const float* mono, int length, std::vector<float>& frames)
{
    constexpr int frameLength = dsp::Wavetable::kBaseSize;
    length = std::min (length, dsp::Wavetable::kFrames * frameLength);
    if (length < 8)
        return 0;

    if (length >= frameLength)
    {
        const int count = length / frameLength;
        frames.assign (mono, mono + count * frameLength);
        return count;
    }

    frames.resize (frameLength);
    for (int i = 0; i < frameLength; ++i)
    {
        const double pos = i * static_cast<double> (length) / frameLength;
        const int i0 = static_cast<int> (pos);
        const double t = pos - i0;
        frames[static_cast<size_t> (i)] = static_cast<float> ((1.0 - t) * mono[i0 % length] + t * mono[(i0 + 1) % length]);
    }
    return 1;
}
} // namespace

extern "C" {

//-------------------------------------------------------------------------------------- lifecycle
EMSCRIPTEN_KEEPALIVE void* anode_alloc (int bytes) { return std::malloc (static_cast<size_t> (bytes)); }
EMSCRIPTEN_KEEPALIVE void  anode_free (void* p)    { std::free (p); }

/** Creates the engine (no tables yet: call anode_build_table for 0 ... 7). */
EMSCRIPTEN_KEEPALIVE int anode_init (float sampleRate, int maxVoices)
{
    auto& s = st();
    s.engine = std::make_unique<dsp::SynthEngine>();
    s.maxVoices = dsp::clampTo (maxVoices, 1, dsp::SynthEngine::kMaxVoices);
    spec::setDefaults (s.values);
    spec::toEngineParams (s.values, s.engineParams);
    s.engineParams.voices = std::min (s.engineParams.voices, s.maxVoices);
    s.engine->setParameters (s.engineParams);
    s.engine->prepare (static_cast<double> (sampleRate));
    s.paramsDirty = true;
    s.numEvents = 0;
    return 0;
}

EMSCRIPTEN_KEEPALIVE int anode_num_tables() { return kNumBuiltins; }

/** Builds built-in table i (allocates ~5.25 MB). Returns 1 if built now, 0 if already there. */
EMSCRIPTEN_KEEPALIVE int anode_build_table (int i)
{
    auto& s = st();
    if (i < 0 || i >= kNumBuiltins || s.builtins[i] != nullptr)
        return 0;
    auto wt = std::make_unique<dsp::Wavetable>();
    dsp::WavetableBuilder::builtin (*wt, i);
    s.builtins[i] = std::move (wt);
    return 1;
}

EMSCRIPTEN_KEEPALIVE int anode_tables_ready()
{
    for (const auto& t : st().builtins)
        if (t == nullptr)
            return 0;
    return 1;
}

EMSCRIPTEN_KEEPALIVE const char* anode_table_name (int i)
{
    return i >= 0 && i <= spec::kUserTableIndex ? spec::kTableChoices[i] : "";
}

/** Renders n frames into L / R (pointers into this module's memory). Never allocates. */
EMSCRIPTEN_KEEPALIVE void anode_process (float* L, float* R, int n)
{
    auto& s = st();
    if (s.engine == nullptr || n <= 0)
    {
        if (n > 0) { std::memset (L, 0, sizeof (float) * static_cast<size_t> (n)); std::memset (R, 0, sizeof (float) * static_cast<size_t> (n)); }
        s.numEvents = 0;
        return;
    }

    if (s.paramsDirty)
    {
        spec::toEngineParams (s.values, s.engineParams);
        s.engineParams.voices = std::min (s.engineParams.voices, s.maxVoices);
        s.engine->setParameters (s.engineParams);
        s.paramsDirty = false;
    }

    s.engine->setTables (tableFor (0), tableFor (1));
    s.engine->process (L, R, n, s.events, s.numEvents, s.transport);
    s.numEvents = 0;
}

//------------------------------------------------------------------------------------------- notes
EMSCRIPTEN_KEEPALIVE void anode_note_on (int note, float velocity) { pushEvent (dsp::MidiEvent::noteOn, note, dsp::clampTo (velocity, 0.0f, 1.0f)); }
EMSCRIPTEN_KEEPALIVE void anode_note_off (int note)                { pushEvent (dsp::MidiEvent::noteOff, note, 0.0f); }
EMSCRIPTEN_KEEPALIVE void anode_all_notes_off()                   { pushEvent (dsp::MidiEvent::allNotesOff, 0, 0.0f); }
EMSCRIPTEN_KEEPALIVE void anode_pitch_bend (float v)               { pushEvent (dsp::MidiEvent::pitchBend, 0, dsp::clampTo (v, -1.0f, 1.0f)); }
EMSCRIPTEN_KEEPALIVE void anode_controller (int cc, float v)       { pushEvent (dsp::MidiEvent::controller, cc, dsp::clampTo (v, 0.0f, 1.0f)); }
EMSCRIPTEN_KEEPALIVE void anode_channel_pressure (float v)         { pushEvent (dsp::MidiEvent::channelPressure, 0, dsp::clampTo (v, 0.0f, 1.0f)); }

/** Panic: drops queued events, then MIDI CC 120 (All Sound Off), which the engine handles as a
    hard stop of every voice, followed by CC 64 off (sustain pedal released). */
EMSCRIPTEN_KEEPALIVE void anode_panic()
{
    st().numEvents = 0;
    pushEvent (dsp::MidiEvent::controller, 64, 0.0f);
    pushEvent (dsp::MidiEvent::controller, 120, 1.0f);
}

EMSCRIPTEN_KEEPALIVE void anode_set_bpm (float bpm)
{
    st().transport.bpm = dsp::clampTo (static_cast<double> (bpm), 20.0, 400.0);
}

//-------------------------------------------------------------------------------------- parameters
EMSCRIPTEN_KEEPALIVE int         anode_param_count()       { return spec::kNumParams; }
EMSCRIPTEN_KEEPALIVE const char* anode_param_id (int i)    { return i >= 0 && i < spec::kNumParams ? spec::kParams[i].id : ""; }
EMSCRIPTEN_KEEPALIVE const char* anode_param_name (int i)  { return i >= 0 && i < spec::kNumParams ? spec::kParams[i].name : ""; }
EMSCRIPTEN_KEEPALIVE int         anode_param_kind (int i)  { return i >= 0 && i < spec::kNumParams ? static_cast<int> (spec::kParams[i].kind) : -1; }
EMSCRIPTEN_KEEPALIVE float       anode_param_min (int i)   { return i >= 0 && i < spec::kNumParams ? spec::kParams[i].lo : 0.0f; }
EMSCRIPTEN_KEEPALIVE float       anode_param_max (int i)   { return i >= 0 && i < spec::kNumParams ? spec::kParams[i].hi : 0.0f; }
EMSCRIPTEN_KEEPALIVE float       anode_param_default (int i) { return i >= 0 && i < spec::kNumParams ? spec::kParams[i].def : 0.0f; }
EMSCRIPTEN_KEEPALIVE const char* anode_param_choice (int i, int k)
{
    if (i < 0 || i >= spec::kNumParams || spec::kParams[i].choices == nullptr || k < 0 || k > static_cast<int> (spec::kParams[i].hi))
        return "";
    return spec::kParams[i].choices[k];
}

/** Plain value (Hz, s, dB, index ...). Clamped and snapped like a host parameter. */
EMSCRIPTEN_KEEPALIVE void anode_set_param (int i, float value)
{
    if (i < 0 || i >= spec::kNumParams)
        return;
    auto& s = st();
    s.values[i] = spec::legalise (i, value);
    s.paramsDirty = true;
}

EMSCRIPTEN_KEEPALIVE float anode_get_param (int i) { return i >= 0 && i < spec::kNumParams ? st().values[i] : 0.0f; }

EMSCRIPTEN_KEEPALIVE void anode_set_voice_mode (int mode) { anode_set_param (spec::indexOf ("voice_mode"), static_cast<float> (mode)); }

/** Polyphony ceiling of this page (8 by default, 12 at most); presets cannot exceed it. */
EMSCRIPTEN_KEEPALIVE void anode_set_max_voices (int n)
{
    st().maxVoices = dsp::clampTo (n, 1, dsp::SynthEngine::kMaxVoices);
    st().paramsDirty = true;
}

//----------------------------------------------------------------------------------------- presets
EMSCRIPTEN_KEEPALIVE int         anode_preset_count()            { return static_cast<int> (factoryPresets().size()); }
EMSCRIPTEN_KEEPALIVE const char* anode_preset_name (int i)       { return i >= 0 && i < anode_preset_count() ? factoryPresets()[static_cast<size_t> (i)].name : ""; }
EMSCRIPTEN_KEEPALIVE const char* anode_preset_category (int i)   { return i >= 0 && i < anode_preset_count() ? factoryPresets()[static_cast<size_t> (i)].category : ""; }
EMSCRIPTEN_KEEPALIVE int         anode_category_count()          { return kNumPresetCategories; }
EMSCRIPTEN_KEEPALIVE const char* anode_category_name (int c)     { return c >= 0 && c < kNumPresetCategories ? kPresetCategories[c] : ""; }
EMSCRIPTEN_KEEPALIVE int         anode_browse_order (int k)
{
    const auto& order = presetBrowseOrder();
    return k >= 0 && k < static_cast<int> (order.size()) ? order[static_cast<size_t> (k)] : -1;
}

/** Defaults + the preset's values, as setCurrentProgram() does in the plug-in. Held notes keep
    sounding (the engine's smoothers glide to the new values). */
EMSCRIPTEN_KEEPALIVE int anode_load_preset (int index)
{
    if (index < 0 || index >= anode_preset_count())
        return 0;
    auto& s = st();
    spec::setDefaults (s.values);
    for (const auto& [id, value] : factoryPresets()[static_cast<size_t> (index)].values)
    {
        const int k = spec::indexOf (id);
        if (k >= 0)
            s.values[k] = spec::legalise (k, value);
    }
    s.paramsDirty = true;
    return 1;
}

//------------------------------------------------------------------------------ instrument tables
// A preset may name an instrument wavetable for the "User WAV" slot of an oscillator. The page
// gets its frames here (in a Worker) and installs them like an imported .wav.

/** Instrument table (index) that preset i puts into oscillator osc, -1 for none. */
EMSCRIPTEN_KEEPALIVE int anode_preset_table (int i, int osc)
{
    return i >= 0 && i < anode_preset_count() ? dsp::InstrumentTables::indexOf (factoryPresets()[static_cast<size_t> (i)].table (osc)) : -1;
}

EMSCRIPTEN_KEEPALIVE int         anode_instrument_count()      { return dsp::InstrumentTables::kCount; }
EMSCRIPTEN_KEEPALIVE const char* anode_instrument_name (int t) { return t >= 0 && t < dsp::InstrumentTables::kCount ? dsp::InstrumentTables::kNames[t] : ""; }
EMSCRIPTEN_KEEPALIVE int         anode_instrument_length()     { return dsp::InstrumentTables::kFramesPerTable * dsp::InstrumentTables::kFrameLength; }

/** Writes the frames of instrument table t (anode_instrument_length() floats) to dest. */
EMSCRIPTEN_KEEPALIVE int anode_instrument_frames (int t, float* dest)
{
    if (t < 0 || t >= dsp::InstrumentTables::kCount || dest == nullptr)
        return 0;
    const auto f = dsp::InstrumentTables::frames (t);
    std::memcpy (dest, f.data(), f.size() * sizeof (float));
    return static_cast<int> (f.size());
}

//------------------------------------------------------------------------------------ user tables
// Worker side: anode_import_build() turns mono PCM into a finished table and returns a pointer to
// its samples (anode_table_float_count() floats). The Worker copies them out and transfers them.
// Worklet side: anode_user_table_target() gives the buffer to copy them into, then
// anode_user_table_commit() swaps it in between two process() calls.

EMSCRIPTEN_KEEPALIVE int anode_table_float_count()
{
    static const int count = [] { dsp::Wavetable t; return rawCount (t); }();
    return count;
}

/** Returns the number of 2048-sample frames used (0 = too short), or -1 on bad input. */
EMSCRIPTEN_KEEPALIVE int anode_import_build (const float* mono, int length)
{
    if (mono == nullptr || length <= 0)
        return -1;
    std::vector<float> frames;
    const int count = framesFromPcm (mono, length, frames);
    if (count == 0)
        return 0;
    auto& s = st();
    if (s.importScratch == nullptr)
        s.importScratch = std::make_unique<dsp::Wavetable>();
    dsp::WavetableBuilder::fromFrames (*s.importScratch, frames, dsp::Wavetable::kBaseSize, count);
    return count;
}

EMSCRIPTEN_KEEPALIVE float* anode_import_result()
{
    auto& s = st();
    return s.importScratch != nullptr ? rawSamples (*s.importScratch) : nullptr;
}

EMSCRIPTEN_KEEPALIVE float* anode_user_table_target (int osc)
{
    if (osc < 0 || osc > 1)
        return nullptr;
    auto& s = st();
    if (s.userPending[osc] == nullptr)
        s.userPending[osc] = std::make_unique<dsp::Wavetable>();
    return rawSamples (*s.userPending[osc]);
}

EMSCRIPTEN_KEEPALIVE void anode_user_table_commit (int osc)
{
    if (osc < 0 || osc > 1)
        return;
    auto& s = st();
    if (s.userPending[osc] != nullptr)
        std::swap (s.user[osc], s.userPending[osc]);
}

/** Same as the Worker path in one call (builds on this thread: ~ one table build of blocking). */
EMSCRIPTEN_KEEPALIVE int anode_import_wav (const float* mono, int length, int osc)
{
    const int count = anode_import_build (mono, length);
    if (count <= 0 || osc < 0 || osc > 1)
        return count;
    std::memcpy (anode_user_table_target (osc), anode_import_result(), sizeof (float) * static_cast<size_t> (anode_table_float_count()));
    anode_user_table_commit (osc);
    return count;
}

//----------------------------------------------------------------------------------------- display
/** Newest `count` output samples: (L + R) / 2 after master and limiter (the engine's scope tap). */
EMSCRIPTEN_KEEPALIVE void anode_get_scope (float* dest, int count)
{
    if (st().engine != nullptr && dest != nullptr)
        st().engine->getScope().readLatest (dest, count);
}

EMSCRIPTEN_KEEPALIVE float anode_get_mod (int dest)        { return st().engine != nullptr && dest >= 0 && dest < dsp::dstCount ? st().engine->getModOffset (dest) : 0.0f; }
EMSCRIPTEN_KEEPALIVE float anode_get_frame_position (int o) { return st().engine != nullptr && (o == 0 || o == 1) ? st().engine->getLiveFramePosition (o) : -1.0f; }
EMSCRIPTEN_KEEPALIVE int   anode_active_voices()            { return st().engine != nullptr ? st().engine->getActiveVoiceCount() : 0; }
EMSCRIPTEN_KEEPALIVE int   anode_latency_samples()          { return st().engine != nullptr ? st().engine->getLatencySamples() : 0; }

/** 64 frames x `points` samples of oscillator `osc`'s current table (mip level 4, as the plug-in
    draws it). Returns 0 if that table is not available yet. */
EMSCRIPTEN_KEEPALIVE int anode_get_wavetable_slice (int osc, float* dest, int points)
{
    if (osc < 0 || osc > 1 || dest == nullptr || points <= 0)
        return 0;
    const auto* wt = tableFor (osc);
    if (wt == nullptr)
        return 0;
    for (int f = 0; f < dsp::Wavetable::kFrames; ++f)
        for (int i = 0; i < points; ++i)
            dest[f * points + i] = wt->read (4, static_cast<float> (f), i / static_cast<double> (points));
    return dsp::Wavetable::kFrames;
}

} // extern "C"
