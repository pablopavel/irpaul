#include "FaceplateControls.h"

namespace faceplate
{

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& knobName, bool isSmall)
    : param (*state.getParameter (paramId)), name (knobName), small (isSmall)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (small ? 160 : 200);
    slider.setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
    slider.setTitle (name);
    slider.onValueChange = [this] { repaint(); };
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    const int text = small ? 26 : 34;
    const int size = juce::jmin (getWidth(), getHeight() - text);
    slider.setBounds (juce::Rectangle<int> (size, size).withCentre ({ getWidth() / 2, size / 2 }));
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().withTop ((float) slider.getBottom());
    const float nameHeight = small ? 13.0f : 17.0f;
    g.setColour (colour::ink);
    g.setFont (juce::Font (panelFont (small ? 12.5f : 14.5f)).withExtraKerningFactor (0.08f));
    g.drawText (name.toUpperCase(), r.removeFromTop (nameHeight), juce::Justification::centred, false);
    g.setColour (colour::mute);
    g.setFont (bodyFont (small ? 11.5f : 13.0f));
    g.drawText (param.getCurrentValueAsText(), r.removeFromTop (nameHeight), juce::Justification::centred, false);
}

//==============================================================================
ParamToggle::ParamToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text)
    : juce::TextButton (text)
{
    setClickingTogglesState (true);
    getProperties().set (ledProperty, true);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *this);
}

//==============================================================================
OutputMeter::OutputMeter (std::function<float()> peak) : readPeak (std::move (peak))
{
    startTimerHz (30);
}

void OutputMeter::timerCallback()
{
    const float db = juce::Decibels::gainToDecibels (readPeak(), -100.0f);
    shownDb = juce::jmax (db, shownDb - 1.5f);           // falls back at about 45 dB a second
    if (db >= heldDb || --holdFrames <= 0)
    {
        heldDb = db;
        holdFrames = 30;                                 // the number holds for a second
    }
    repaint();
}

void OutputMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto top = r.removeFromTop (18.0f);
    g.setFont (bodyFont (13.0f));
    g.setColour (colour::mute);
    g.drawText ("Output", top, juce::Justification::centredLeft, false);
    g.drawText (heldDb <= -99.0f ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92\xe2\x88\x9e dB"))
                                 : (heldDb > 0.0f ? "+" : "") + juce::String (heldDb, 1) + " dB",
                top, juce::Justification::centredRight, false);
    r.removeFromTop (4.0f);

    const auto track = r.withHeight (juce::jmin (12.0f, r.getHeight()));
    paintWell (g, track);
    const int segments = 24;
    const int lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (shownDb + 48.0f) / 48.0f) * segments);
    const auto inner = track.reduced (2.0f);
    const float w = (inner.getWidth() - 2.0f * (segments - 1)) / segments;
    for (int i = 0; i < segments; ++i)
    {
        const auto seg = juce::Rectangle<float> (inner.getX() + i * (w + 2.0f), inner.getY(), w, inner.getHeight());
        juce::Colour on = i >= 21 ? colour::red : i >= 17 ? colour::yellow : colour::green;
        g.setColour (i < lit ? on : juce::Colour (0xff1c231d));
        g.fillRect (seg);
    }
}

//==============================================================================
void SpeakerView::setMic (float position, bool active)
{
    micPosition = position;
    micActive = active;
    cache = {};
    repaint();
}

void SpeakerView::paint (juce::Graphics& g)
{
    const float size = (float) juce::jmin (getWidth(), getHeight());
    if (size < 10.0f)
        return;

    const float scale = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()) != nullptr
                            ? (float) juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())->scale : 1.0f;
    const int px = juce::roundToInt (size * scale);
    if (! cache.isValid() || cache.getWidth() != px)
    {
        cache = juce::Image (juce::Image::ARGB, px, px, true);
        juce::Graphics ig (cache);
        render (ig, (float) px / 300.0f);
    }
    g.drawImage (cache, juce::Rectangle<float> (size, size).withCentre (getLocalBounds().toFloat().getCentre()));
}

