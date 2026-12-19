#pragma once

#include "ModMatrix.h"
#include "Modulators.h"
#include "NoiseSub.h"
#include "StereoChorus.h"
#include "ThermionStage.h"
#include "WavetableOsc.h"
#include "ZdfSvf.h"

namespace anode::dsp
{

//==================================================================================================
// Parameters (plain values, copied once per block from the host layer)

struct OscSettings
{
    bool  on = true;
    float position = 0.0f;   // 0 ... 1
    int   octave = 0;        // -3 ... 3
    int   semitone = 0;      // -12 ... 12
    float fine = 0.0f;       // cents -100 ... 100
    int   warpMode = 0;
    float warpAmount = 0.0f; // 0 ... 1
    int   unison = 1;        // 1 ... 7
    float detune = 0.25f;    // 0 ... 1
    float width = 0.6f;      // 0 ... 1
    float level = 0.75f;     // 0 ... 1
    float pan = 0.0f;        // -1 ... 1
};

struct LfoSettings
{
    int   shape = 0;
    bool  sync = false;
    float rateHz = 1.0f;     // 0.01 ... 30
    int   division = 7;      // index into kDivisionBeats
    bool  retrigger = true;
};

struct EngineParams
{
    std::array<OscSettings, 2> osc;

    bool  subOn = false;    int subOctave = 0;  int subShape = 0;  float subLevel = 0.5f;
    bool  noiseOn = false;  int noiseType = 0;  float noiseToneHz = 9000.0f;  float noiseLevel = 0.2f;

    bool  filterOn = true;  int filterType = 1;
    float cutoffHz = 9000.0f, resonance = 0.15f, filterDrive = 0.0f, keytrack = 0.3f, filterEnv = 0.0f;

    float ampA = 0.003f, ampD = 0.4f, ampS = 0.8f, ampR = 0.35f, velocity = 0.5f;
    float modA = 0.005f, modD = 0.5f, modS = 0.0f, modR = 0.4f;

    std::array<LfoSettings, 2> lfo;
    std::array<ModSlot, kNumModSlots> slots;

    float glide = 0.0f;     int bendRange = 2;  int voices = 12;  float masterDb = -6.0f;
    int   voiceMode = 0;    // VoiceMode: poly / mono (retrigger) / legato

    bool  thermionOn = true;
    float thDriveDb = 6.0f, thTape = 0.3f, thBias = 0.0f, thMix = 1.0f;
    int   thOversampling = 1, thFilter = 0;

    float chorusMix = 0.0f, chorusRate = 0.4f, chorusDepth = 0.5f, width = 1.0f;
};

enum class VoiceMode : int { poly = 0, mono, legato, count };
inline constexpr const char* kVoiceModeNames[] = { "Poly", "Mono", "Legato" };

struct MidiEvent
{
    enum Type : uint8_t { noteOn, noteOff, controller, pitchBend, channelPressure, allNotesOff };
    Type    type = noteOn;
    uint8_t number = 0;  // note / CC number
    float   value = 0.0f; // velocity 0..1, CC 0..1, bend -1..1, pressure 0..1
    int     sampleOffset = 0;
};

struct Transport
{
    double bpm = 120.0;
    double ppq = 0.0;
    bool   playing = false;
};

/** Normalised cutoff: 20 Hz * 1000^x, x in 0 ... 1 (= the host parameter's normalised value). */
inline float cutoffToNorm (float hz) noexcept { return static_cast<float> (std::log (clampTo (hz, 20.0f, 20000.0f) / 20.0f) / std::log (1000.0)); }
inline float normToCutoff (float x) noexcept  { return 20.0f * static_cast<float> (std::pow (1000.0, static_cast<double> (x))); }
inline constexpr double kLfoRateLogSpan = 8.00636757; // ln (30 / 0.01)

//==================================================================================================
enum SmoothedId : int
{
    smAPos, smAWarp, smADetune, smAWidth, smALevel, smAPan,
    smBPos, smBWarp, smBDetune, smBWidth, smBLevel, smBPan,
    smSubLevel, smNoiseLevel, smNoiseTone,
    smCutoff, smResonance, smDrive, smKeytrack, smFilterEnv, smAmpSustain, smModSustain,
    smSlot0, smSlot1, smSlot2, smSlot3, smSlot4, smSlot5,
    smBend, smModWheel, smAftertouch,
    smCount
};

/** Everything a voice needs for one control-rate sub-block. */
struct VoiceContext
{
    const EngineParams* params = nullptr;
    const Wavetable* tables[2] = { nullptr, nullptr };
    std::array<float, smCount> sm {};
    std::array<ModSlot, kNumModSlots> slots {};
    double sampleRate = 48000.0;
    double limitNorm = 0.5;
    double bpm = 120.0, ppq = 0.0;
    bool   playing = false;
    float  glideCoefficient = 1.0f;
    const double* globalLfoPhase = nullptr;
};

//==================================================================================================
class Voice
{
public:
    static constexpr int kMaxBlock = 16;

