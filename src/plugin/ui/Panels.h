#pragma once

#include "../PluginProcessor.h"
#include "AnodeLookAndFeel.h"

namespace anode::ui
{

using APVTS = juce::AudioProcessorValueTreeState;

//==================================================================================================
/** Rotary knob bound to a parameter, with a label and an optional live modulation ring. */
class Knob : public juce::Component
{
public:
    Knob (AnodeAudioProcessor&, Pid, juce::String label, int modDest = -1, juce::Colour accent = Colours::accent, bool bipolar = false);

    void resized() override;
    void paint (juce::Graphics&) override;
    void parentHierarchyChanged() override;

    /** Called at ~30 Hz: recomputes the modulation ring from the matrix and the engine. */
    void updateModulation();

    juce::Slider slider;

private:
    AnodeAudioProcessor& processor;
    Pid pid;
    int modDest;
    juce::String label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
    float lastLo = -1, lastHi = -1, lastLive = -1;
};

class Choice : public juce::ComboBox
{
public:
    Choice (AnodeAudioProcessor&, Pid);
private:
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

/** Pitch-bend range selector (+-1, 2, 3, 5, 7, 12, 24 semitones) on the existing integer
    "bend_range" parameter, so v1 projects keep whatever range they stored. */
class BendRangeBox : public juce::ComboBox
{
public:
    explicit BendRangeBox (AnodeAudioProcessor&);
private:
    void show (float semitones);
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

class Toggle : public juce::ToggleButton
{
public:
    Toggle (AnodeAudioProcessor&, Pid, juce::String text, juce::Colour accent = Colours::accent);
private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

//==================================================================================================
/** Base panel: rounded background and a title strip. */
class Panel : public juce::Component
{
public:
    Panel (juce::String title, juce::Colour accent = Colours::accent);
    void paint (juce::Graphics&) override;
    virtual void refresh() {}

protected:
    static constexpr int kTitle = 24;
    juce::String title;
    juce::Colour accent;
    int titleIndent = 10;
};

//==================================================================================================
/** Perspective stack of the 64 frames; the live (modulated) frame is highlighted. */
class WavetableView : public juce::Component
{
public:
    WavetableView (AnodeAudioProcessor&, int osc);
    void paint (juce::Graphics&) override;
    void refresh();

private:
    AnodeAudioProcessor& processor;
    int osc;
    int seenVersion = -1;
    float livePosition = -1.0f;
    bool enabled = true;
};

class ScopeView : public juce::Component
{
public:
    explicit ScopeView (AnodeAudioProcessor&);
    void paint (juce::Graphics&) override;
    void refresh() { repaint(); }

private:
    AnodeAudioProcessor& processor;
    std::array<float, 2048> samples {};
};

class EnvelopeView : public juce::Component
{
public:
    EnvelopeView (AnodeAudioProcessor&, Pid attack, juce::Colour);
    void paint (juce::Graphics&) override;
    void refresh();

private:
    AnodeAudioProcessor& processor;
    Pid attack;
    juce::Colour colour;
    std::array<float, 4> cached { -1, -1, -1, -1 };
};

class LfoView : public juce::Component
{
public:
    LfoView (AnodeAudioProcessor&, Pid shape);
    void paint (juce::Graphics&) override;
    void refresh();

private:
    AnodeAudioProcessor& processor;
    Pid shape;
    int cached = -1;
};

class FilterView : public juce::Component
{
public:
    explicit FilterView (AnodeAudioProcessor&);
    void paint (juce::Graphics&) override;
    void refresh();

private:
    AnodeAudioProcessor& processor;
    std::array<float, 4> cached { -1, -1, -1, -1 };
    float liveCutoff = -1.0f;
};

//==================================================================================================
class OscPanel : public Panel
{
public:
    OscPanel (AnodeAudioProcessor&, int osc);
    void resized() override;
    void refresh() override;

    std::function<void (int osc)> onLoadRequest;

private:
    int osc;
    Toggle on;
    Choice table, warp;
    juce::TextButton load { "LOAD" };
    WavetableView view;
    Knob pos, warpAmt, unison, detune, width, octave, semi, fine, level, pan;
};

class SubNoisePanel : public Panel
{
public:
    explicit SubNoisePanel (AnodeAudioProcessor&);
    void resized() override;
    void refresh() override;

private:
    Toggle subOn, noiseOn;
    Choice subOct, subShape, noiseType;
    Knob subLevel, noiseTone, noiseLevel;
};

class FilterPanel : public Panel
{
public:
    explicit FilterPanel (AnodeAudioProcessor&);
    void resized() override;
    void refresh() override;

private:
    Toggle on;
    Choice type;
    FilterView view;
    Knob cutoff, resonance, drive, keytrack, envelope;
};

class EnvelopePanel : public Panel
{
public:
    explicit EnvelopePanel (AnodeAudioProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh() override;

private:
    EnvelopeView ampView, modView;
    Knob ampA, ampD, ampS, ampR, velocity, modA, modD, modS, modR;
};

class LfoPanel : public Panel
{
public:
    explicit LfoPanel (AnodeAudioProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh() override;

private:
    struct Unit
    {
        Unit (AnodeAudioProcessor&, int index);
        Choice shape, division;
        Toggle sync, retrig;
        LfoView view;
        Knob rate;
    };
    Unit lfo1, lfo2;
};

class MatrixPanel : public Panel
{
public:
    explicit MatrixPanel (AnodeAudioProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Row
    {
        Row (AnodeAudioProcessor&, int slot);
        Choice source, dest;
        juce::Slider amount;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };
    std::vector<std::unique_ptr<Row>> rows;
};

class ThermionPanel : public Panel
{
public:
    explicit ThermionPanel (AnodeAudioProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh() override;

private:
    AnodeAudioProcessor& processor;
    Toggle on;
    Knob drive, tape, bias, mix;
    Choice oversampling, filter;
    int shownLatency = -1;
};

class FxPanel : public Panel
{
public:
    explicit FxPanel (AnodeAudioProcessor&);
    void resized() override;

private:
    Knob mix, rate, depth, width;
};

} // namespace anode::ui