void SpeakerView::render (juce::Graphics& g, float s) const
{
    // Drawn on a 300 x 300 grid, as in the mock-up, then scaled.
    g.addTransform (juce::AffineTransform::scale (s));
    const juce::Point<float> c (150.0f, 150.0f);
    auto circle = [&c] (float r) { return juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c); };
    auto radial = [&g] (juce::Point<float> centre, float radius, std::initializer_list<std::pair<double, juce::uint32>> stops) {
        juce::ColourGradient grad (juce::Colour (stops.begin()->second), centre, juce::Colour ((stops.end() - 1)->second),
                                   centre.translated (radius, 0.0f), true);
        for (auto& st : stops)
            grad.addColour (st.first, juce::Colour (st.second));
        g.setGradientFill (grad);
    };

    // Basket and mounting holes
    radial ({ 120.0f, 105.0f }, 175.0f, { { 0.0, 0xff4a4b4e }, { 0.7, 0xff26272a }, { 1.0, 0xff0f1011 } });
    g.fillEllipse (circle (149.0f));
    g.setColour (juce::Colours::black);
    g.drawEllipse (circle (149.0f), 2.0f);
    for (int i = 0; i < 8; ++i)
    {
        const float a = juce::MathConstants<float>::pi * (i / 4.0f + 0.125f);
        const auto hole = juce::Rectangle<float> (9.0f, 9.0f).withCentre (c + juce::Point<float> (142.0f * std::cos (a), 142.0f * std::sin (a)));
        g.setColour (juce::Colour (0xff050505));
        g.fillEllipse (hole);
        g.setColour (juce::Colour (0xff555555));
        g.drawEllipse (hole, 0.8f);
    }

    // Surround
    g.setColour (juce::Colour (0xff070707));
    g.fillEllipse (circle (137.0f));
    radial (c, 136.0f, { { 0.0, 0xff0c0c0c }, { 0.89, 0xff0c0c0c }, { 0.925, 0xff3b3936 }, { 0.955, 0xff1e1d1c }, { 1.0, 0xff090909 } });
    g.fillEllipse (circle (136.0f));

    // Paper cone with its ribs and a soft sheen
    radial ({ 118.0f, 108.0f }, 150.0f, { { 0.0, 0xff55504a }, { 0.45, 0xff2f2b27 }, { 1.0, 0xff141210 } });
    g.fillEllipse (circle (122.0f));
    {
        juce::Random grain (4);
        juce::Graphics::ScopedSaveState state (g);
        juce::Path cone;
        cone.addEllipse (circle (122.0f));
        g.reduceClipRegion (cone);
        for (int i = 0; i < 2600; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (grain.nextFloat() * 0.35f));
            g.fillRect (grain.nextFloat() * 300.0f, grain.nextFloat() * 300.0f, 0.8f, 0.8f);
        }
    }
    for (float r = 48.0f; r < 118.0f; r += 10.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (circle (r), 1.6f);
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.drawEllipse (circle (r + 1.6f), 1.0f);
    }
    radial ({ 105.0f, 90.0f }, 135.0f, { { 0.0, 0x17ffffff }, { 1.0, 0x00ffffff } });
    g.fillEllipse (circle (122.0f));

    // Dust cap
    g.setColour (juce::Colour (0x990b0a09));
    g.fillEllipse (circle (37.0f));
    radial ({ 137.0f, 138.0f }, 40.0f, { { 0.0, 0xff6e675f }, { 0.6, 0xff34302c }, { 1.0, 0xff151311 } });
    g.fillEllipse (circle (34.0f));

    // Mic, side-on from above: body running off to the right, grille over the speaker.
    const float x = 150.0f + micPosition * 104.0f;
    juce::Graphics::ScopedSaveState state (g);
    g.beginTransparencyLayer (micActive ? 1.0f : 0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (44.0f, 40.0f).withCentre ({ x + 7.0f, 158.0f }));
    juce::ColourGradient body (juce::Colour (0xff2a2a2a), 0.0f, 139.0f, juce::Colour (0xff151515), 0.0f, 161.0f, false);
    body.addColour (0.35, juce::Colour (0xff6a6a6a));
    body.addColour (0.6, juce::Colour (0xff3a3a3a));
    g.setGradientFill (body);
    g.fillRect (x, 139.0f, 300.0f - x, 22.0f);
    const juce::Point<float> head (x, 150.0f);
    juce::ColourGradient grille (juce::Colour (0xffb8b8b8), head.translated (-4.0f, -5.0f), juce::Colour (0xff4a4a4a), head.translated (16.0f, 0.0f), true);
    g.setGradientFill (grille);
    g.fillEllipse (juce::Rectangle<float> (38.0f, 38.0f).withCentre (head));
    {
        juce::Graphics::ScopedSaveState meshState (g);
        juce::Path mesh;
        mesh.addEllipse (juce::Rectangle<float> (31.0f, 31.0f).withCentre (head));
        g.reduceClipRegion (mesh);
        g.setColour (juce::Colour (0xff2a2a2a));
        g.fillPath (mesh);
        g.setColour (juce::Colour (0xff0a0a0a));
        for (float my = head.y - 16.0f; my < head.y + 16.0f; my += 3.0f)
            for (float mx = head.x - 16.0f; mx < head.x + 16.0f; mx += 3.0f)
                g.fillEllipse (mx + 0.6f, my + 0.6f, 1.8f, 1.8f);
    }
    g.endTransparencyLayer();
}