    void prepare (double sr, uint32_t seed) noexcept
    {
        sampleRate = sr;
        ampEnv.setSampleRate (sr);
        modEnv.setSampleRate (sr);
        rng.seed (seed);
        noise.seed (seed * 2654435761u + 1u);
        lfo[0].seed (seed + 17u);
        lfo[1].seed (seed + 31u);
        stealLength = std::max (1, static_cast<int> (0.003 * sr)); // 3 ms micro-fade
        kill();
    }

    void kill() noexcept
    {
        active = false;
        stealing = false;
        ampEnv.reset();
        modEnv.reset();
        filter.reset();
        noise.reset();
    }

    bool  isActive() const noexcept   { return active; }
    bool  isReleased() const noexcept { return released; }
    bool  isStealing() const noexcept { return stealing; }
    int   getNote() const noexcept    { return noteNumber; }
    float getLevel() const noexcept   { return ampEnv.value(); }

    uint64_t age = 0;
    bool sustained = false;

    void start (int note, float vel, float fromNote, const VoiceContext& c) noexcept
    {
        const bool wasActive = active;
        noteNumber = note;
        velocity = vel;
        targetNote = static_cast<float> (note);
        currentNote = fromNote;
        released = false;
        sustained = false;
        releaseOnStart = false;
        active = true;
        stealing = false;
        randomValue = rng.bipolar();

        if (! wasActive)
        {
            filter.reset();
            noise.reset();
            ampEnv.reset();
            modEnv.reset();
            firstBlock = true;
        }

        for (int o = 0; o < 2; ++o)
            osc[static_cast<size_t> (o)].start (rng, c.params->osc[static_cast<size_t> (o)].unison > 1,
                                               c.params->osc[static_cast<size_t> (o)].warpMode);
        sub.start();

        for (int l = 0; l < 2; ++l)
        {
            const auto& s = c.params->lfo[static_cast<size_t> (l)];
            if (s.retrigger)
                lfo[static_cast<size_t> (l)].setPhase (0.0);
            else if (c.globalLfoPhase != nullptr)
                lfo[static_cast<size_t> (l)].setPhase (c.globalLfoPhase[l]);
        }

        ampEnv.gateOn();
        modEnv.gateOn();
    }

    /** Same key pressed again while this voice still holds it: restart envelopes in place. */
    void retrigger (float vel) noexcept
    {
        velocity = vel;
        released = false;
        sustained = false;
        ampEnv.gateOn();
        modEnv.gateOn();
    }

    /** Mono / legato: move this sounding voice to another note without restarting the
        oscillators (no phase reset, so no click). glide: keep the current pitch and slide;
        retrigger: restart both envelopes from their current level. */
    void moveTo (int note, float vel, bool retrigger, bool glide) noexcept
    {
        if (stealing)
        {
            pendingNote = note;
            pendingVelocity = vel;
            noteNumber = note;
            return;
        }

        noteNumber = note;
        targetNote = static_cast<float> (note);
        if (! glide)
            currentNote = targetNote;
        released = false;
        sustained = false;

        if (retrigger)
        {
            velocity = vel;
            ampEnv.gateOn();
            modEnv.gateOn();
        }
    }

    void release() noexcept
    {
        released = true;
        sustained = false;
        if (stealing)
            releaseOnStart = true;
        ampEnv.gateOff();
        modEnv.gateOff();
    }

    /** Fade the current sound out over 3 ms, then start the new note. */
    void steal (int note, float vel, float fromNote) noexcept
    {
        stealing = true;
        stealCountdown = stealLength;
        pendingNote = note;
        pendingVelocity = vel;
        pendingFrom = fromNote;
        noteNumber = note; // identity moves to the new note immediately (for note-off matching)
        released = false;
        sustained = false;
        releaseOnStart = false;
    }

