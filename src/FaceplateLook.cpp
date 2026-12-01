#include "FaceplateLook.h"
#include "IRPaulAssets.h"

namespace faceplate
{

namespace
{
    // Barlow Condensed, loaded once from the plugin binary and shared while any IRPaul window is open.
    struct Typefaces
    {
        juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (IRPaulAssets::BarlowCondensedMedium_ttf,
                                                                              (size_t) IRPaulAssets::BarlowCondensedMedium_ttfSize);
        juce::Typeface::Ptr semiBold = juce::Typeface::createSystemTypefaceFor (IRPaulAssets::BarlowCondensedSemiBold_ttf,
                                                                                (size_t) IRPaulAssets::BarlowCondensedSemiBold_ttfSize);
        juce::Typeface::Ptr bold = juce::Typeface::createSystemTypefaceFor (IRPaulAssets::BarlowCondensedBold_ttf,
                                                                            (size_t) IRPaulAssets::BarlowCondensedBold_ttfSize);
    };
}

juce::FontOptions panelFont (float height, bool bold)
{
    // Sized by the em, as CSS sizes text, so the mock-up's pixel sizes carry over.
    const juce::SharedResourcePointer<Typefaces> faces;
    return juce::FontOptions (bold ? faces->semiBold : faces->medium).withPointHeight (height);
}

juce::FontOptions logoFont (float height)
{
    const juce::SharedResourcePointer<Typefaces> faces;
    return juce::FontOptions (faces->bold).withPointHeight (height);
}

struct Look::Fonts { juce::SharedResourcePointer<Typefaces> faces; };

juce::FontOptions bodyFont (float height) { return juce::FontOptions (height); }

namespace
{
    // The machined cap's conic shading from the mock-up: light and dark bands around the rim.
    juce::Colour capShade (float turn)
    {
        static const std::pair<float, juce::uint32> stops[] = {
            { 0.0f, 0xff8a8a8a }, { 0.12f, 0xffe2e2e2 }, { 0.25f, 0xff808080 }, { 0.37f, 0xffd4d4d4 }, { 0.5f, 0xff7c7c7c },
            { 0.62f, 0xffdedede }, { 0.75f, 0xff7f7f7f }, { 0.87f, 0xffd0d0d0 }, { 1.0f, 0xff8a8a8a } };
        for (size_t i = 1; i < std::size (stops); ++i)
            if (turn <= stops[i].first)
            {
                const float t = (turn - stops[i - 1].first) / (stops[i].first - stops[i - 1].first);
                return juce::Colour (stops[i - 1].second).interpolatedWith (juce::Colour (stops[i].second), t);
            }
        return juce::Colour (stops[0].second);
    }

    juce::Point<float> polar (juce::Point<float> c, float radius, float angle)
    {
        // JUCE's rotary angles run clockwise from 12 o'clock.
        return { c.x + radius * std::sin (angle), c.y - radius * std::cos (angle) };
    }
}

Look::Look() : fonts (std::make_unique<Fonts>())
{
    using namespace colour;
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::Label::textColourId, ink);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1b1b1b));
    setColour (juce::TextEditor::backgroundColourId, well);
    setColour (juce::TextEditor::textColourId, ink);
    setColour (juce::TextEditor::highlightColourId, ink.withAlpha (0.25f));
    setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
    setColour (juce::TextEditor::focusedOutlineColourId, red);
    setColour (juce::CaretComponent::caretColourId, ink);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::arrowColourId, ink);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, ink);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff111111));
    setColour (juce::ListBox::backgroundColourId, well);
    setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff3a3b3e));
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, panel);
    setColour (juce::TooltipWindow::textColourId, ink);
}

