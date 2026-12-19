#pragma once

// Shared helpers for the headless tests and the benchmark.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "SynthEngine.h"

namespace anode::test
{
using namespace anode::dsp;

/** Two wavetables + a heap-allocated engine prepared at the given rate. */
struct Rig
{
    std::unique_ptr<Wavetable> tableA = std::make_unique<Wavetable>();
    std::unique_ptr<Wavetable> tableB = std::make_unique<Wavetable>();
    std::unique_ptr<SynthEngine> engine = std::make_unique<SynthEngine>();
    double sampleRate;

    explicit Rig (double sr = 48000.0, int tableIndexA = 0, int tableIndexB = 2) : sampleRate (sr)
    {
        WavetableBuilder::builtin (*tableA, tableIndexA);
        WavetableBuilder::builtin (*tableB, tableIndexB);
        engine->setTables (tableA.get(), tableB.get());
    }

    void prepare (const EngineParams& p)
    {
        engine->setParameters (p);
        engine->prepare (sampleRate);
    }
};

/** Plain, deterministic "dry" settings: one saw, no filter / FX, unity-ish level. */
inline EngineParams dryParams()
{
    EngineParams p;
    p.osc[0].position = 2.0f / 3.0f; // Basic Shapes: saw
    p.osc[0].level = 1.0f;
    p.osc[1].on = false;
    p.filterOn = false;
    p.thermionOn = false;
    p.chorusMix = 0.0f;
    p.masterDb = 0.0f;
    p.ampA = 0.001f; p.ampD = 0.1f; p.ampS = 1.0f; p.ampR = 0.05f;
    p.velocity = 0.0f;
    return p;
}

inline MidiEvent noteOn (int note, float velocity = 1.0f, int offset = 0)
{
    MidiEvent e; e.type = MidiEvent::noteOn; e.number = static_cast<uint8_t> (note); e.value = velocity; e.sampleOffset = offset; return e;
}
inline MidiEvent noteOff (int note, int offset = 0)
{
    MidiEvent e; e.type = MidiEvent::noteOff; e.number = static_cast<uint8_t> (note); e.sampleOffset = offset; return e;
}
inline MidiEvent controller (int cc, float value, int offset = 0)
{
    MidiEvent e; e.type = MidiEvent::controller; e.number = static_cast<uint8_t> (cc); e.value = value; e.sampleOffset = offset; return e;
}

/** A "worst-case" patch: everything on, 7+7 unison, LP24 with drive, Thermion, chorus. */
inline EngineParams heavyParams (int oversampling, int osFilter)
{
    EngineParams p;
    for (auto& o : p.osc)
    {
        o.on = true; o.unison = 7; o.detune = 0.4f; o.width = 0.8f; o.level = 0.7f;
        o.warpMode = 1; o.warpAmount = 0.3f;
    }
    p.subOn = true; p.noiseOn = true; p.noiseType = 1;
    p.filterOn = true; p.filterType = 1; p.cutoffHz = 3000.0f; p.resonance = 0.4f; p.filterDrive = 0.4f; p.filterEnv = 0.3f;
    p.ampS = 1.0f;
    p.slots[0] = { srcLfo1, dstAPos, 0.4f };
    p.slots[1] = { srcLfo2, dstCutoff, 0.2f };
    p.slots[2] = { srcModEnv, dstBPos, 0.5f };
    p.slots[3] = { srcVelocity, dstAmp, 0.2f };
    p.slots[4] = { srcModWheel, dstBWarp, 0.5f };
    p.slots[5] = { srcRandom, dstAPan, 0.2f };
    p.lfo[0].rateHz = 3.0f; p.lfo[1].sync = true;
    p.thermionOn = true; p.thOversampling = oversampling; p.thFilter = osFilter; p.thDriveDb = 12.0f; p.thTape = 0.5f;
    p.chorusMix = 0.5f;
    return p;
}

inline std::string cpuName()
{
    char buffer[256] = {};
   #if defined (_WIN32)
    // no sysctl on Windows: the CPU description the OS puts in the environment
    size_t length = 0;
    if (getenv_s (&length, buffer, sizeof (buffer), "PROCESSOR_IDENTIFIER") != 0)
        buffer[0] = 0;
   #else
    if (FILE* f = popen ("sysctl -n machdep.cpu.brand_string 2>/dev/null", "r"))
    {
        if (fgets (buffer, sizeof (buffer), f) == nullptr) buffer[0] = 0;
        pclose (f);
    }
   #endif
    std::string s (buffer);
    while (! s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s.empty() ? "unknown" : s;
}

} // namespace anode::test