    void render (float* L, float* R, int n, const VoiceContext& c) noexcept
    {
        if (! active)
            return;

        if (stealing && stealCountdown <= 0)
        {
            const bool releaseNow = releaseOnStart;
            active = false; // treat as a fresh start: clear filter / envelope memory
            start (pendingNote, pendingVelocity, pendingFrom, c);
            if (releaseNow)
                release();
        }

        const EngineParams& p = *c.params;
        const auto& sm = c.sm;

        ampEnv.setParameters (p.ampA, p.ampD, sm[smAmpSustain], p.ampR);
        modEnv.setParameters (p.modA, p.modD, sm[smModSustain], p.modR);

        // --- modulation sources --------------------------------------------------------------
        ModSources src {};
        double lfoInc[2] {};

        for (int l = 0; l < 2; ++l)
        {
            const auto li = static_cast<size_t> (l);
            const auto& s = p.lfo[li];
            double hz;

            if (s.sync)
            {
                const double beats = kDivisionBeats[clampTo (s.division, 0, kNumDivisions - 1)];
                hz = c.bpm / 60.0 / beats;
                if (c.playing && ! s.retrigger)
                    lfo[li].setPhase (c.ppq / beats); // locked to the host's bar grid
            }
            else
            {
                hz = s.rateHz;
            }

            hz *= std::exp (static_cast<double> (mods[static_cast<size_t> (dstLfo1Rate + l)]) * kLfoRateLogSpan);
            src[static_cast<size_t> (srcLfo1 + l)] = lfo[li].value (s.shape);
            lfoInc[l] = hz * n / sampleRate;
        }

        src[srcModEnv]     = modEnv.value();
        src[srcAmpEnv]     = ampEnv.value();
        src[srcVelocity]   = velocity;
        src[srcNote]       = (static_cast<float> (noteNumber) - 60.0f) / 60.0f;
        src[srcModWheel]   = sm[smModWheel];
        src[srcAftertouch] = sm[smAftertouch];
        src[srcRandom]     = randomValue;

        evaluateMatrix (src, c.slots.data(), mods);

        for (int l = 0; l < 2; ++l)
            lfo[static_cast<size_t> (l)].advance (lfoInc[l]);

        // --- pitch ---------------------------------------------------------------------------
        currentNote += (targetNote - currentNote) * c.glideCoefficient;
        const double basePitch = currentNote + sm[smBend] * static_cast<float> (p.bendRange);

        // --- per-sample gain ramps ------------------------------------------------------------
        float tmpL[kMaxBlock] {}, tmpR[kMaxBlock] {}, mono[kMaxBlock] {}, ramp[kMaxBlock];
        const float invN = 1.0f / static_cast<float> (n);
        const float detuneMod = mods[dstDetune];

        auto makeRamp = [&] (float& previous, float target)
        {
            if (firstBlock) previous = target;
            const float step = (target - previous) * invN;
            for (int i = 0; i < n; ++i)
                ramp[i] = previous + step * static_cast<float> (i + 1);
            previous = target;
        };

        static constexpr int smBase[2] = { smAPos, smBPos };
        static constexpr int dPos[2] = { dstAPos, dstBPos }, dPitch[2] = { dstAPitch, dstBPitch };
        static constexpr int dWarp[2] = { dstAWarp, dstBWarp }, dLevel[2] = { dstALevel, dstBLevel }, dPan[2] = { dstAPan, dstBPan };

        for (int o = 0; o < 2; ++o)
        {
            const auto oi = static_cast<size_t> (o);
            const auto& os = p.osc[oi];
            const int b = smBase[o];

            const double pitch = basePitch + os.octave * 12 + os.semitone + os.fine * 0.01
                               + mods[static_cast<size_t> (dPitch[o])] * kPitchModSemitones;
            const double inc = clampTo (noteToHz (pitch) / sampleRate, 0.0, 0.49);
            if (firstBlock) previousInc[oi] = inc;

            const float position = clampTo (sm[static_cast<size_t> (b)] + mods[static_cast<size_t> (dPos[o])], 0.0f, 1.0f);
            framePosition[oi] = position;

            const float level = clampTo (sm[static_cast<size_t> (b + 4)] + mods[static_cast<size_t> (dLevel[o])], 0.0f, 1.0f);
            makeRamp (previousLevel[oi], os.on ? level : 0.0f);

            if (os.on && c.tables[o] != nullptr)
            {
                OscRenderParams r;
                r.table      = c.tables[o];
                r.frame      = position * static_cast<float> (Wavetable::kFrames - 1);
                r.warpMode   = os.warpMode;
                r.warpAmount = clampTo (sm[static_cast<size_t> (b + 1)] + mods[static_cast<size_t> (dWarp[o])], 0.0f, 1.0f);
                r.unison     = os.unison;
                r.detune     = clampTo (sm[static_cast<size_t> (b + 2)] + detuneMod, 0.0f, 1.0f);
                r.width      = sm[static_cast<size_t> (b + 3)];
                r.pan        = clampTo (sm[static_cast<size_t> (b + 5)] + 2.0f * mods[static_cast<size_t> (dPan[o])], -1.0f, 1.0f);
                r.incStart   = previousInc[oi];
                r.incEnd     = inc;
                r.limitNorm  = c.limitNorm;
                r.gain       = ramp;
                osc[oi].render (r, tmpL, tmpR, n);
            }
            previousInc[oi] = inc;
        }

        // --- sub & noise (mono) --------------------------------------------------------------
        {
            const double subPitch = basePitch - 12.0 * (p.subOctave == 0 ? 1 : 2);
            const double inc = clampTo (noteToHz (subPitch) / sampleRate, 0.0, 0.49);
            if (firstBlock) previousSubInc = inc;
            const float level = p.subOn ? clampTo (sm[smSubLevel] + mods[dstSubLevel], 0.0f, 1.0f) : 0.0f;
            makeRamp (previousSubLevel, level);
            if (p.subOn)
                sub.render (mono, n, previousSubInc, inc, p.subShape, ramp);
            previousSubInc = inc;
        }
        {
            const float level = p.noiseOn ? clampTo (sm[smNoiseLevel] + mods[dstNoiseLevel], 0.0f, 1.0f) : 0.0f;
            makeRamp (previousNoiseLevel, level * 0.5f);
            if (p.noiseOn)
            {
                const float coefficient = 1.0f - std::exp (static_cast<float> (-kTwoPi * sm[smNoiseTone] / sampleRate));
                noise.render (mono, n, p.noiseType, coefficient, ramp);
            }
        }
        for (int i = 0; i < n; ++i)
        {
            tmpL[i] += mono[i] * 0.7071f;
            tmpR[i] += mono[i] * 0.7071f;
        }

        // --- filter ---------------------------------------------------------------------------
        if (p.filterOn)
        {
            const float key = sm[smKeytrack] * (static_cast<float> (currentNote) - 60.0f) / (12.0f * 9.96578428f);
            const float norm = sm[smCutoff] + key + sm[smFilterEnv] * modEnv.value() + mods[dstCutoff];
            const float g = VoiceFilter::gFromHz (normToCutoff (clampTo (norm, 0.0f, 1.05f)), sampleRate);
            if (firstBlock) previousG = g;
            filter.process (tmpL, tmpR, n, p.filterType, previousG, g,
                            clampTo (sm[smResonance] + mods[dstResonance], 0.0f, 1.0f),
                            clampTo (sm[smDrive] + mods[dstDrive], 0.0f, 1.0f));
            previousG = g;
        }

        // --- amplifier ------------------------------------------------------------------------
        const float velocityGain = 1.0f - p.velocity + p.velocity * velocity;
        makeRamp (previousAmpMod, clampTo (1.0f + mods[dstAmp], 0.0f, 2.0f) * velocityGain);
        const float stealStep = 1.0f / static_cast<float> (stealLength);

        for (int i = 0; i < n; ++i)
        {
            float g = ampEnv.next() * ramp[i];
            if (stealing)
            {
                g *= std::max (0.0f, static_cast<float> (stealCountdown) * stealStep);
                --stealCountdown;
            }
            L[i] += tmpL[i] * g;
            R[i] += tmpR[i] * g;
        }

        modEnv.advance (n);
        firstBlock = false;

        if (! stealing && ! ampEnv.isActive())
            active = false;
    }