Look::~Look() = default;

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                             float startAngle, float endAngle, juce::Slider& slider)
{
    const auto box = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float size = juce::jmin (box.getWidth(), box.getHeight());
    const auto c = box.getCentre();
    const float r = size * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float alpha = slider.isEnabled() ? 1.0f : 0.4f;

    // Scale ticks: 11 marks, every fifth one longer.
    for (int i = 0; i <= 10; ++i)
    {
        const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
        g.setColour (colour::ink.withAlpha (0.7f * alpha));
        g.drawLine (juce::Line<float> (polar (c, r * 0.86f, a), polar (c, r * (i % 5 == 0 ? 0.74f : 0.79f), a)),
                    i % 5 == 0 ? 1.6f : 1.0f);
    }

    // Knurled skirt with a drop shadow.
    const float skirt = r * 0.69f;
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillEllipse (juce::Rectangle<float> (skirt * 2.0f, skirt * 2.0f).withCentre (c.translated (0.0f, size * 0.05f)).expanded (size * 0.02f));
    for (int i = 0; i < 72; ++i)
    {
        juce::Path wedge;
        wedge.addPieSegment (juce::Rectangle<float> (skirt * 2.0f, skirt * 2.0f).withCentre (c),
                             juce::degreesToRadians (i * 5.0f), juce::degreesToRadians ((i + 1) * 5.0f + 0.3f), 0.0f);
        g.setColour ((i % 2 == 0 ? juce::Colour (0xff121212) : juce::Colour (0xff2e2e2e)).withMultipliedAlpha (alpha));
        g.fillPath (wedge);
    }
    g.setColour (juce::Colours::black);
    g.drawEllipse (juce::Rectangle<float> (skirt * 2.0f, skirt * 2.0f).withCentre (c), 1.0f);

    // Machined aluminium cap.
    const float cap = r * 0.45f;
    const auto capBox = juce::Rectangle<float> (cap * 2.0f, cap * 2.0f).withCentre (c);
    for (int i = 0; i < 48; ++i)
    {
        juce::Path slice;
        const float a0 = juce::MathConstants<float>::twoPi * (float) i / 48.0f;
        slice.addPieSegment (capBox, a0, a0 + juce::MathConstants<float>::twoPi / 48.0f + 0.02f, 0.0f);
        g.setColour (capShade ((float) i / 48.0f).withMultipliedAlpha (alpha));
        g.fillPath (slice);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.25f), c.x, capBox.getY(),
                                             juce::Colours::black.withAlpha (0.35f), c.x, capBox.getBottom(), false));
    g.fillEllipse (capBox);
    g.setColour (juce::Colours::black);
    g.drawEllipse (capBox, 1.0f);

    // Pointer: a cream line on the skirt.
    juce::Path pointer;
    const float pw = juce::jmax (2.0f, size * 0.036f), pl = skirt * 0.4f;
    pointer.addRectangle (-pw * 0.5f, -skirt + 1.0f, pw, pl);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (c));
    g.setColour (juce::Colours::black);
    g.strokePath (pointer, juce::PathStrokeType (1.0f));
    g.setColour (colour::ink.withAlpha (alpha));
    g.fillPath (pointer);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                             float, float, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, pos, 0, 0, style, slider);
        return;
    }

    const float cy = (float) y + (float) height * 0.5f;
    const auto track = juce::Rectangle<float> ((float) x, cy - 3.0f, (float) width, 6.0f);
    g.setColour (juce::Colour (0xff060606));
    g.fillRect (track);
    g.setColour (colour::highlight);
    g.drawHorizontalLine ((int) track.getBottom(), track.getX(), track.getRight());

    const auto thumb = juce::Rectangle<float> (16.0f, juce::jmin (30.0f, (float) height)).withCentre ({ pos, cy });
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillRect (thumb.translated (0.0f, 2.0f));
    juce::ColourGradient metal (juce::Colour (0xff9a9a9a), thumb.getX(), cy, juce::Colour (0xff7a7a7a), thumb.getRight(), cy, false);
    metal.addColour (0.45, juce::Colour (0xffe8e8e8));
    g.setGradientFill (metal);
    g.fillRect (thumb);
    g.setColour (juce::Colours::black);
    g.drawRect (thumb, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawVerticalLine ((int) thumb.getCentreX(), thumb.getY() + 4.0f, thumb.getBottom() - 4.0f);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().withTrimmedBottom (2.0f);
    if (down)
        r = r.translated (0.0f, 1.0f);

    const bool lit = b.getToggleState() && ! (bool) b.getProperties()[ledProperty];
    const float alpha = b.isEnabled() ? 1.0f : 0.4f;

    g.setColour (juce::Colours::black.withAlpha (alpha));
    g.fillRect (r.translated (0.0f, down ? 1.0f : 2.0f));

    juce::Colour top (0xff36373a), bottom (0xff26272a);
    if (lit)                  { top = colour::ink; bottom = juce::Colour (0xffcfc8b8); }
    else if (highlighted)     { top = juce::Colour (0xff3e3f42); bottom = juce::Colour (0xff2c2d30); }
    g.setGradientFill (juce::ColourGradient (top.withMultipliedAlpha (alpha), 0.0f, r.getY(),
                                             bottom.withMultipliedAlpha (alpha), 0.0f, r.getBottom(), false));
    g.fillRect (r);
    g.setColour (juce::Colours::white.withAlpha (lit ? 0.3f : 0.11f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 1.0f, r.getRight() - 1.0f);
    g.setColour (juce::Colours::black);
    g.drawRect (r, 1.0f);
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    auto r = b.getLocalBounds().toFloat().withTrimmedBottom (2.0f);
    if (down)
        r = r.translated (0.0f, 1.0f);

    const bool led = (bool) b.getProperties()[ledProperty];
    const bool lit = b.getToggleState() && ! led;
    const float alpha = b.isEnabled() ? 1.0f : 0.4f;
    const auto font = juce::Font (panelFont (juce::jmin (15.0f, r.getHeight() * 0.5f))).withExtraKerningFactor (0.06f);
    const auto text = b.getButtonText().toUpperCase();

    if (led)
    {
        const float textWidth = juce::GlyphArrangement::getStringWidth (font, text);
        const float total = 7.0f + 7.0f + textWidth;
        auto ledBox = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getCentreX() - total * 0.5f + 3.5f, r.getCentreY() });
        if (b.getToggleState())
        {
            g.setColour (colour::red.withAlpha (0.45f * alpha));
            g.fillEllipse (ledBox.expanded (4.0f));
            g.setColour (colour::red.withAlpha (alpha));
        }
        else
            g.setColour (juce::Colour (0xff3a2622).withMultipliedAlpha (alpha));
        g.fillRect (ledBox);
        r = r.withTrimmedLeft (14.0f);
    }

    g.setFont (font);
    g.setColour ((lit ? juce::Colour (0xff1b1b1b) : colour::ink).withMultipliedAlpha (alpha));
    g.drawText (text, r, juce::Justification::centred, false);
}

