#include "Panels.h"

namespace anode::ui
{

namespace
{
    Pid at (Pid base, int offset) { return static_cast<Pid> (static_cast<int> (base) + offset); }

    void setAccent (juce::Component& c, juce::Colour colour)
    {
        c.getProperties().set ("accent", static_cast<juce::int64> (colour.getARGB()));
    }

    /** Lays knobs out left to right in equal cells. */
    template <typename... K>
    void row (juce::Rectangle<int> area, K&... knobs)
    {
        const int count = sizeof...(knobs);
        const int w = area.getWidth() / count;
        (knobs.setBounds (area.removeFromLeft (w)), ...);
    }
}

//==================================================================================================
Knob::Knob (AnodeAudioProcessor& p, Pid id, juce::String text, int dest, juce::Colour accent, bool bipolar)
    : processor (p), pid (id), modDest (dest), label (std::move (text))
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (220);
    setAccent (slider, accent);
    if (bipolar)
        slider.getProperties().set ("bipolar", true);
    addAndMakeVisible (slider);

    attachment = std::make_unique<APVTS::SliderAttachment> (p.apvts, kParamIds[static_cast<int> (id)], slider);

    auto* param = p.param (id);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    slider.setTooltip (param->getName (64));
}

void Knob::parentHierarchyChanged()
{
    slider.setPopupDisplayEnabled (true, true, getTopLevelComponent(), 600);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (14);
    const int size = std::min (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (size, size));
}

void Knob::paint (juce::Graphics& g)
{
    g.setColour (Colours::dim);
    g.setFont (uiFont (10.5f));
    g.drawText (label, getLocalBounds().removeFromBottom (14), juce::Justification::centredTop);
}

void Knob::updateModulation()
{
    if (modDest < 0)
        return;

    const float base = processor.param (pid)->getValue();
    float lo = base, hi = base;
    bool routed = false;

    for (int s = 0; s < dsp::kNumModSlots; ++s)
    {
        const Pid b = at (Pid::m1Src, 3 * s);
        if (juce::roundToInt (processor.plain (b)) == 0 || juce::roundToInt (processor.plain (at (b, 1))) != modDest)
            continue;

        routed = true;
        const float amount = processor.plain (at (b, 2));
        (amount > 0.0f ? hi : lo) += amount;
    }

    auto& props = slider.getProperties();

    if (! routed)
    {
        if (props.contains ("modLo"))
        {
            props.remove ("modLo");
            props.remove ("modHi");
            props.remove ("modLive");
            lastLo = lastHi = lastLive = -1.0f;
            slider.repaint();
        }
        return;
    }

    lo = juce::jlimit (0.0f, 1.0f, lo);
    hi = juce::jlimit (0.0f, 1.0f, hi);
    const auto& engine = processor.getEngine();
    const float live = engine.getActiveVoiceCount() > 0 ? juce::jlimit (0.0f, 1.0f, base + engine.getModOffset (modDest)) : -1.0f;

    if (std::abs (lo - lastLo) + std::abs (hi - lastHi) + std::abs (live - lastLive) < 0.002f)
        return;

    lastLo = lo;
    lastHi = hi;
    lastLive = live;
    props.set ("modLo", lo);
    props.set ("modHi", hi);
    if (live >= 0.0f) props.set ("modLive", live);
    else              props.remove ("modLive");
    slider.repaint();
}

BendRangeBox::BendRangeBox (AnodeAudioProcessor& p)
{
    for (int st : { 1, 2, 3, 5, 7, 12, 24 })
        addItem ("Bend " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (st), st + 1);

    attachment = std::make_unique<juce::ParameterAttachment> (*p.param (Pid::bend), [this] (float v) { show (v); });
    onChange = [this]
    {
        if (getSelectedId() > 0)
            attachment->setValueAsCompleteGesture (static_cast<float> (getSelectedId() - 1));
    };
    attachment->sendInitialUpdate();
    setTooltip ("Pitch-bend range in semitones");
}

void BendRangeBox::show (float semitones)
{
    const int st = juce::roundToInt (semitones);
    if (indexOfItemId (st + 1) < 0) // a value from an older project that is not in the list
        addItem ("Bend " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (st), st + 1);
    setSelectedId (st + 1, juce::dontSendNotification);
}

