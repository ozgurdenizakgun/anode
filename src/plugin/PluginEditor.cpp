#include "PluginEditor.h"
#include "Presets.h"

#include <algorithm>

namespace anode
{

using namespace ui;

AnodeEditor::AnodeEditor (AnodeAudioProcessor& p)
    : AudioProcessorEditor (p),
      synth (p),
      glide (p, Pid::glide, "Glide"),
      voices (p, Pid::voices, "Voices"),
      master (p, Pid::master, "Master"),
      voiceMode (p, Pid::voiceMode),
      bendRange (p),
      scope (p),
      oscA (p, 0), oscB (p, 1),
      subNoise (p), filter (p), envelopes (p), lfos (p), matrix (p), thermion (p), fx (p)
{
    setLookAndFeel (&lookAndFeel);

    parts = { &presetBox, &previous, &next, &fileButton, &glide, &voiceMode, &bendRange, &voices, &master, &scope,
                                                                         &oscA, &oscB, &subNoise, &filter, &envelopes, &lfos, &matrix, &thermion, &fx };
    for (auto* c : parts)
        addAndMakeVisible (c);

    // One sub-menu per category; item ids stay program number + 1.
    {
        const auto& presets = factoryPresets();
        auto* root = presetBox.getRootMenu();
        for (int c = 0; c < kNumPresetCategories; ++c)
        {
            juce::PopupMenu sub;
            int count = 0;
            for (int i : presetBrowseOrder())
                if (presetCategoryIndex (presets[static_cast<size_t> (i)]) == c)
                {
                    sub.addItem (i + 1, presets[static_cast<size_t> (i)].name);
                    ++count;
                }
            if (count == 1 && c == 0)
                root->addItem (presetBrowseOrder().front() + 1, presets[static_cast<size_t> (presetBrowseOrder().front())].name);
            else if (count > 0)
                root->addSubMenu (juce::String (kPresetCategories[c]) + "  (" + juce::String (count) + ")", sub);
        }
    }
    presetBox.setTooltip ("Presets by category. < and > step through them in this order.");
    presetBox.setSelectedId (synth.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int index = presetBox.getSelectedId() - 1;
        if (index >= 0 && index != synth.getCurrentProgram())
            synth.setCurrentProgram (index);
    };

    auto step = [this] (int delta)
    {
        const auto& order = presetBrowseOrder();
        const int count = static_cast<int> (order.size());
        const auto it = std::find (order.begin(), order.end(), synth.getCurrentProgram());
        const int pos = it == order.end() ? 0 : static_cast<int> (it - order.begin());
        synth.setCurrentProgram (order[static_cast<size_t> ((pos + delta + count) % count)]);
        refreshPresetBox();
    };
    previous.onClick = [step] { step (-1); };
    next.onClick = [step] { step (1); };

    fileButton.setTooltip ("Save the current sound (user wavetables included) as an .anodepreset file, or load one.");
    fileButton.onClick = [this]
    {
        juce::PopupMenu menu;
        menu.addItem ("Load preset file...", [this] { loadPreset(); });
        menu.addItem ("Save preset file...", [this] { savePreset(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButton));
    };

    oscA.onLoadRequest = oscB.onLoadRequest = [this] (int osc) { chooseFile (osc); };

    shownStatusVersion = synth.getImportStatusVersion();

    // Any size from 70 % to 200 %, same proportions; the project remembers it.
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (kBaseWidth) / kBaseHeight);
    setResizeLimits (kBaseWidth * 7 / 10, kBaseHeight * 7 / 10, kBaseWidth * 2, kBaseHeight * 2);
    const int savedWidth = synth.getEditorWidth();
    const int width = savedWidth > 0 ? juce::jlimit (kBaseWidth * 7 / 10, kBaseWidth * 2, savedWidth) : kBaseWidth;
    setSize (width, juce::roundToInt (width * static_cast<double> (kBaseHeight) / kBaseWidth));
    sizeReady = true;
    startTimerHz (30);
}

AnodeEditor::~AnodeEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AnodeEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);
    g.addTransform (juce::AffineTransform::scale (scale()));

    // header
    g.setColour (Colours::text);
    g.setFont (uiFont (30.0f, true).withExtraKerningFactor (0.22f));
    g.drawText ("ANODE", 18, 6, 200, 32, juce::Justification::centredLeft);
    g.setColour (Colours::thermion);
    g.setFont (uiFont (11.0f).withExtraKerningFactor (0.08f));
    g.drawText ("powered by thermion dsp", 20, 37, 200, 14, juce::Justification::centredLeft);

    // small filament glow under the logo
    g.setGradientFill (juce::ColourGradient (Colours::thermion.withAlpha (0.35f), 20.0f, 54.0f,
                                             Colours::thermion.withAlpha (0.0f), 170.0f, 54.0f, false));
    g.fillRect (20, 53, 150, 1);

    if (statusTicks > 0)
    {
        g.setColour (Colours::text.withAlpha (0.8f));
        g.setFont (uiFont (11.0f));
        g.drawText (statusMessage, 236, 42, 290, 14, juce::Justification::centredLeft);
    }
}