    const ModOffsets& getMods() const noexcept { return mods; }
    float getFramePosition (int o) const noexcept { return framePosition[static_cast<size_t> (o)]; }

private:
    double sampleRate = 48000.0;
    Rng rng;
    std::array<WavetableOsc, 2> osc;
    SubOsc sub;
    NoiseGen noise;
    VoiceFilter filter;
    Adsr ampEnv, modEnv;
    std::array<Lfo, 2> lfo;
    ModOffsets mods {};

    bool active = false, released = false, stealing = false, releaseOnStart = false, firstBlock = true;
    int noteNumber = 60, pendingNote = 60, stealCountdown = 0, stealLength = 144;
    float velocity = 1.0f, pendingVelocity = 1.0f, pendingFrom = 60.0f, randomValue = 0.0f;
    float targetNote = 60.0f, currentNote = 60.0f;

    std::array<double, 2> previousInc {};
    std::array<float, 2> previousLevel {}, framePosition {};
    double previousSubInc = 0.0;
    float previousSubLevel = 0, previousNoiseLevel = 0, previousG = 0.1f, previousAmpMod = 1.0f;
};

//==================================================================================================
/** 12-voice polyphonic engine plus the global chain:

        voices -> Thermion (tube + tape, 1x/4x/8x) -> chorus / width -> master -> soft limiter

    process() never locks, allocates or calls the OS. Everything is sized in prepare().
    Control-rate work (envelopes as mod sources, LFOs, matrix, mip selection) runs every 16
    samples; anything audible inside a sub-block (pitch, gains, cutoff) is ramped per sample.
*/
class SynthEngine
{
public:
    static constexpr int kMaxVoices = 12;
    static constexpr int kSubBlock = Voice::kMaxBlock;