Choice::Choice (AnodeAudioProcessor& p, Pid id)
{
    auto* param = p.param (id);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (param))
    {
        addItemList (c->choices, 1);
    }
    else if (auto* i = dynamic_cast<juce::AudioParameterInt*> (param))
    {
        const auto range = i->getRange();
        for (int v = range.getStart(), item = 1; v <= range.getEnd(); ++v, ++item)
            addItem (juce::String (v), item);
    }

    setTooltip (param->getName (64));
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, kParamIds[static_cast<int> (id)], *this);
}

Toggle::Toggle (AnodeAudioProcessor& p, Pid id, juce::String text, juce::Colour accent)
{
    setButtonText (text);
    setAccent (*this, accent);
    setTooltip (p.param (id)->getName (64));
    attachment = std::make_unique<APVTS::ButtonAttachment> (p.apvts, kParamIds[static_cast<int> (id)], *this);
}

//==================================================================================================
Panel::Panel (juce::String t, juce::Colour a) : title (std::move (t)), accent (a) {}

void Panel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colours::panelEdge);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    if (title.isNotEmpty())
    {
        g.setColour (accent);
        g.fillRoundedRectangle (juce::Rectangle<float> (static_cast<float> (titleIndent), 7.0f, 3.0f, 11.0f), 1.5f);
        g.setColour (Colours::text);
        g.setFont (uiFont (11.5f, true).withExtraKerningFactor (0.12f));
        g.drawText (title, titleIndent + 8, 0, getWidth() - titleIndent - 16, kTitle, juce::Justification::centredLeft);
    }
}

//==================================================================================================
WavetableView::WavetableView (AnodeAudioProcessor& p, int o) : processor (p), osc (o)
{
    setInterceptsMouseClicks (false, false);
}

void WavetableView::refresh()
{
    const auto& engine = processor.getEngine();
    const Pid base = osc == 0 ? Pid::aOn : Pid::bOn;
    const bool on = processor.plain (base) >= 0.5f;
    const float live = engine.getActiveVoiceCount() > 0 ? engine.getLiveFramePosition (osc) : processor.plain (at (base, 2));

    if (seenVersion != processor.getDisplayVersion (osc) || std::abs (live - livePosition) > 0.002f || on != enabled)
    {
        seenVersion = processor.getDisplayVersion (osc);
        livePosition = live;
        enabled = on;
        repaint();
    }
}

void WavetableView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (Colours::well);
    g.fillRoundedRectangle (bounds, 4.0f);

    const auto& d = processor.getDisplayFrames (osc);
    constexpr int points = AnodeAudioProcessor::kDisplayPoints;
    constexpr int frames = dsp::Wavetable::kFrames;
    if (d.size() < static_cast<size_t> (points * frames))
        return;

    const auto area = bounds.reduced (10.0f, 8.0f).withTrimmedTop (10.0f);
    const float w = area.getWidth() * 0.70f;
    const float h = area.getHeight() * 0.58f;
    const float alpha = enabled ? 1.0f : 0.35f;

    auto frameX = [&] (float t) { return area.getX() + t * (area.getWidth() - w); };
    auto frameY = [&] (float t) { return area.getBottom() - h * 0.5f - t * (area.getHeight() - h); };

    auto pathFor = [&] (float t, auto valueAt)
    {
        juce::Path p;
        const float x0 = frameX (t), yc = frameY (t);
        for (int i = 0; i < points; ++i)
        {
            const float x = x0 + w * static_cast<float> (i) / static_cast<float> (points - 1);
            const float y = yc - valueAt (i) * h * 0.45f;
            if (i == 0) p.startNewSubPath (x, y);
            else        p.lineTo (x, y);
        }
        return p;
    };

    const float live = juce::jlimit (0.0f, 1.0f, livePosition) * static_cast<float> (frames - 1);

    for (int f = frames - 1; f >= 0; f -= 3)
    {
        const float t = static_cast<float> (f) / static_cast<float> (frames - 1);
        const float near = 1.0f - std::min (1.0f, std::abs (static_cast<float> (f) - live) / 12.0f);
        const auto p = pathFor (t, [&] (int i) { return d[static_cast<size_t> (f * points + i)]; });
        g.setColour (Colours::accent.interpolatedWith (Colours::dim, 0.6f - 0.4f * near).withAlpha ((0.10f + 0.22f * (1.0f - t) + 0.25f * near) * alpha));
        g.strokePath (p, juce::PathStrokeType (1.0f));
    }

    // live frame: interpolated between its two neighbours
    const int f0 = std::min (static_cast<int> (live), frames - 2);
    const float ff = live - static_cast<float> (f0);
    const float t = live / static_cast<float> (frames - 1);
    const auto valueAt = [&] (int i)
    {
        const float a = d[static_cast<size_t> (f0 * points + i)], b = d[static_cast<size_t> ((f0 + 1) * points + i)];
        return a + ff * (b - a);
    };

    auto curve = pathFor (t, valueAt);
    auto fill = curve;
    fill.lineTo (frameX (t) + w, frameY (t));
    fill.lineTo (frameX (t), frameY (t));
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (Colours::accent.withAlpha (0.28f * alpha), 0.0f, frameY (t) - h * 0.5f,
                                             Colours::accent.withAlpha (0.02f), 0.0f, frameY (t) + h * 0.5f, false));
    g.fillPath (fill);
    g.setColour (Colours::accent.withAlpha (0.25f * alpha));
    g.strokePath (curve, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Colours::accent.withAlpha (alpha));
    g.strokePath (curve, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setFont (uiFont (10.5f, true));
    g.setColour (Colours::text.withAlpha (0.85f * alpha));
    g.drawText (processor.getTableName (osc), bounds.reduced (8.0f, 4.0f).toNearestInt(), juce::Justification::topLeft);
    g.setColour (Colours::dim.withAlpha (alpha));
    g.setFont (uiFont (10.0f));
    g.drawText ("frame " + juce::String (juce::roundToInt (live) + 1) + " / 64", bounds.reduced (8.0f, 4.0f).toNearestInt(), juce::Justification::topRight);
}