//==============================================================================
void StepButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    getLookAndFeel().drawButtonBackground (g, *this, {}, highlighted, down);
    auto r = getLocalBounds().toFloat().withTrimmedBottom (2.0f);
    if (down)
        r = r.translated (0.0f, 1.0f);
    const auto c = r.getCentre();
    juce::Path arrow;
    if (right) arrow.addTriangle (c.x - 4.0f, c.y - 5.5f, c.x - 4.0f, c.y + 5.5f, c.x + 5.0f, c.y);
    else       arrow.addTriangle (c.x + 4.0f, c.y - 5.5f, c.x + 4.0f, c.y + 5.5f, c.x - 5.0f, c.y);
    g.setColour (colour::ink.withAlpha (isEnabled() ? 1.0f : 0.4f));
    g.fillPath (arrow);
}

namespace
{
    juce::Path starShape (juce::Rectangle<float> box)
    {
        juce::Path star;
        star.addStar (box.getCentre(), 5, box.getWidth() * 0.2f, box.getWidth() * 0.48f, 0.0f);
        return star;
    }
}

//==============================================================================
SlotCard::SlotCard (juce::AudioProcessorValueTreeState& state, int slotIndex)
    : slot (slotIndex),
      pan (state, slotIndex == 0 ? "panA" : "panB", "Pan", true),
      length (state, slotIndex == 0 ? "lengthA" : "lengthB", "Length", true),
      phase (state, slotIndex == 0 ? "phaseA" : "phaseB", "Phase"),
      align (state, slotIndex == 0 ? "alignA" : "alignB", "Align")
{
    phase.setTooltip ("Flip polarity, to fix phase between two mics");
    align.setTooltip ("Trim silence before the sound starts");
    load.onClick = [this] { if (onLoad) onLoad(); };
    clear.onClick = [this] { if (onClear) onClear(); };
    previous.onClick = [this] { if (onStep) onStep (-1); };
    next.onClick = [this] { if (onStep) onStep (1); };
    previous.setTooltip ("Load the previous IR in the library list");
    next.setTooltip ("Load the next IR in the library list");
    for (auto* c : std::initializer_list<juce::Component*> { &pan, &length, &phase, &align, &previous, &next, &load, &clear })
        addAndMakeVisible (c);
}

void SlotCard::setContents (const juce::String& newName, const juce::String& newInfo, std::vector<float> newWave, bool loaded)
{
    name = newName;
    info = newInfo;
    waveform = std::move (newWave);
    clear.setEnabled (loaded);
    repaint();
}

void SlotCard::setDropHighlight (bool on)
{
    if (dropHighlight != on)
    {
        dropHighlight = on;
        repaint();
    }
}

void SlotCard::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto buttons = r.removeFromBottom (30);
    r.removeFromBottom (8);

    auto knobs = r.removeFromRight (112);
    pan.setBounds (knobs.removeFromLeft (56));
    length.setBounds (knobs);
    r.removeFromRight (8);

    tagArea = r.removeFromTop (44).toFloat();
    textArea = tagArea.withTrimmedLeft (40.0f);
    tagArea = tagArea.withWidth (30.0f).withHeight (30.0f);
    r.removeFromTop (6);
    waveArea = r.toFloat();

    // Phase, Align, then previous and next together, then Load and Clear.
    const int step = 30, gap = 6;
    const int w = (buttons.getWidth() - 2 * step - 2 - 4 * gap) / 4;
    phase.setBounds (buttons.removeFromLeft (w));     buttons.removeFromLeft (gap);
    align.setBounds (buttons.removeFromLeft (w));     buttons.removeFromLeft (gap);
    previous.setBounds (buttons.removeFromLeft (step)); buttons.removeFromLeft (2);
    next.setBounds (buttons.removeFromLeft (step));   buttons.removeFromLeft (gap);
    load.setBounds (buttons.removeFromLeft (w));      buttons.removeFromLeft (gap);
    clear.setBounds (buttons);
}