void AnodeEditor::paintOverChildren (juce::Graphics& g)
{
    if (dragTarget < 0)
        return;

    g.addTransform (juce::AffineTransform::scale (scale()));
    const auto& panel = dragTarget == 0 ? oscA : oscB;
    g.setColour (Colours::accent.withAlpha (0.12f));
    g.fillRoundedRectangle (panel.getBounds().toFloat(), 6.0f);
    g.setColour (Colours::accent);
    g.drawRoundedRectangle (panel.getBounds().toFloat().reduced (1.0f), 6.0f, 2.0f);
    g.setFont (uiFont (14.0f, true));
    g.drawText ("Drop to load into " + juce::String (dragTarget == 0 ? "OSC A" : "OSC B"), panel.getBounds(), juce::Justification::centred);
}

void AnodeEditor::resized()
{
    // Component bounds are in the 1060 x 660 layout; the transform scales them to the window.
    for (auto* c : parts)
        c->setTransform (juce::AffineTransform::scale (scale()));
    if (sizeReady)
        synth.setEditorWidth (getWidth());

    // header
    previous.setBounds (236, 14, 26, 26);
    presetBox.setBounds (266, 14, 176, 26);
    next.setBounds (446, 14, 26, 26);
    fileButton.setBounds (476, 14, 44, 26);
    glide.setBounds (536, 4, 50, 50);
    voiceMode.setBounds (590, 8, 86, 21);
    bendRange.setBounds (590, 33, 86, 21);
    voiceMode.setTooltip ("Poly: up to 'Voices' notes. Mono: one voice, envelopes retrigger on every key. "
                          "Legato: one voice, overlapping keys only glide (no retrigger).");
    voices.setBounds (682, 4, 50, 50);
    master.setBounds (736, 4, 50, 50);
    scope.setBounds (798, 8, 250, 46);

    // row A
    oscA.setBounds (12, 62, 336, 262);
    oscB.setBounds (356, 62, 336, 262);
    subNoise.setBounds (700, 62, 348, 108);
    filter.setBounds (700, 176, 348, 148);

    // row B
    envelopes.setBounds (12, 332, 336, 316);
    lfos.setBounds (356, 332, 336, 316);
    matrix.setBounds (700, 332, 348, 164);
    thermion.setBounds (700, 502, 218, 146);
    fx.setBounds (924, 502, 124, 146);
}