    void prepare (double sr)
    {
        sampleRate = sr;
        limitNorm = std::max (0.5 * sr, sr - 18000.0) / sr;
        WavetableOsc::prepareShared();

        for (int i = 0; i < kMaxVoices; ++i)
            voices[static_cast<size_t> (i)].prepare (sr, 0x1234567u + 7919u * static_cast<uint32_t> (i));

        for (auto& s : smoothers)
            s.prepare (sr, 0.03);
        smoothers[smBend].prepare (sr, 0.01);
        applySmootherTargets (true);

        master.prepare (sr);
        master.snapTo (dbToGain (params.masterDb));

        thermion.setParameters (params.thermionOn, params.thDriveDb, params.thTape, params.thBias, params.thMix,
                                params.thOversampling, params.thFilter);
        thermion.prepare (sr, params.thOversampling, params.thFilter);
        chorus.setParameters (params.chorusMix, params.chorusRate, params.chorusDepth, params.width);
        chorus.prepare (sr);
        limiter.prepare (sr);

        globalLfoPhase[0] = globalLfoPhase[1] = 0.0;
        bend = modWheel = aftertouch = 0.0f;
        sustainPedal = false;
        lastNote = -1.0f;
        heldCount = 0;
        activeVoiceMode = params.voiceMode;
        prepared = true;
    }

    void reset() noexcept
    {
        for (auto& v : voices) v.kill();
        thermion.reset();
        chorus.reset();
        limiter.reset();
    }

    void setTables (const Wavetable* a, const Wavetable* b) noexcept
    {
        tables[0] = a;
        tables[1] = b;
    }

    /** Real-time safe; non-finite values are replaced by the defaults. */
    void setParameters (const EngineParams& p) noexcept
    {
        params = p;
        sanitise();
    }

    const EngineParams& getParameters() const noexcept { return params; }

    void process (float* L, float* R, int n, const MidiEvent* events, int numEvents, const Transport& transport) noexcept
    {
        ScopedFlushDenormals noDenormals;

        std::fill (L, L + n, 0.0f);
        std::fill (R, R + n, 0.0f);
        if (! prepared || n <= 0)
            return;

        applySmootherTargets (false);
        currentTransport = transport;

        if (params.voiceMode != activeVoiceMode)
        {
            // switching Poly <-> Mono / Legato: release what sounds, forget the held-note stack
            activeVoiceMode = params.voiceMode;
            heldCount = 0;
            for (auto& v : voices)
                if (v.isActive())
                    v.release();
        }
        transportPpq = transport.ppq;

        thermion.setParameters (params.thermionOn, params.thDriveDb, params.thTape, params.thBias, params.thMix,
                                params.thOversampling, params.thFilter);
        chorus.setParameters (params.chorusMix, params.chorusRate, params.chorusDepth, params.width);
        master.setTarget (dbToGain (params.masterDb));

        int position = 0, e = 0;
        while (position < n)
        {
            while (e < numEvents && events[e].sampleOffset <= position)
                handleEvent (events[e++]);

            const int end = e < numEvents ? std::min (n, std::max (position + 1, events[e].sampleOffset)) : n;
            renderVoices (L + position, R + position, end - position);
            position = end;
        }
        while (e < numEvents)
            handleEvent (events[e++]);

        thermion.process (L, R, n);
        chorus.process (L, R, n);

        for (int i = 0; i < n; ++i)
        {
            const float g = master.next();
            L[i] *= g;
            R[i] *= g;
        }

        faults += limiter.process (L, R, n);

        for (int i = 0; i < n; ++i)
            scope.push (0.5f * (L[i] + R[i]));

        publishUiState();
    }