void SlotCard::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (colour::panel);
    g.fillRect (bounds);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.65f), 0.0f, 0.0f, juce::Colours::transparentBlack, 0.0f, 5.0f, false));
    g.fillRect (bounds.withHeight (5.0f));
    g.setColour (juce::Colours::black);
    g.drawRect (bounds, 1.0f);
    if (dropHighlight)
    {
        juce::Path outline;
        outline.addRectangle (bounds.reduced (2.0f));
        juce::Path dashed;
        const float dashes[] = { 6.0f, 4.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (colour::ink);
        g.fillPath (dashed);
    }

    // Slot letter: A in cream, B in red.
    g.setColour (slot == 0 ? colour::ink : colour::red);
    g.fillRect (tagArea);
    g.setColour (slot == 0 ? juce::Colour (0xff111111) : juce::Colours::white);
    g.setFont (panelFont (21.0f));
    g.drawText (slot == 0 ? "A" : "B", tagArea, juce::Justification::centred, false);

    auto text = textArea;
    g.setColour (colour::ink);
    g.setFont (bodyFont (14.0f));
    g.drawText (name, text.removeFromTop (16.0f), juce::Justification::centredLeft, true);
    g.setColour (colour::mute);
    g.setFont (bodyFont (12.5f));
    g.drawFittedText (info, text.toNearestInt(), juce::Justification::topLeft, 2, 1.0f);

    // The first milliseconds of the IR as it plays.
    paintWell (g, waveArea);
    const float mid = waveArea.getCentreY();
    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.drawHorizontalLine ((int) mid, waveArea.getX(), waveArea.getRight());
    if (! waveform.empty())
    {
        float peak = 1e-9f;
        for (auto v : waveform) peak = juce::jmax (peak, std::abs (v));
        juce::Path p;
        const int columns = juce::jmax (2, (int) waveArea.getWidth());
        for (int col = 0; col < columns; ++col)
        {
            const auto idx = (size_t) juce::jmin ((int) waveform.size() - 1, col * (int) waveform.size() / columns);
            const juce::Point<float> pt { waveArea.getX() + (float) col, mid - waveform[idx] / peak * (waveArea.getHeight() * 0.43f) };
            if (col == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        g.setColour (slot == 0 ? colour::ink : colour::red);
        g.strokePath (p, juce::PathStrokeType (1.3f));
    }
    else
    {
        g.setColour (colour::mute);
        g.setFont (bodyFont (12.5f));
        g.drawText ("Drop a WAV here, or pick one from the library", waveArea, juce::Justification::centred, true);
    }
}

//==============================================================================
LibraryRow::LibraryRow (juce::ListBox& list) : owner (list)
{
    toA.onClick = [this] { if (onLoad) onLoad (row, 0); };
    toB.onClick = [this] { if (onLoad) onLoad (row, 1); };
    toA.setTooltip ("Load into slot A");
    toB.setTooltip ("Load into slot B");
    addAndMakeVisible (toA);
    addAndMakeVisible (toB);
}

void LibraryRow::set (int newRow, const juce::String& newName, const juce::String& newPack, bool a, bool b, bool isSelected, bool isFavourite)
{
    favourite = isFavourite;
    row = newRow;
    name = newName;
    pack = newPack;
    inA = a;
    inB = b;
    selected = isSelected;
    repaint();
}

void LibraryRow::resized()
{
    auto r = getLocalBounds().reduced (6, 5);
    toB.setBounds (r.removeFromRight (32));
    r.removeFromRight (6);
    toA.setBounds (r.removeFromRight (32));
    r.removeFromRight (4);
    starArea = r.removeFromRight (24).toFloat().withSizeKeepingCentre (18.0f, 18.0f);
}

void LibraryRow::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    if (selected)
        g.fillAll (colour::ink.withAlpha (0.1f));
    g.setColour (juce::Colour (0xff1b1c1d));
    g.drawHorizontalLine (getHeight() - 1, 0.0f, r.getRight());
    if (inA) { g.setColour (colour::ink); g.fillRect (0.0f, 0.0f, 3.0f, r.getHeight()); }
    if (inB) { g.setColour (colour::red); g.fillRect (inA ? 4.0f : 0.0f, 0.0f, 3.0f, r.getHeight()); }

    const auto star = starShape (starArea);
    if (favourite)
    {
        g.setColour (colour::yellow);
        g.fillPath (star);
    }
    else
    {
        g.setColour (colour::mute.withAlpha (0.6f));
        g.strokePath (star, juce::PathStrokeType (1.2f));
    }

    auto text = r.withTrimmedLeft (10.0f).withRight (starArea.getX() - 4.0f);
    g.setColour (colour::ink);
    g.setFont (bodyFont (14.0f));
    g.drawText (name, text.removeFromTop (r.getHeight() * 0.55f), juce::Justification::bottomLeft, true);
    g.setColour (colour::mute);
    g.setFont (bodyFont (12.5f));
    g.drawText (pack, text, juce::Justification::topLeft, true);
}

void LibraryRow::mouseDown (const juce::MouseEvent& e)
{
    if (starArea.expanded (4.0f).contains (e.position))
    {
        if (onFavourite)
            onFavourite (row);
        return;
    }
    owner.selectRowsBasedOnModifierKeys (row, e.mods, false);
    owner.grabKeyboardFocus();   // so the arrow keys and Enter work in the list
}

void LibraryRow::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (starArea.expanded (4.0f).contains (e.position))
        return;
    if (onLoad)
        onLoad (row, e.mods.isShiftDown() ? 1 : 0);
}

} // namespace faceplate
