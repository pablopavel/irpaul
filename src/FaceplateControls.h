#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "FaceplateLook.h"

namespace faceplate
{

/** A knurled knob tied to one parameter, with its name and current value printed underneath.
    Drag up and down to turn it, double-click to reset it. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name, bool small = false);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::RangedAudioParameter& param;
    juce::String name;
    bool small;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
};

/** A raised button tied to an on/off parameter, drawn with an LED. */
class ParamToggle : public juce::TextButton
{
public:
    ParamToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text);

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

/** A 24-segment output meter: green, then yellow from -12 dB, red from -4 dB. */
class OutputMeter : public juce::Component, private juce::Timer
{
public:
    /** readPeak returns the highest absolute output sample since it was last called. */
    explicit OutputMeter (std::function<float()> readPeak);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    std::function<float()> readPeak;
    float shownDb = -100.0f, heldDb = -100.0f;
    int holdFrames = 0;
};

/** The speaker from the mock-up, drawn as a 12-inch driver in its basket, with the mic in front.
    `micPosition` runs from 0 (centre of the dust cap) to 1 (edge of the cone). */
class SpeakerView : public juce::Component
{
public:
    void setMic (float position, bool active);
    void paint (juce::Graphics&) override;
    void resized() override { cache = {}; }

private:
    void render (juce::Graphics&, float scale) const;
    juce::Image cache;
    float micPosition = 0.35f;
    bool micActive = false;
};

/** A small raised button with a triangle pointing left or right. */
class StepButton : public juce::Button
{
public:
    StepButton (const juce::String& name, bool pointsRight) : juce::Button (name), right (pointsRight) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool right;
};

/** One IR slot: its letter, the file name and a few facts, the first milliseconds of the waveform,
    pan and length knobs, and phase, align, load and clear buttons. */
class SlotCard : public juce::Component
{
public:
    SlotCard (juce::AudioProcessorValueTreeState& state, int slot);

    void setContents (const juce::String& name, const juce::String& info, std::vector<float> waveform, bool loaded);
    void setDropHighlight (bool on);

    std::function<void()> onLoad, onClear;
    std::function<void (int delta)> onStep;   // -1 previous, +1 next IR in the library list

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int slot;
    juce::String name, info;
    std::vector<float> waveform;
    bool dropHighlight = false;

    Knob pan, length;
    ParamToggle phase, align;
    StepButton previous { "Previous IR", false }, next { "Next IR", true };
    juce::TextButton load { "Load" }, clear { "Clear" };
    juce::Rectangle<float> tagArea, textArea, waveArea;
};

/** A row in the library list: the IR's name and pack, a mark if it is in slot A or B, and
    buttons to load it into either slot. */
class LibraryRow : public juce::Component
{
public:
    explicit LibraryRow (juce::ListBox& owner);

    void set (int row, const juce::String& name, const juce::String& pack, bool inA, bool inB, bool selected, bool favourite);
    std::function<void (int row, int slot)> onLoad;
    std::function<void (int row)> onFavourite;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::ListBox& owner;
    int row = -1;
    juce::String name, pack;
    bool inA = false, inB = false, selected = false, favourite = false;
    juce::TextButton toA { "A" }, toB { "B" };
    juce::Rectangle<float> starArea;
};

} // namespace faceplate