//==================================================================================================
ScopeView::ScopeView (AnodeAudioProcessor& p) : processor (p) {}

void ScopeView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (Colours::well);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (Colours::panelEdge);
    g.drawHorizontalLine (static_cast<int> (r.getCentreY()), r.getX() + 4.0f, r.getRight() - 4.0f);

    const auto& engine = processor.getEngine();
    engine.getScope().readLatest (samples.data(), static_cast<int> (samples.size()));

    // rising zero crossing in the older half -> stable trace
    int start = 0;
    for (int i = 1; i < 1024; ++i)
        if (samples[static_cast<size_t> (i - 1)] < 0.0f && samples[static_cast<size_t> (i)] >= 0.0f)
        {
            start = i;
            break;
        }

    constexpr int shown = 900;
    juce::Path p;
    const auto area = r.reduced (4.0f, 3.0f);
    for (int i = 0; i < shown; ++i)
    {
        const float x = area.getX() + area.getWidth() * static_cast<float> (i) / (shown - 1);
        const float y = area.getCentreY() - juce::jlimit (-1.0f, 1.0f, samples[static_cast<size_t> (start + i)]) * area.getHeight() * 0.5f;
        if (i == 0) p.startNewSubPath (x, y);
        else        p.lineTo (x, y);
    }
    g.setColour (Colours::accent.withAlpha (0.2f));
    g.strokePath (p, juce::PathStrokeType (3.0f));
    g.setColour (Colours::accent);
    g.strokePath (p, juce::PathStrokeType (1.2f));

    g.setFont (uiFont (9.5f));
    g.setColour (Colours::dim);
    // poly: sounding voices / the Voices setting; mono / legato: the mode (one voice plus fades)
    const int mode = juce::roundToInt (processor.plain (Pid::voiceMode));
    juce::String info = mode == 0 ? juce::String (engine.getActiveVoiceCount()) + " / "
                                        + juce::String (juce::roundToInt (processor.plain (Pid::voices))) + " voices"
                                  : juce::String (mode == 1 ? "mono" : "legato");
    const float gr = engine.getLimiterGain();
    if (gr < 0.995f)
        info << "   limit " << juce::String (20.0f * std::log10 (std::max (gr, 1.0e-4f)), 1) << " dB";
    g.drawText (info, r.reduced (6.0f, 2.0f).toNearestInt(), juce::Justification::bottomRight);
}

//==================================================================================================
EnvelopeView::EnvelopeView (AnodeAudioProcessor& p, Pid a, juce::Colour c) : processor (p), attack (a), colour (c) {}

void EnvelopeView::refresh()
{
    std::array<float, 4> now;
    for (int i = 0; i < 4; ++i)
        now[static_cast<size_t> (i)] = processor.plain (at (attack, i));
    if (now != cached)
    {
        cached = now;
        repaint();
    }
}

