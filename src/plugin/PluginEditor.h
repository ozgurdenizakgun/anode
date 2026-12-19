#pragma once

#include "PluginProcessor.h"
#include "ui/Panels.h"

namespace anode
{

class AnodeEditor final : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer
{
public:
    explicit AnodeEditor (AnodeAudioProcessor&);
    ~AnodeEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int x, int y) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void loadInto (int osc, const juce::File&);
    void chooseFile (int osc);
    int oscAt (int x, int y) const;
    void refreshPresetBox();

    AnodeAudioProcessor& synth;
    ui::AnodeLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };

    juce::ComboBox presetBox;
    juce::TextButton previous { "<" }, next { ">" };
    ui::Knob glide, voices, master;
    ui::Choice voiceMode;
    ui::BendRangeBox bendRange;
    ui::ScopeView scope;

    ui::OscPanel oscA, oscB;
    ui::SubNoisePanel subNoise;
    ui::FilterPanel filter;
    ui::EnvelopePanel envelopes;
    ui::LfoPanel lfos;
    ui::MatrixPanel matrix;
    ui::ThermionPanel thermion;
    ui::FxPanel fx;

    std::unique_ptr<juce::FileChooser> chooser;
    int dragTarget = -1;
    juce::String statusMessage;
    int statusTicks = 0, shownStatusVersion = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnodeEditor)
};

} // namespace anode
