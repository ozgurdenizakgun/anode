// Renders the plug-in editor off-screen to a PNG, with a few notes playing so that the scope,
// the live wavetable frame and the modulation rings show real state.
//
//   ui_snapshot <out.png> [preset-index] [editor-width]

#include "PluginEditor.h"
#include "PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "anode.png"));
    const int preset = argc > 2 ? juce::String (argv[2]).getIntValue() : 1;

    anode::AnodeAudioProcessor processor;
    processor.setCurrentProgram (preset);
    processor.prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    for (int note : { 48, 55, 60, 64 })
        midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, 90), 0);

    if (argc > 3)
        processor.setEditorWidth (juce::String (argv[3]).getIntValue());
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());

    for (int block = 0; block < 60; ++block)
    {
        processor.processBlock (buffer, midi);
        midi.clear();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (8); // lets the editor's timer refresh
    }

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;
    if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
    {
        std::fprintf (stderr, "could not write %s\n", out.getFullPathName().toRawUTF8());
        return 1;
    }

    std::printf ("wrote %s (%d x %d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    return 0;
}