    // --- host / UI information ---------------------------------------------------------------
    int   getLatencySamples() const noexcept { return thermion.getLatencySamples(); }
    float getModOffset (int dest) const noexcept { return uiMods[static_cast<size_t> (dest)].load (std::memory_order_relaxed); }
    float getLiveFramePosition (int o) const noexcept { return uiFrame[static_cast<size_t> (o)].load (std::memory_order_relaxed); }
    int   getActiveVoiceCount() const noexcept { return uiActiveVoices.load (std::memory_order_relaxed); }
    float getLimiterGain() const noexcept { return uiLimiterGain.load (std::memory_order_relaxed); }
    const ScopeBuffer& getScope() const noexcept { return scope; }
    long  getFaultCount() const noexcept { return faults; }
    /** Note of the most recently started active voice, -1 if silent (audio thread / tests). */
    int   getSoundingNote() const noexcept
    {
        const Voice* newest = nullptr;
        for (const auto& v : voices)
            if (v.isActive() && (newest == nullptr || v.age > newest->age))
                newest = &v;
        return newest != nullptr ? newest->getNote() : -1;
    }
    bool  isThermionWetActive() const noexcept { return thermion.isWetActive(); }

private:
    void sanitise() noexcept
    {
        static const EngineParams defaults;
        auto fix = [] (float& v, float d) { if (! std::isfinite (v)) v = d; };

        for (size_t o = 0; o < 2; ++o)
        {
            auto& s = params.osc[o];
            const auto& d = defaults.osc[o];
            fix (s.position, d.position);  fix (s.fine, d.fine);    fix (s.warpAmount, d.warpAmount);
            fix (s.detune, d.detune);      fix (s.width, d.width);  fix (s.level, d.level);  fix (s.pan, d.pan);
            s.unison = clampTo (s.unison, 1, WavetableOsc::kMaxUnison);
            s.warpMode = clampTo (s.warpMode, 0, static_cast<int> (WarpMode::count) - 1);
        }

        fix (params.subLevel, defaults.subLevel);      fix (params.noiseLevel, defaults.noiseLevel);
        fix (params.noiseToneHz, defaults.noiseToneHz);
        fix (params.cutoffHz, defaults.cutoffHz);      fix (params.resonance, defaults.resonance);
        fix (params.filterDrive, defaults.filterDrive); fix (params.keytrack, defaults.keytrack);
        fix (params.filterEnv, defaults.filterEnv);
        fix (params.ampA, defaults.ampA); fix (params.ampD, defaults.ampD); fix (params.ampS, defaults.ampS); fix (params.ampR, defaults.ampR);
        fix (params.modA, defaults.modA); fix (params.modD, defaults.modD); fix (params.modS, defaults.modS); fix (params.modR, defaults.modR);
        fix (params.velocity, defaults.velocity);      fix (params.glide, defaults.glide);
        fix (params.masterDb, defaults.masterDb);
        fix (params.thDriveDb, defaults.thDriveDb);    fix (params.thTape, defaults.thTape);
        fix (params.thBias, defaults.thBias);          fix (params.thMix, defaults.thMix);
        fix (params.chorusMix, defaults.chorusMix);    fix (params.chorusRate, defaults.chorusRate);
        fix (params.chorusDepth, defaults.chorusDepth); fix (params.width, defaults.width);

        for (auto& l : params.lfo)
        {
            if (! std::isfinite (l.rateHz)) l.rateHz = 1.0f;
            l.shape = clampTo (l.shape, 0, static_cast<int> (LfoShape::count) - 1);
            l.division = clampTo (l.division, 0, kNumDivisions - 1);
        }
        for (auto& s : params.slots)
            if (! std::isfinite (s.amount)) s.amount = 0.0f;

        params.filterType = clampTo (params.filterType, 0, static_cast<int> (FilterType::count) - 1);
        params.voices = clampTo (params.voices, 1, kMaxVoices);
        params.bendRange = clampTo (params.bendRange, 0, 24);
        params.voiceMode = clampTo (params.voiceMode, 0, static_cast<int> (VoiceMode::count) - 1);
    }

    void applySmootherTargets (bool snap) noexcept
    {
        const auto& p = params;
        float t[smCount] {};
        for (int o = 0; o < 2; ++o)
        {
            const auto& s = p.osc[static_cast<size_t> (o)];
            const int b = o == 0 ? smAPos : smBPos;
            t[b] = s.position; t[b + 1] = s.warpAmount; t[b + 2] = s.detune;
            t[b + 3] = s.width; t[b + 4] = s.level;     t[b + 5] = s.pan;
        }
        t[smSubLevel] = p.subLevel;   t[smNoiseLevel] = p.noiseLevel;  t[smNoiseTone] = p.noiseToneHz;
        t[smCutoff] = cutoffToNorm (p.cutoffHz);    t[smResonance] = p.resonance;  t[smDrive] = p.filterDrive;
        t[smKeytrack] = p.keytrack;   t[smFilterEnv] = p.filterEnv;
        t[smAmpSustain] = p.ampS;     t[smModSustain] = p.modS;
        for (int i = 0; i < kNumModSlots; ++i)
            t[smSlot0 + i] = p.slots[static_cast<size_t> (i)].amount;
        t[smBend] = bend;  t[smModWheel] = modWheel;  t[smAftertouch] = aftertouch;

        for (int i = 0; i < smCount; ++i)
        {
            if (snap) smoothers[static_cast<size_t> (i)].snapTo (t[i]);
            else      smoothers[static_cast<size_t> (i)].setTarget (t[i]);
        }
    }

    void handleEvent (const MidiEvent& ev) noexcept
    {
        switch (ev.type)
        {
            case MidiEvent::noteOn:
                if (ev.value > 0.0f) noteOn (ev.number, ev.value);
                else                 noteOff (ev.number);
                break;
            case MidiEvent::noteOff:
                noteOff (ev.number);
                break;
            case MidiEvent::controller:
                if (ev.number == 1)
                {
                    modWheel = ev.value;
                    smoothers[smModWheel].setTarget (modWheel);
                }
                else if (ev.number == 64)
                {
                    const bool down = ev.value >= 0.5f;
                    if (sustainPedal && ! down)
                        for (auto& v : voices)
                            if (v.isActive() && v.sustained)
                                v.release();
                    sustainPedal = down;
                }
                else if (ev.number == 120 || ev.number == 123)
                {
                    allNotesOff (ev.number == 120);
                }
                break;
            case MidiEvent::pitchBend:
                bend = clampTo (ev.value, -1.0f, 1.0f);
                smoothers[smBend].setTarget (bend);
                break;
            case MidiEvent::channelPressure:
                aftertouch = clampTo (ev.value, 0.0f, 1.0f);
                smoothers[smAftertouch].setTarget (aftertouch);
                break;
            case MidiEvent::allNotesOff:
                allNotesOff (false);
                break;
        }
    }

