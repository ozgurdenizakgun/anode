#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace anode::ui
{

namespace Colours
{
    // One palette (v1.1): obsidian surfaces, anode orange for the sound path, cyan for modulation.
    inline const juce::Colour background { 0xff101216 }; // obsidian
    inline const juce::Colour panel      { 0xff171a20 };
    inline const juce::Colour panelEdge  { 0xff272b34 };
    inline const juce::Colour well       { 0xff0c0e12 };
    inline const juce::Colour text       { 0xffd5dbe3 };
    inline const juce::Colour dim        { 0xff7a8494 };
    inline const juce::Colour accent     { 0xffff7a2f }; // anode orange: oscillators, filter, amp
    inline const juce::Colour thermion   { 0xffff7a2f }; // the Thermion section uses the same orange
    inline const juce::Colour mod        { 0xff38bdf8 }; // modulation cyan: rings, LFOs, mod env, matrix
}

juce::Font uiFont (float height, bool bold = false);

/** Flat dark look with an accent colour per section. Rotary sliders draw an outer modulation
    ring when the slider carries the properties "modLo" / "modHi" (normalised range) and
    "modLive" (normalised live value). "accent" overrides the arc colour, "bipolar" starts the
    value arc at 12 o'clock. */
class AnodeLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AnodeLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool highlighted, bool down) override;

    juce::Font getComboBoxFont (juce::ComboBox&) override        { return uiFont (12.0f); }
    juce::Font getPopupMenuFont() override                       { return uiFont (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return uiFont (11.0f, true); }
    juce::Font getLabelFont (juce::Label&) override              { return uiFont (12.0f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
};

} // namespace anode::ui