void EnvelopeView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (Colours::well);
    g.fillRoundedRectangle (r, 4.0f);

    auto span = [] (float seconds) { return std::log1p (seconds * 40.0f) / std::log1p (400.0f) + 0.04f; };
    const float a = span (cached[0]), d = span (cached[1]), s = cached[2], rel = span (cached[3]);
    const float hold = 0.35f;
    const auto area = r.reduced (6.0f, 6.0f);
    const float scale = area.getWidth() / (a + d + hold + rel);
    const float x0 = area.getX(), top = area.getY(), bottom = area.getBottom();
    const float ys = bottom - s * area.getHeight();
    const float xa = x0 + a * scale, xd = xa + d * scale, xh = xd + hold * scale, xr = xh + rel * scale;

    juce::Path p;
    p.startNewSubPath (x0, bottom);
    p.quadraticTo (x0 + (xa - x0) * 0.35f, top + (bottom - top) * 0.1f, xa, top);
    p.quadraticTo (xa + (xd - xa) * 0.25f, ys, xd, ys);
    p.lineTo (xh, ys);
    p.quadraticTo (xh + (xr - xh) * 0.25f, bottom, xr, bottom);

    auto fill = p;
    fill.closeSubPath();
    g.setColour (colour.withAlpha (0.12f));
    g.fillPath (fill);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==================================================================================================
LfoView::LfoView (AnodeAudioProcessor& p, Pid s) : processor (p), shape (s) {}

void LfoView::refresh()
{
    const int now = juce::roundToInt (processor.plain (shape));
    if (now != cached)
    {
        cached = now;
        repaint();
    }
}

void LfoView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (Colours::well);
    g.fillRoundedRectangle (r, 4.0f);
    const auto area = r.reduced (6.0f, 8.0f);
    g.setColour (Colours::panelEdge);
    g.drawHorizontalLine (static_cast<int> (area.getCentreY()), area.getX(), area.getRight());

    static constexpr float sh[8] = { 0.6f, -0.3f, 0.9f, -0.8f, 0.1f, 0.45f, -0.55f, -0.1f };
    juce::Path p;
    constexpr int n = 200;
    for (int i = 0; i <= n; ++i)
    {
        const double ph2 = 2.0 * i / n; // two cycles
        const double ph = ph2 - std::floor (ph2);
        const int cycle = std::min (1, static_cast<int> (ph2));
        const float v = dsp::Lfo::shapeAt (cached, ph, sh[static_cast<size_t> ((cycle * 4 + static_cast<int> (ph * 4.0)) & 7)]);
        const float x = area.getX() + area.getWidth() * static_cast<float> (i) / n;
        const float y = area.getCentreY() - v * area.getHeight() * 0.5f;
        if (i == 0) p.startNewSubPath (x, y);
        else        p.lineTo (x, y);
    }
    g.setColour (Colours::mod);
    g.strokePath (p, juce::PathStrokeType (1.6f));
}

//==================================================================================================
FilterView::FilterView (AnodeAudioProcessor& p) : processor (p) {}

void FilterView::refresh()
{
    const std::array<float, 4> now { processor.plain (Pid::fltType), processor.plain (Pid::fltCutoff),
                                     processor.plain (Pid::fltRes), processor.plain (Pid::fltOn) };
    const auto& engine = processor.getEngine();
    const float live = engine.getActiveVoiceCount() > 0 ? engine.getModOffset (dsp::dstCutoff) : 0.0f;
    if (now != cached || std::abs (live - liveCutoff) > 0.002f)
    {
        cached = now;
        liveCutoff = live;
        repaint();
    }
}