    void allNotesOff (bool hard) noexcept
    {
        sustainPedal = false;
        heldCount = 0;
        for (auto& v : voices)
        {
            if (hard) v.kill();
            else if (v.isActive()) v.release();
        }
    }

    bool isMonophonic() const noexcept { return activeVoiceMode != static_cast<int> (VoiceMode::poly); }

    // --- mono / legato --------------------------------------------------------------------------
    void pushHeld (int note, float velocity) noexcept
    {
        removeHeld (note);
        if (heldCount == kHeldMax) // drop the oldest
        {
            std::move (heldNotes.begin() + 1, heldNotes.end(), heldNotes.begin());
            std::move (heldVelocities.begin() + 1, heldVelocities.end(), heldVelocities.begin());
            --heldCount;
        }
        heldNotes[static_cast<size_t> (heldCount)] = note;
        heldVelocities[static_cast<size_t> (heldCount)] = velocity;
        ++heldCount;
    }

    void removeHeld (int note) noexcept
    {
        for (int i = 0; i < heldCount; ++i)
            if (heldNotes[static_cast<size_t> (i)] == note)
            {
                for (int j = i; j + 1 < heldCount; ++j)
                {
                    heldNotes[static_cast<size_t> (j)] = heldNotes[static_cast<size_t> (j + 1)];
                    heldVelocities[static_cast<size_t> (j)] = heldVelocities[static_cast<size_t> (j + 1)];
                }
                --heldCount;
                return;
            }
    }

    void monoNoteOn (int note, float velocity) noexcept
    {
        const bool legato = activeVoiceMode == static_cast<int> (VoiceMode::legato);
        const bool overlapping = heldCount > 0;
        pushHeld (note, velocity);
        ++ageCounter;

        auto& v = voices[0];
        const bool glide = params.glide > 0.0f;

        if (v.isActive())
        {
            // legato retriggers only when no other key was held; mono always retriggers
            v.moveTo (note, velocity, ! (legato && overlapping) || v.isReleased(), glide);
        }
        else
        {
            const float from = (glide && lastNote >= 0.0f) ? lastNote : static_cast<float> (note);
            v.start (note, velocity, from, makeContext());
        }
        v.age = ageCounter;
        lastNote = static_cast<float> (note);
    }

    void monoNoteOff (int note) noexcept
    {
        removeHeld (note);
        auto& v = voices[0];
        if (! v.isActive() || v.getNote() != note || v.isReleased())
            return;

        if (heldCount > 0) // fall back to the most recent key that is still down
        {
            const auto top = static_cast<size_t> (heldCount - 1);
            v.moveTo (heldNotes[top], heldVelocities[top], activeVoiceMode == static_cast<int> (VoiceMode::mono),
                      params.glide > 0.0f);
            lastNote = static_cast<float> (heldNotes[top]);
        }
        else if (sustainPedal)
        {
            v.sustained = true;
        }
        else
        {
            v.release();
        }
    }

    void noteOn (int note, float velocity) noexcept
    {
        if (isMonophonic())
        {
            monoNoteOn (note, velocity);
            return;
        }

        const float from = (params.glide > 0.0f && lastNote >= 0.0f) ? lastNote : static_cast<float> (note);
        lastNote = static_cast<float> (note);
        ++ageCounter;

        const VoiceContext c = makeContext();
        const int count = params.voices;

        // 1. same key still sounding in one of the allowed voices: retrigger in place (no click)
        for (int i = 0; i < count; ++i)
        {
            auto& v = voices[static_cast<size_t> (i)];
            if (v.isActive() && ! v.isStealing() && v.getNote() == note)
            {
                v.retrigger (velocity);
                v.age = ageCounter;
                return;
            }
        }

        // 2. a free voice
        for (int i = 0; i < count; ++i)
        {
            auto& v = voices[static_cast<size_t> (i)];
            if (! v.isActive())
            {
                v.start (note, velocity, from, c);
                v.age = ageCounter;
                return;
            }
        }

        // 3. steal: the quietest released voice, otherwise the oldest one
        int victim = -1;
        float quietest = 1.0e9f;
        for (int i = 0; i < count; ++i)
        {
            const auto& v = voices[static_cast<size_t> (i)];
            if (v.isReleased() && ! v.isStealing() && v.getLevel() < quietest)
            {
                quietest = v.getLevel();
                victim = i;
            }
        }
        if (victim < 0)
        {
            uint64_t oldest = ~uint64_t (0);
            for (int i = 0; i < count; ++i)
                if (voices[static_cast<size_t> (i)].age < oldest)
                {
                    oldest = voices[static_cast<size_t> (i)].age;
                    victim = i;
                }
        }

        auto& v = voices[static_cast<size_t> (victim)];
        v.steal (note, velocity, from);
        v.age = ageCounter;
    }

