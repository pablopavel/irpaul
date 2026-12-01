#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

/** The LCD-style response screen from the mock-up. It shows the loaded IRs' frequency response
    (dashed) and the response after the tone filters (solid), with four draggable points:
    L and H for the low and high cut, 1 and 2 for the body and presence bells.

    Drag a point to move it (bells move up and down for gain too), scroll on a bell to change its
    width, and double-click a point to reset it. Every change goes through the plugin's parameters
    as a gesture, so the host can record it as automation. */
class ResponseScreen : public juce::Component, private juce::Timer
{
public:
    explicit ResponseScreen (IRPaulProcessor&);
    ~ResponseScreen() override;

    /** Call when an IR is loaded, cleared or reshaped. */
    void refreshIR();

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum Band { lowCut, bell1, bell2, highCut, numBands };
    static constexpr int noBand = -1;

    struct Handle
    {
        juce::String name, label;
        juce::RangedAudioParameter* freq = nullptr;
        juce::RangedAudioParameter* gain = nullptr;   // bells only
        juce::RangedAudioParameter* q = nullptr;      // bells only
        std::unique_ptr<juce::ParameterAttachment> freqAtt, gainAtt, qAtt;
    };

    juce::Rectangle<float> plotArea() const;
    float xForHz (double hz) const;
    float yForDb (float db) const;
    float pixelsPerDb() const;
    float curveDbAt (double hz) const;
    juce::Point<float> handlePosition (int band) const;
    int findHandle (juce::Point<float> pos) const;
    juce::String readoutText() const;

    void recomputeEQ();
    void recomputeIR();

    // Live spectrum of the plugin's output, drawn in green as in the mock-up.
    void timerCallback() override;
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> ring = std::vector<float> ((size_t) fftSize), fftData = std::vector<float> ((size_t) fftSize * 2),
                       incoming = std::vector<float> (16384);
    int ringPos = 0, quietFrames = 0;
    std::vector<float> livePower;                  // per point on hz, smoothed over time
    std::vector<std::pair<int, int>> bandBins;     // FFT bins in a 1/6-octave band around each point
    double binsRate = 0.0;
    bool liveVisible = false;
    void attach (std::unique_ptr<juce::ParameterAttachment>& att, juce::RangedAudioParameter* p, bool reshapesIR);

    static float valueOf (const juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }

    IRPaulProcessor& processor;
    std::array<Handle, numBands> handles;
    std::array<std::unique_ptr<juce::ParameterAttachment>, 3> irWatchers;   // blend and both polarity switches

    const std::vector<double>& hz;
    std::vector<float> irDb, eqDb;
    bool anyIR = false, silent = false;

    int active = noBand;
    struct Drag { int band = noBand; juce::Point<float> start; double startHz = 0.0; float startDb = 0.0f; } drag;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResponseScreen)
};