void FilterView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (Colours::well);
    g.fillRoundedRectangle (r, 4.0f);
    const auto area = r.reduced (4.0f, 4.0f);

    const int type = juce::roundToInt (cached[0]);
    const bool on = cached[3] >= 0.5f;
    const float res = juce::jlimit (0.0f, 1.0f, cached[2]);
    const float rs = res * res * (3.0f - 2.0f * res);
    const double k1 = 1.41421356 * (1.0 - rs) + 0.02 * rs;
    const double k2 = 0.76536686 * (1.0 - rs) + 0.02 * rs;
    const double fc = dsp::normToCutoff (juce::jlimit (0.0f, 1.0f, dsp::cutoffToNorm (cached[1]) + liveCutoff));

    auto magnitudeDb = [&] (double hz)
    {
        if (! on) return 0.0;
        const std::complex<double> s (0.0, hz / fc);
        auto section = [&] (double k) { return 1.0 / (s * s + k * s + 1.0); };
        std::complex<double> h;
        switch (type)
        {
            case 1:  h = section (1.84775907) * section (k2); break;
            case 2:  h = k1 * s * section (k1); break;
            case 3:  h = s * s * section (k1); break;
            default: h = section (k1); break;
        }
        return 20.0 * std::log10 (std::max (std::abs (h), 1.0e-6));
    };

    juce::Path p;
    constexpr int n = 160;
    for (int i = 0; i <= n; ++i)
    {
        const double hz = 20.0 * std::pow (1000.0, static_cast<double> (i) / n);
        const float db = static_cast<float> (juce::jlimit (-36.0, 24.0, magnitudeDb (hz)));
        const float x = area.getX() + area.getWidth() * static_cast<float> (i) / n;
        const float y = area.getY() + area.getHeight() * (24.0f - db) / 60.0f;
        if (i == 0) p.startNewSubPath (x, y);
        else        p.lineTo (x, y);
    }

    g.setColour (Colours::panelEdge);
    const float zero = area.getY() + area.getHeight() * 24.0f / 60.0f;
    g.drawHorizontalLine (static_cast<int> (zero), area.getX(), area.getRight());

    auto fill = p;
    fill.lineTo (area.getRight(), area.getBottom());
    fill.lineTo (area.getX(), area.getBottom());
    fill.closeSubPath();
    g.setColour (Colours::accent.withAlpha (on ? 0.12f : 0.04f));
    g.fillPath (fill);
    g.setColour (on ? Colours::accent : Colours::dim);
    g.strokePath (p, juce::PathStrokeType (1.6f));
}

//==================================================================================================
OscPanel::OscPanel (AnodeAudioProcessor& p, int o)
    : Panel ({}),
      osc (o),
      on (p, o == 0 ? Pid::aOn : Pid::bOn, o == 0 ? "OSC A" : "OSC B"),
      table (p, o == 0 ? Pid::aTable : Pid::bTable),
      warp (p, o == 0 ? Pid::aWarp : Pid::bWarp),
      view (p, o),
      pos     (p, o == 0 ? Pid::aPos : Pid::bPos, "WT Pos", o == 0 ? dsp::dstAPos : dsp::dstBPos),
      warpAmt (p, o == 0 ? Pid::aWarpAmt : Pid::bWarpAmt, "Warp", o == 0 ? dsp::dstAWarp : dsp::dstBWarp),
      unison  (p, o == 0 ? Pid::aUni : Pid::bUni, "Unison"),
      detune  (p, o == 0 ? Pid::aDetune : Pid::bDetune, "Detune", dsp::dstDetune),
      width   (p, o == 0 ? Pid::aWidth : Pid::bWidth, "Width"),
      octave  (p, o == 0 ? Pid::aOct : Pid::bOct, "Octave", -1, Colours::accent, true),
      semi    (p, o == 0 ? Pid::aSemi : Pid::bSemi, "Semi", -1, Colours::accent, true),
      fine    (p, o == 0 ? Pid::aFine : Pid::bFine, "Fine", -1, Colours::accent, true),
      level   (p, o == 0 ? Pid::aLevel : Pid::bLevel, "Level", o == 0 ? dsp::dstALevel : dsp::dstBLevel),
      pan     (p, o == 0 ? Pid::aPan : Pid::bPan, "Pan", o == 0 ? dsp::dstAPan : dsp::dstBPan, Colours::accent, true)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &on, &table, &warp, &load, &view, &pos, &warpAmt, &unison, &detune,
                                                                         &width, &octave, &semi, &fine, &level, &pan })
        addAndMakeVisible (c);

    load.setTooltip ("Load a .wav / .aif wavetable (2048-sample frames) - or drop the file onto this panel");
    load.onClick = [this] { if (onLoadRequest) onLoadRequest (osc); };
}

void OscPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    auto title = r.removeFromTop (kTitle + 4).reduced (0, 4);
    on.setBounds (title.removeFromLeft (70));
    warp.setBounds (title.removeFromRight (72));
    title.removeFromRight (4);
    load.setBounds (title.removeFromRight (42));
    title.removeFromRight (4);
    table.setBounds (title);

    view.setBounds (r.removeFromTop (104));
    r.removeFromTop (4);
    const int h = r.getHeight() / 2;
    row (r.removeFromTop (h), pos, warpAmt, unison, detune, width);
    row (r, octave, semi, fine, level, pan);
}

void OscPanel::refresh()
{
    view.refresh();
    for (auto* k : { &pos, &warpAmt, &detune, &level, &pan })
        k->updateModulation();
}

//==================================================================================================
SubNoisePanel::SubNoisePanel (AnodeAudioProcessor& p)
    : Panel ({}),
      subOn (p, Pid::subOn, "SUB"), noiseOn (p, Pid::noiseOn, "NOISE"),
      subOct (p, Pid::subOct), subShape (p, Pid::subShape), noiseType (p, Pid::noiseType),
      subLevel (p, Pid::subLevel, "Level", dsp::dstSubLevel),
      noiseTone (p, Pid::noiseTone, "Tone"),
      noiseLevel (p, Pid::noiseLevel, "Level", dsp::dstNoiseLevel)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &subOn, &noiseOn, &subOct, &subShape, &noiseType, &subLevel, &noiseTone, &noiseLevel })
        addAndMakeVisible (c);
}

void SubNoisePanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    auto left = r.removeFromLeft (r.getWidth() / 2 - 6);
    r.removeFromLeft (12);

    subOn.setBounds (left.removeFromTop (kTitle + 4).reduced (0, 4).withWidth (70));
    auto combos = left.removeFromLeft (86);
    subOct.setBounds (combos.removeFromTop (24).reduced (0, 1));
    combos.removeFromTop (6);
    subShape.setBounds (combos.removeFromTop (24).reduced (0, 1));
    subLevel.setBounds (left.withTrimmedBottom (4));

    noiseOn.setBounds (r.removeFromTop (kTitle + 4).reduced (0, 4).withWidth (80));
    noiseType.setBounds (r.removeFromLeft (64).removeFromTop (24).reduced (0, 1));
    row (r.withTrimmedBottom (4), noiseTone, noiseLevel);
}

void SubNoisePanel::refresh()
{
    subLevel.updateModulation();
    noiseLevel.updateModulation();
}

//==================================================================================================
FilterPanel::FilterPanel (AnodeAudioProcessor& p)
    : Panel ({}),
      on (p, Pid::fltOn, "FILTER"), type (p, Pid::fltType), view (p),
      cutoff (p, Pid::fltCutoff, "Cutoff", dsp::dstCutoff),
      resonance (p, Pid::fltRes, "Reso", dsp::dstResonance),
      drive (p, Pid::fltDrive, "Drive", dsp::dstDrive),
      keytrack (p, Pid::fltKey, "Key"),
      envelope (p, Pid::fltEnv, "Env", -1, Colours::accent, true)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &on, &type, &view, &cutoff, &resonance, &drive, &keytrack, &envelope })
        addAndMakeVisible (c);
}

void FilterPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    auto title = r.removeFromTop (kTitle + 4).reduced (0, 4);
    on.setBounds (title.removeFromLeft (80));
    type.setBounds (title.removeFromRight (100));
    view.setBounds (r.removeFromTop (44));
    row (r.withTrimmedBottom (2), cutoff, resonance, drive, keytrack, envelope);
}

void FilterPanel::refresh()
{
    view.refresh();
    for (auto* k : { &cutoff, &resonance, &drive })
        k->updateModulation();
}

//==================================================================================================
EnvelopePanel::EnvelopePanel (AnodeAudioProcessor& p)
    : Panel ("AMP ENVELOPE"),
      ampView (p, Pid::ampA, Colours::accent), modView (p, Pid::modA, Colours::mod),
      ampA (p, Pid::ampA, "Attack"), ampD (p, Pid::ampD, "Decay"), ampS (p, Pid::ampS, "Sustain"),
      ampR (p, Pid::ampR, "Release"), velocity (p, Pid::ampVel, "Velocity"),
      modA (p, Pid::modA, "Attack", -1, Colours::mod), modD (p, Pid::modD, "Decay", -1, Colours::mod),
      modS (p, Pid::modS, "Sustain", -1, Colours::mod), modR (p, Pid::modR, "Release", -1, Colours::mod)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &ampView, &modView, &ampA, &ampD, &ampS, &ampR, &velocity, &modA, &modD, &modS, &modR })
        addAndMakeVisible (c);
}

void EnvelopePanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    r.removeFromTop (kTitle);
    ampView.setBounds (r.removeFromTop (64));
    row (r.removeFromTop (60), ampA, ampD, ampS, ampR, velocity);
    r.removeFromTop (kTitle);
    modView.setBounds (r.removeFromTop (64));
    auto modRow = r.removeFromTop (60);
    row (modRow.withTrimmedRight (modRow.getWidth() / 5), modA, modD, modS, modR);
}

void EnvelopePanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    const int y = kTitle + 64 + 60;
    g.setColour (Colours::mod);
    g.fillRoundedRectangle (juce::Rectangle<float> (static_cast<float> (titleIndent), static_cast<float> (y) + 7.0f, 3.0f, 11.0f), 1.5f);
    g.setColour (Colours::text);
    g.setFont (uiFont (11.5f, true).withExtraKerningFactor (0.12f));
    g.drawText ("MOD ENVELOPE", titleIndent + 8, y, 200, kTitle, juce::Justification::centredLeft);
}

void EnvelopePanel::refresh()
{
    ampView.refresh();
    modView.refresh();
}

//==================================================================================================
LfoPanel::Unit::Unit (AnodeAudioProcessor& p, int i)
    : shape (p, i == 0 ? Pid::l1Shape : Pid::l2Shape),
      division (p, i == 0 ? Pid::l1Div : Pid::l2Div),
      sync (p, i == 0 ? Pid::l1Sync : Pid::l2Sync, "SYNC", Colours::mod),
      retrig (p, i == 0 ? Pid::l1Retrig : Pid::l2Retrig, "RETRIG", Colours::mod),
      view (p, i == 0 ? Pid::l1Shape : Pid::l2Shape),
      rate (p, i == 0 ? Pid::l1Rate : Pid::l2Rate, "Rate", i == 0 ? dsp::dstLfo1Rate : dsp::dstLfo2Rate, Colours::mod)
{
}

LfoPanel::LfoPanel (AnodeAudioProcessor& p) : Panel ("LFO 1", Colours::mod), lfo1 (p, 0), lfo2 (p, 1)
{
    for (auto* u : { &lfo1, &lfo2 })
        for (juce::Component* c : std::initializer_list<juce::Component*> { &u->shape, &u->division, &u->sync, &u->retrig, &u->view, &u->rate })
            addAndMakeVisible (c);
}

void LfoPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    const int half = r.getHeight() / 2;

    for (auto* u : { &lfo1, &lfo2 })
    {
        auto area = r.removeFromTop (half);
        auto title = area.removeFromTop (kTitle + 4).reduced (0, 4);
        title.removeFromLeft (64);
        u->retrig.setBounds (title.removeFromRight (70));
        u->sync.setBounds (title.removeFromRight (60));
        title.removeFromRight (6);
        u->shape.setBounds (title);

        area.removeFromBottom (8);
        auto right = area.removeFromRight (92);
        area.removeFromRight (6);
        u->view.setBounds (area);
        u->division.setBounds (right.removeFromBottom (24).reduced (0, 1));
        u->rate.setBounds (right);
    }
}

void LfoPanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    const int y = getHeight() / 2;
    g.setColour (Colours::mod);
    g.fillRoundedRectangle (juce::Rectangle<float> (static_cast<float> (titleIndent), static_cast<float> (y) + 7.0f, 3.0f, 11.0f), 1.5f);
    g.setColour (Colours::text);
    g.setFont (uiFont (11.5f, true).withExtraKerningFactor (0.12f));
    g.drawText ("LFO 2", titleIndent + 8, y, 100, kTitle, juce::Justification::centredLeft);
}

void LfoPanel::refresh()
{
    for (auto* u : { &lfo1, &lfo2 })
    {
        u->view.refresh();
        u->rate.updateModulation();
        const bool synced = u->sync.getToggleState();
        u->division.setEnabled (synced);
        u->rate.setEnabled (! synced);
        u->rate.setAlpha (synced ? 0.4f : 1.0f);
        u->division.setAlpha (synced ? 1.0f : 0.4f);
    }
}