void AnodeEditor::timerCallback()
{
    for (ui::Panel* panel : std::initializer_list<ui::Panel*> { &oscA, &oscB, &subNoise, &filter, &envelopes, &lfos, &matrix, &thermion, &fx })
        panel->refresh();
    scope.refresh();

    if (presetBox.getSelectedId() != synth.getCurrentProgram() + 1)
        refreshPresetBox();

    if (synth.getImportStatusVersion() != shownStatusVersion)
    {
        shownStatusVersion = synth.getImportStatusVersion();
        showStatus (synth.getImportStatus());
    }
    else if (statusTicks > 0 && ! synth.isImportRunning() && --statusTicks == 0)
    {
        repaintStatus();
    }
}

void AnodeEditor::showStatus (const juce::String& message)
{
    statusMessage = message;
    statusTicks = 90;
    repaintStatus();
}

void AnodeEditor::repaintStatus()
{
    repaint ((juce::Rectangle<int> (236, 42, 290, 14).toFloat() * scale()).getSmallestIntegerContainer());
}

void AnodeEditor::refreshPresetBox()
{
    presetBox.setSelectedId (synth.getCurrentProgram() + 1, juce::dontSendNotification);
}

//==================================================================================================
static bool isAudioFile (const juce::String& path)
{
    return juce::File (path).hasFileExtension ("wav;aif;aiff;flac");
}

bool AnodeEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isAudioFile (f))
            return true;
    return false;
}

int AnodeEditor::oscAt (int x, int y) const
{
    const auto p = (juce::Point<int> (x, y).toFloat() / scale()).roundToInt();
    if (oscA.getBounds().contains (p)) return 0;
    if (oscB.getBounds().contains (p)) return 1;
    return -1;
}

void AnodeEditor::fileDragEnter (const juce::StringArray& files, int x, int y) { fileDragMove (files, x, y); }

void AnodeEditor::fileDragMove (const juce::StringArray&, int x, int y)
{
    const int target = oscAt (x, y);
    if (target != dragTarget)
    {
        dragTarget = target;
        repaint();
    }
}

void AnodeEditor::fileDragExit (const juce::StringArray&)
{
    dragTarget = -1;
    repaint();
}

void AnodeEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    const int target = oscAt (x, y);
    dragTarget = -1;
    repaint();

    for (const auto& f : files)
        if (isAudioFile (f))
        {
            loadInto (target < 0 ? 0 : target, juce::File (f));
            return;
        }
}

void AnodeEditor::chooseFile (int osc)
{
    chooser = std::make_unique<juce::FileChooser> ("Load wavetable into OSC " + juce::String (osc == 0 ? "A" : "B"),
                                                   juce::File(), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, osc] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (file.existsAsFile())
                                  loadInto (osc, file);
                          });
}

static juce::File presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Anode Presets");
}

void AnodeEditor::savePreset()
{
    const auto folder = presetFolder();
    folder.createDirectory();
    const auto name = juce::File::createLegalFileName (synth.getProgramName (synth.getCurrentProgram()));
    chooser = std::make_unique<juce::FileChooser> ("Save preset", folder.getChildFile (name + AnodeAudioProcessor::kPresetExtension),
                                                   juce::String ("*") + AnodeAudioProcessor::kPresetExtension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult() == juce::File())
                                  return; // cancelled
                              const auto file = fc.getResult().withFileExtension (AnodeAudioProcessor::kPresetExtension);
                              const auto result = synth.savePresetFile (file);
                              showStatus (result.wasOk() ? "Saved \"" + file.getFileNameWithoutExtension() + "\"" : result.getErrorMessage());
                          });
}

void AnodeEditor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Load preset", presetFolder(), juce::String ("*") + AnodeAudioProcessor::kPresetExtension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (! file.existsAsFile())
                                  return;
                              const auto result = synth.loadPresetFile (file);
                              showStatus (result.wasOk() ? "Loaded \"" + file.getFileNameWithoutExtension() + "\"" : result.getErrorMessage());
                          });
}

void AnodeEditor::loadInto (int osc, const juce::File& file)
{
    synth.requestWavetableFile (osc, file); // returns at once; the build runs in the background
}

} // namespace anode
