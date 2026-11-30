#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The hardware look from the mock-up: a charcoal faceplate, knurled knobs with machined caps,
    raised buttons with LEDs, and dark recessed wells. */
namespace faceplate
{
    namespace colour
    {
        const juce::Colour background { 0xff111213 }, plate { 0xff202123 }, panel { 0xff18191a }, well { 0xff0b0c0c },
                           ink { 0xffece6d8 }, mute { 0xff9d988d }, red { 0xffe8492f }, green { 0xff8fd694 },
                           yellow { 0xffe8c84f }, highlight { 0x12ffffff };
    }

    /** Panel lettering. The mock-up uses Barlow Condensed; Bahnschrift ships with Windows 10 and later. */
    juce::FontOptions panelFont (float height, bool bold = true);
    juce::FontOptions bodyFont (float height);

    /** A button with this property set to true draws an LED that lights when the button is on. */
    inline const juce::Identifier ledProperty { "faceplateLed" };

    class Look : public juce::LookAndFeel_V4
    {
    public:
        Look();

        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float pos,
                               float startAngle, float endAngle, juce::Slider&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float pos,
                               float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
        void drawComboBox (juce::Graphics&, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
        void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
        juce::Font getPopupMenuFont() override;
    };

    /** Brushed charcoal plate with a dark edge. */
    void paintPlate (juce::Graphics&, juce::Rectangle<float> area);

    /** A slotted screw head. */
    void paintScrew (juce::Graphics&, juce::Point<float> centre, float angleDegrees);

    /** A recessed area: near-black with a shadow along the top. */
    void paintWell (juce::Graphics&, juce::Rectangle<float> area);

    /** An engraved line: black with a faint highlight beside it. */
    void paintGroove (juce::Graphics&, juce::Line<float> line);

    /** Uppercase section title in the muted silkscreen colour. */
    void paintSectionTitle (juce::Graphics&, juce::Rectangle<float> area, const juce::String& text);
}