//==================================================================================================
MatrixPanel::Row::Row (AnodeAudioProcessor& p, int slot)
    : source (p, static_cast<Pid> (static_cast<int> (Pid::m1Src) + 3 * slot)),
      dest (p, static_cast<Pid> (static_cast<int> (Pid::m1Src) + 3 * slot + 1))
{
    const auto id = kParamIds[static_cast<int> (Pid::m1Src) + 3 * slot + 2];
    amount.setSliderStyle (juce::Slider::LinearBar);
    amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    amount.setMouseDragSensitivity (300);
    attachment = std::make_unique<APVTS::SliderAttachment> (p.apvts, id, amount);
    amount.setDoubleClickReturnValue (true, 0.0);
    amount.setTooltip ("Modulation amount (double-click: 0)");
}

MatrixPanel::MatrixPanel (AnodeAudioProcessor& p) : Panel ("MOD MATRIX", Colours::mod)
{
    for (int s = 0; s < dsp::kNumModSlots; ++s)
    {
        rows.push_back (std::make_unique<Row> (p, s));
        addAndMakeVisible (rows.back()->source);
        addAndMakeVisible (rows.back()->dest);
        addAndMakeVisible (rows.back()->amount);
    }
}

void MatrixPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    r.removeFromTop (kTitle + 2);
    for (auto& row : rows)
    {
        auto line = r.removeFromTop (22).reduced (0, 1);
        line.removeFromLeft (16);
        row->source.setBounds (line.removeFromLeft (96));
        line.removeFromLeft (16);
        row->dest.setBounds (line.removeFromLeft (104));
        line.removeFromLeft (8);
        row->amount.setBounds (line);
    }
}

void MatrixPanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    g.setFont (uiFont (10.0f));
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto src = rows[i]->source.getBounds();
        g.setColour (Colours::dim);
        g.drawText (juce::String (static_cast<int> (i) + 1), 8, src.getY(), 14, src.getHeight(), juce::Justification::centredLeft);
        g.drawText (juce::String::fromUTF8 ("\xe2\x86\x92"), src.getRight(), src.getY(), 16, src.getHeight(), juce::Justification::centred);
    }
}

//==================================================================================================
ThermionPanel::ThermionPanel (AnodeAudioProcessor& p)
    : Panel ({}, Colours::thermion), processor (p),
      on (p, Pid::thOn, "THERMION", Colours::thermion),
      drive (p, Pid::thDrive, "Drive", -1, Colours::thermion),
      tape (p, Pid::thTape, "Tape", -1, Colours::thermion),
      bias (p, Pid::thBias, "Bias", -1, Colours::thermion, true),
      mix (p, Pid::thMix, "Mix", -1, Colours::thermion),
      oversampling (p, Pid::thOs), filter (p, Pid::thOsFilter)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &on, &drive, &tape, &bias, &mix, &oversampling, &filter })
        addAndMakeVisible (c);
    drive.slider.setTooltip ("12AX7 grid drive (Koren triode model). Output is loudness-matched.");
    tape.slider.setTooltip ("Jiles-Atherton tape hysteresis amount");
}

void ThermionPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    on.setBounds (r.removeFromTop (kTitle + 4).reduced (0, 4).withWidth (110));
    auto bottom = r.removeFromBottom (30).reduced (0, 4);
    oversampling.setBounds (bottom.removeFromLeft (52));
    bottom.removeFromLeft (6);
    filter.setBounds (bottom);
    row (r, drive, tape, bias, mix);
}

void ThermionPanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    g.setFont (uiFont (10.0f));
    g.setColour (Colours::dim);
    g.drawText ("latency " + juce::String (shownLatency) + " smp", getLocalBounds().reduced (10, 0).removeFromTop (kTitle + 4),
                juce::Justification::centredRight);
}

void ThermionPanel::refresh()
{
    const int latency = processor.getEngine().getLatencySamples();
    if (latency != shownLatency)
    {
        shownLatency = latency;
        repaint();
    }
}

//==================================================================================================
FxPanel::FxPanel (AnodeAudioProcessor& p)
    : Panel ("CHORUS"),
      mix (p, Pid::chMix, "Mix"), rate (p, Pid::chRate, "Rate"), depth (p, Pid::chDepth, "Depth"), width (p, Pid::width, "Width")
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &mix, &rate, &depth, &width })
        addAndMakeVisible (c);
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (6, 0);
    r.removeFromTop (kTitle);
    const int h = r.getHeight() / 2;
    row (r.removeFromTop (h), mix, rate);
    row (r, depth, width);
}

} // namespace anode::ui