void Look::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff36373a), 0.0f, 0.0f, juce::Colour (0xff26272a), 0.0f, r.getBottom(), false));
    g.fillRect (r);
    g.setColour (juce::Colours::white.withAlpha (0.11f));
    g.drawHorizontalLine (1, 1.0f, r.getRight() - 1.0f);
    g.setColour (juce::Colours::black);
    g.drawRect (r, 1.0f);

    juce::Path arrow;
    const float ax = r.getRight() - 16.0f, ay = r.getCentreY();
    arrow.addTriangle (ax - 5.0f, ay - 2.5f, ax + 5.0f, ay - 2.5f, ax, ay + 3.5f);
    g.setColour (colour::ink.withAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.fillPath (arrow);
}

juce::Font Look::getComboBoxFont (juce::ComboBox&) { return juce::Font (bodyFont (14.0f)); }

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 34, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void Look::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor&)
{
    paintWell (g, juce::Rectangle<int> (width, height).toFloat());
}

void Look::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.hasKeyboardFocus (true) ? colour::red : juce::Colours::black);
    g.drawRect (0, 0, width, height, 1);
}

juce::Font Look::getPopupMenuFont() { return juce::Font (bodyFont (14.0f)); }

void paintPlate (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff26272a), 0.0f, area.getY(), juce::Colour (0xff1c1d1f), 0.0f, area.getBottom(), false));
    g.fillRect (area);
    // Brushed finish: a faint line every third pixel.
    g.setColour (juce::Colours::white.withAlpha (0.02f));
    for (float y = area.getY(); y < area.getBottom(); y += 3.0f)
        g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRect (area.reduced (1.0f), 1.0f);
    g.setColour (juce::Colours::black);
    g.drawRect (area, 1.0f);
}

void paintScrew (juce::Graphics& g, juce::Point<float> c, float angleDegrees)
{
    const auto head = juce::Rectangle<float> (12.0f, 12.0f).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (head.expanded (1.0f).translated (0.0f, 1.0f));
    juce::ColourGradient metal (juce::Colour (0xffa8a8a8), head.getX() + 4.0f, head.getY() + 3.5f,
                                juce::Colour (0xff1d1d1d), head.getRight(), head.getBottom(), true);
    metal.addColour (0.6, juce::Colour (0xff4d4d4d));
    g.setGradientFill (metal);
    g.fillEllipse (head);
    juce::Path slot;
    slot.addRectangle (-4.0f, -1.0f, 8.0f, 2.0f);
    slot.applyTransform (juce::AffineTransform::rotation (juce::degreesToRadians (angleDegrees)).translated (c));
    g.setColour (juce::Colour (0xff151515));
    g.fillPath (slot);
}

void paintWell (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (colour::well);
    g.fillRect (area);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black, 0.0f, area.getY(), juce::Colours::transparentBlack, 0.0f, area.getY() + 5.0f, false));
    g.fillRect (area.withHeight (juce::jmin (5.0f, area.getHeight())));
    g.setColour (colour::highlight);
    g.drawHorizontalLine ((int) area.getBottom(), area.getX(), area.getRight());
}

void paintGroove (juce::Graphics& g, juce::Line<float> line)
{
    g.setColour (juce::Colours::black);
    g.drawLine (line, 1.0f);
    const bool vertical = std::abs (line.getStartX() - line.getEndX()) < 0.5f;
    g.setColour (colour::highlight);
    const auto offset = vertical ? juce::Point<float> (1.0f, 0.0f) : juce::Point<float> (0.0f, 1.0f);
    g.drawLine (juce::Line<float> (line.getStart() + offset, line.getEnd() + offset), 1.0f);
}

void paintSectionTitle (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text)
{
    g.setColour (colour::mute);
    g.setFont (juce::Font (panelFont (15.0f)).withExtraKerningFactor (0.1f));
    g.drawText (text.toUpperCase(), area, juce::Justification::centredLeft, true);
}

} // namespace faceplate
