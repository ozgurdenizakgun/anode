#include "AnodeLookAndFeel.h"

namespace anode::ui
{

juce::Font uiFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

AnodeLookAndFeel::AnodeLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Colours::background);
    setColour (juce::ComboBox::backgroundColourId, Colours::well);
    setColour (juce::ComboBox::outlineColourId, Colours::panelEdge);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::ComboBox::arrowColourId, Colours::dim);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.25f));
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::text);
    setColour (juce::TextButton::buttonColourId, Colours::well);
    setColour (juce::TextButton::textColourOffId, Colours::text);
    setColour (juce::TextButton::textColourOnId, Colours::accent);
    setColour (juce::Label::textColourId, Colours::text);
    setColour (juce::BubbleComponent::backgroundColourId, Colours::panel.brighter (0.1f));
    setColour (juce::BubbleComponent::outlineColourId, Colours::panelEdge);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::panel);
    setColour (juce::TooltipWindow::textColourId, Colours::text);
}

void AnodeLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const auto& props = slider.getProperties();
    const auto accent = props.contains ("accent") ? juce::Colour (static_cast<juce::uint32> (static_cast<juce::int64> (props["accent"])))
                                                  : Colours::accent;
    const bool bipolar = props.getWithDefault ("bipolar", false);

    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float ringR = radius - 1.5f;          // modulation ring
    const float arcR  = radius - 5.0f;          // value arc
    const float bodyR = radius - 8.5f;          // knob body

    auto angleAt = [&] (float p) { return startAngle + juce::jlimit (0.0f, 1.0f, p) * (endAngle - startAngle); };

    // track
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Colours::panelEdge);
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // value arc
    const float from = bipolar ? angleAt (0.5f) : startAngle;
    const float to = angleAt (sliderPos);
    if (std::abs (to - from) > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, std::min (from, to), std::max (from, to), true);
        g.setColour (slider.isEnabled() ? accent : Colours::dim);
        g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // modulation ring
    if (props.contains ("modLo"))
    {
        const float lo = props["modLo"], hi = props["modHi"];
        if (hi - lo > 0.0005f)
        {
            juce::Path ring;
            ring.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f, angleAt (lo), angleAt (hi), true);
            g.setColour (Colours::mod.withAlpha (0.85f));
            g.strokePath (ring, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (props.contains ("modLive"))
        {
            const float a = angleAt (static_cast<float> (props["modLive"])) - juce::MathConstants<float>::halfPi;
            const auto p = centre + juce::Point<float> (std::cos (a), std::sin (a)) * ringR;
            g.setColour (Colours::mod.brighter (0.4f));
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (p));
        }
    }

    // body
    juce::ColourGradient body (Colours::panel.brighter (0.25f), centre.x, centre.y - bodyR,
                               Colours::well, centre.x, centre.y + bodyR, false);
    g.setGradientFill (body);
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
    g.setColour (Colours::panelEdge.brighter (0.2f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

    // pointer
    const float a = to - juce::MathConstants<float>::halfPi;
    const auto dir = juce::Point<float> (std::cos (a), std::sin (a));
    g.setColour (Colours::text);
    g.drawLine (juce::Line<float> (centre + dir * (bodyR * 0.35f), centre + dir * (bodyR - 1.5f)), 2.0f);
}

void AnodeLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                         float, float, juce::Slider::SliderStyle, juce::Slider& slider)
{
    // Bipolar horizontal bar (used for mod amounts)
    const auto r = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (0.0f, 4.0f);
    g.setColour (Colours::well);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colours::panelEdge);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    const float mid = r.getCentreX();
    const float pos = juce::jlimit (r.getX(), r.getRight(), sliderPos);
    const auto bar = juce::Rectangle<float>::leftTopRightBottom (std::min (mid, pos), r.getY() + 2.0f, std::max (mid, pos), r.getBottom() - 2.0f);
    g.setColour (Colours::mod.withAlpha (slider.isEnabled() ? 0.9f : 0.3f));
    g.fillRoundedRectangle (bar, 2.0f);
    g.setColour (Colours::dim); // centre ticks only, so the value text stays readable
    g.drawVerticalLine (static_cast<int> (mid), r.getY() + 1.0f, r.getY() + 4.0f);
    g.drawVerticalLine (static_cast<int> (mid), r.getBottom() - 4.0f, r.getBottom() - 1.0f);

    // value text in the half the bar does not cover (it used to sit on top of the fill)
    g.setColour (Colours::text);
    g.setFont (uiFont (10.0f));
    const auto text = slider.getTextFromValue (slider.getValue());
    auto area = r.reduced (5.0f, 0.0f);
    if (pos >= mid - 0.5f) // positive or zero: left half, clear of the centre ticks
        g.drawText (text, area.withRight (mid - 4.0f).toNearestInt(), juce::Justification::centredRight);
    else
        g.drawText (text, area.withLeft (mid + 4.0f).toNearestInt(), juce::Justification::centredLeft);
}

void AnodeLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    const auto accentVar = b.getProperties()["accent"];
    const auto accent = accentVar.isVoid() ? Colours::accent : juce::Colour (static_cast<juce::uint32> (static_cast<juce::int64> (accentVar)));
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();

    const auto led = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ r.getX() + 7.0f, r.getCentreY() });
    if (on)
    {
        g.setColour (accent.withAlpha (0.25f));
        g.fillEllipse (led.expanded (3.0f));
    }
    g.setColour (on ? accent : Colours::panelEdge.brighter (highlighted ? 0.4f : 0.15f));
    g.fillEllipse (led);

    g.setColour (on ? Colours::text : Colours::dim);
    g.setFont (uiFont (11.0f, true));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (15.0f), juce::Justification::centredLeft);
}

void AnodeLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    g.setColour (Colours::well);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (box.hasKeyboardFocus (false) ? Colours::accent.withAlpha (0.6f) : Colours::panelEdge);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    juce::Path arrow;
    const float cx = static_cast<float> (width) - 9.0f, cy = static_cast<float> (height) * 0.5f;
    arrow.addTriangle (cx - 3.5f, cy - 1.5f, cx + 3.5f, cy - 1.5f, cx, cy + 2.5f);
    g.setColour (Colours::dim);
    g.fillPath (arrow);
}

void AnodeLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 0, box.getWidth() - 16, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void AnodeLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? Colours::accent.withAlpha (0.25f) : (highlighted ? Colours::panel.brighter (0.15f) : Colours::well));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colours::panelEdge);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

} // namespace anode::ui
