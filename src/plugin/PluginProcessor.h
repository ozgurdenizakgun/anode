#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <mutex>

#if defined (__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Wfloat-equal" // exact compares are deliberate (coefficient caches)
#endif
#include "SynthEngine.h"
#include "WavetableCache.h"
#if defined (__clang__)
 #pragma clang diagnostic pop
#endif

namespace anode
{

// X-macro: one line per host parameter. The order defines the Pid enum; the string is the
// stable parameter ID stored in projects (never rename one).
#define ANODE_PARAMS(X)                                                                         \
    X (aOn, "a_on") X (aTable, "a_table") X (aPos, "a_pos") X (aOct, "a_oct") X (aSemi, "a_semi") \
    X (aFine, "a_fine") X (aWarp, "a_warp") X (aWarpAmt, "a_warpamt") X (aUni, "a_uni")          \
    X (aDetune, "a_detune") X (aWidth, "a_width") X (aLevel, "a_level") X (aPan, "a_pan")         \
    X (bOn, "b_on") X (bTable, "b_table") X (bPos, "b_pos") X (bOct, "b_oct") X (bSemi, "b_semi") \
    X (bFine, "b_fine") X (bWarp, "b_warp") X (bWarpAmt, "b_warpamt") X (bUni, "b_uni")          \
    X (bDetune, "b_detune") X (bWidth, "b_width") X (bLevel, "b_level") X (bPan, "b_pan")         \
    X (subOn, "sub_on") X (subOct, "sub_oct") X (subShape, "sub_shape") X (subLevel, "sub_level") \
    X (noiseOn, "noise_on") X (noiseType, "noise_type") X (noiseTone, "noise_tone")              \
    X (noiseLevel, "noise_level")                                                                 \
    X (fltOn, "flt_on") X (fltType, "flt_type") X (fltCutoff, "flt_cutoff") X (fltRes, "flt_res") \
    X (fltDrive, "flt_drive") X (fltKey, "flt_key") X (fltEnv, "flt_env")                        \
    X (ampA, "amp_a") X (ampD, "amp_d") X (ampS, "amp_s") X (ampR, "amp_r") X (ampVel, "amp_vel") \
    X (modA, "menv_a") X (modD, "menv_d") X (modS, "menv_s") X (modR, "menv_r")                  \
    X (l1Shape, "lfo1_shape") X (l1Sync, "lfo1_sync") X (l1Rate, "lfo1_rate")                    \
    X (l1Div, "lfo1_div") X (l1Retrig, "lfo1_retrig")                                             \
    X (l2Shape, "lfo2_shape") X (l2Sync, "lfo2_sync") X (l2Rate, "lfo2_rate")                    \
    X (l2Div, "lfo2_div") X (l2Retrig, "lfo2_retrig")                                             \
    X (m1Src, "m1_src") X (m1Dst, "m1_dst") X (m1Amt, "m1_amt")                                  \
    X (m2Src, "m2_src") X (m2Dst, "m2_dst") X (m2Amt, "m2_amt")                                  \
    X (m3Src, "m3_src") X (m3Dst, "m3_dst") X (m3Amt, "m3_amt")                                  \
    X (m4Src, "m4_src") X (m4Dst, "m4_dst") X (m4Amt, "m4_amt")                                  \
    X (m5Src, "m5_src") X (m5Dst, "m5_dst") X (m5Amt, "m5_amt")                                  \
    X (m6Src, "m6_src") X (m6Dst, "m6_dst") X (m6Amt, "m6_amt")                                  \
    X (thOn, "th_on") X (thDrive, "th_drive") X (thTape, "th_tape") X (thBias, "th_bias")         \
    X (thMix, "th_mix") X (thOs, "th_os") X (thOsFilter, "th_osfilter")                          \
    X (chMix, "ch_mix") X (chRate, "ch_rate") X (chDepth, "ch_depth") X (width, "width")         \
    X (glide, "glide") X (bend, "bend_range") X (voices, "voices") X (master, "master")         \
    /* v1.1 (appended: IDs above are unchanged, projects saved by v1 load with the default) */  \
    X (voiceMode, "voice_mode")

enum class Pid : int
{
   #define ANODE_ENUM(name, id) name,
    ANODE_PARAMS (ANODE_ENUM)
   #undef ANODE_ENUM
    count
};

inline constexpr const char* kParamIds[] = {
   #define ANODE_STR(name, id) id,
    ANODE_PARAMS (ANODE_STR)
   #undef ANODE_STR
};

inline constexpr int kNumParams = static_cast<int> (Pid::count);
inline constexpr int kUserTableIndex = dsp::WavetableBuilder::kNumBuiltins; // last choice: "User WAV"

//==================================================================================================
class AnodeAudioProcessor final : public juce::AudioProcessor,
                                  private juce::Timer
{
public:
    AnodeAudioProcessor();
    ~AnodeAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Anode"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Preset files (.anodepreset): the complete state, user wavetables included, as XML text.
        Message thread. Loading fades like a program change; a file that is not an Anode preset
        changes nothing and returns the reason. */
    juce::Result savePresetFile (const juce::File& file);
    juce::Result loadPresetFile (const juce::File& file);
    static constexpr const char* kPresetExtension = ".anodepreset";

    /** Editor width in pixels, saved with the project (the height follows from the aspect ratio). */
    int getEditorWidth() const noexcept { return editorWidth.load(); }
    void setEditorWidth (int width) noexcept { editorWidth.store (width); }

    //----------------------------------------------------------------------------------------------
    juce::AudioProcessorValueTreeState apvts;

    juce::RangedAudioParameter* param (Pid id) const noexcept { return params[static_cast<size_t> (id)]; }
    float plain (Pid id) const noexcept { return raw[static_cast<size_t> (id)]->load (std::memory_order_relaxed); }

    /** Current parameters as engine settings (also used by plugin_tests to check ParamSpec.h). */
    void readParameters (dsp::EngineParams& p) const noexcept;

    const dsp::SynthEngine& getEngine() const noexcept { return *engine; }

    /** Message thread, returns at once. A background thread reads the .wav/.aif (frames of 2048
        samples, up to 64, or one cycle of any length resampled to 2048) and builds its mipmaps;
        the result is handed to the audio thread with one atomic pointer store and the table
        parameter is switched to "User WAV" on the message thread. */
    void requestWavetableFile (int osc, const juce::File& file);

    /** Message thread: the last import message and a counter that changes with it. */
    juce::String getImportStatus() const { return importStatus; }
    int getImportStatusVersion() const noexcept { return importStatusVersion; }
    bool isImportRunning() const noexcept { return importsPending.load() > 0; }

    /** Blocks until queued imports are finished and applied (message thread; tests and tools). */
    void waitForImports();

    /** 64 frames x kDisplayPoints, for the 3D table view (message thread). */
    static constexpr int kDisplayPoints = 128;
    const std::vector<float>& getDisplayFrames (int osc) const { return display[static_cast<size_t> (osc)]; }
    int getDisplayVersion (int osc) const { return displayVersion[static_cast<size_t> (osc)]; }
    juce::String getTableName (int osc) const { return tableNames[static_cast<size_t> (osc)]; }

    /** Message thread: refreshes the display data when a table selection changed. */
    void updateDisplayIfNeeded (bool force = false);

private:
    struct ImportResult
    {
        int osc = 0;
        bool ok = false;
        juce::String message, name;
        std::vector<float> frames;
        int frameCount = 0;
        std::shared_ptr<const dsp::Wavetable> table;
    };

    void timerCallback() override;
    juce::ValueTree createStateTree();
    void applyStateTree (juce::ValueTree state);
    int selectedTable (int osc) const noexcept;
    void ensureSelectedTablesBuilt();
    void installUserTable (int osc, std::shared_ptr<const dsp::Wavetable> table);
    void applyFinishedImports();
    static ImportResult importFile (int osc, const juce::File& file);
    static std::shared_ptr<const dsp::Wavetable> makeUserTable (const std::vector<float>& frames, int count, const juce::String& name);
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::unique_ptr<dsp::SynthEngine> engine = std::make_unique<dsp::SynthEngine>();
    std::array<juce::RangedAudioParameter*, kNumParams> params {};
    std::array<std::atomic<float>*, kNumParams> raw {};

    dsp::EngineParams engineParams;
    static constexpr int kMaxEvents = 1024;
    std::array<dsp::MidiEvent, kMaxEvents> events {};

    // wavetables: built-ins come from one process-wide cache, user tables are owned here
    juce::SharedResourcePointer<dsp::WavetableCache> tableCache;
    std::array<std::shared_ptr<const dsp::Wavetable>, 2> userTables;        // message thread
    std::array<std::atomic<const dsp::Wavetable*>, 2> userTablePtr {};      // read by the audio thread
    std::array<const dsp::Wavetable*, 2> lastBuiltin { nullptr, nullptr };  // audio thread
    std::array<const dsp::Wavetable*, 2> blockTables { nullptr, nullptr };  // audio thread: last block's

    // Program changes are declicked on the audio thread: setCurrentProgram() counts begin / end
    // around writing the parameters; the next block renders a 5 ms fade-out with the previous
    // block's parameters, switches at zero gain and fades the new preset in over 5 ms.
    std::atomic<uint32_t> programChangeBegin { 0 }, programChangeEnd { 0 };
    uint32_t seenProgramChange = 0;   // audio thread
    bool switchPending = false;       // audio thread: faded out, waiting for the change to finish
    int fadeInLeft = 0, switchFadeLength = 240;
    double currentRate = 48000.0;
    void renderSegment (float* l, float* r, int start, int length, int firstEvent, int lastEvent, dsp::Transport transport) noexcept;
    struct Retired { std::shared_ptr<const dsp::Wavetable> table; juce::uint32 since = 0; };
    std::vector<Retired> retired;                                            // message thread

    juce::ThreadPool importPool { 1 };
    std::mutex importMutex;                  // never taken by the audio thread
    std::vector<ImportResult> importsDone;
    std::atomic<int> importsPending { 0 };
    juce::String importStatus;
    int importStatusVersion = 0;

    // user table data for the project state and the display (message thread)
    std::array<std::vector<float>, 2> userFrames;
    std::array<int, 2> userFrameCount { 0, 0 }, userVersion { 0, 0 };
    std::array<juce::String, 2> userNames, tableNames;
    std::array<std::vector<float>, 2> display;
    std::array<int, 2> displayVersion { 0, 0 }, displayedIndex { -1, -1 }, displayedUserVersion { -1, -1 };

    int currentProgram = 0;
    std::atomic<int> editorWidth { 0 }; // 0: default size

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnodeAudioProcessor)
};

} // namespace anode