    void noteOff (int note) noexcept
    {
        if (isMonophonic())
        {
            monoNoteOff (note);
            return;
        }

        for (auto& v : voices)
        {
            if (v.isActive() && v.getNote() == note && ! v.isReleased())
            {
                if (sustainPedal) v.sustained = true;
                else              v.release();
            }
        }
    }

    VoiceContext makeContext() noexcept
    {
        VoiceContext c;
        c.params = &params;
        c.tables[0] = tables[0];
        c.tables[1] = tables[1];
        for (int i = 0; i < smCount; ++i)
            c.sm[static_cast<size_t> (i)] = smoothers[static_cast<size_t> (i)].value();
        c.slots = params.slots;
        for (int i = 0; i < kNumModSlots; ++i)
            c.slots[static_cast<size_t> (i)].amount = c.sm[static_cast<size_t> (smSlot0 + i)];
        c.sampleRate = sampleRate;
        c.limitNorm = limitNorm;
        c.bpm = currentTransport.bpm > 0.0 ? currentTransport.bpm : 120.0;
        c.ppq = transportPpq;
        c.playing = currentTransport.playing;
        c.globalLfoPhase = globalLfoPhase;
        return c;
    }

    void renderVoices (float* L, float* R, int n) noexcept
    {
        for (int start = 0; start < n; start += kSubBlock)
        {
            const int m = std::min (kSubBlock, n - start);

            for (auto& s : smoothers)
                s.advance (m);

            VoiceContext c = makeContext();
            c.glideCoefficient = params.glide > 0.0f
                ? 1.0f - std::exp (-static_cast<float> (m) / (params.glide * static_cast<float> (sampleRate) * 0.25f))
                : 1.0f;

            for (auto& v : voices)
                v.render (L + start, R + start, m, c);

            const double beatsPerSample = c.bpm / 60.0 / sampleRate;
            for (int l = 0; l < 2; ++l)
            {
                const auto& s = params.lfo[static_cast<size_t> (l)];
                const double hz = s.sync ? c.bpm / 60.0 / kDivisionBeats[s.division] : static_cast<double> (s.rateHz);
                globalLfoPhase[l] += hz * m / sampleRate;
                globalLfoPhase[l] -= std::floor (globalLfoPhase[l]);
                if (s.sync && c.playing)
                    globalLfoPhase[l] = (transportPpq / kDivisionBeats[s.division]) - std::floor (transportPpq / kDivisionBeats[s.division]);
            }
            transportPpq += beatsPerSample * m;
        }
    }

    void publishUiState() noexcept
    {
        const Voice* newest = nullptr;
        int active = 0;
        for (const auto& v : voices)
        {
            if (! v.isActive()) continue;
            ++active;
            if (newest == nullptr || v.age > newest->age)
                newest = &v;
        }

        uiActiveVoices.store (active, std::memory_order_relaxed);
        uiLimiterGain.store (limiter.getGain(), std::memory_order_relaxed);

        for (int d = 0; d < dstCount; ++d)
            uiMods[static_cast<size_t> (d)].store (newest != nullptr ? newest->getMods()[static_cast<size_t> (d)] : 0.0f,
                                                   std::memory_order_relaxed);
        for (int o = 0; o < 2; ++o)
            uiFrame[static_cast<size_t> (o)].store (newest != nullptr ? newest->getFramePosition (o)
                                                                      : params.osc[static_cast<size_t> (o)].position,
                                                    std::memory_order_relaxed);
    }

    EngineParams params;
    std::array<Voice, kMaxVoices> voices;
    std::array<LinearSmoother, smCount> smoothers;
    LinearSmoother master;
    const Wavetable* tables[2] = { nullptr, nullptr };

    ThermionStage thermion;
    StereoChorus chorus;
    SoftLimiter limiter;
    ScopeBuffer scope;

    double sampleRate = 48000.0, limitNorm = 0.5;
    double globalLfoPhase[2] = { 0.0, 0.0 };
    double transportPpq = 0.0;
    Transport currentTransport;
    float bend = 0, modWheel = 0, aftertouch = 0, lastNote = -1.0f;
    bool sustainPedal = false, prepared = false;
    uint64_t ageCounter = 0;

    static constexpr int kHeldMax = 16;
    std::array<int, kHeldMax> heldNotes {};
    std::array<float, kHeldMax> heldVelocities {};
    int heldCount = 0, activeVoiceMode = 0;
    long faults = 0;

    std::array<std::atomic<float>, dstCount> uiMods {};
    std::array<std::atomic<float>, 2> uiFrame {};
    std::atomic<int> uiActiveVoices { 0 };
    std::atomic<float> uiLimiterGain { 1.0f };
};

} // namespace anode::dsp
