#include "IRTools.h"

namespace irpaul
{

IRInfo analyseIR (const juce::AudioBuffer<float>& ir, double sampleRate)
{
    IRInfo info;
    const int n = ir.getNumSamples();
    if (n == 0 || sampleRate <= 0.0)
        return info;

    const float* x = ir.getReadPointer (0);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
        peak = std::max (peak, std::abs (x[i]));

    info.lengthMs = 1000.0 * n / sampleRate;
    if (peak <= 0.0f)
        return info;

    const float onsetLevel = peak * 0.0316f;   // -30 dB
    const float tailLevel = peak * 0.001f;     // -60 dB

    int onset = 0;
    while (onset < n && std::abs (x[onset]) < onsetLevel)
        ++onset;

    int tail = n - 1;
    while (tail > 0 && std::abs (x[tail]) < tailLevel)
        --tail;

    info.onsetMs = 1000.0 * onset / sampleRate;
    info.tailMs = 1000.0 * (tail + 1) / sampleRate;
    return info;
}

juce::AudioBuffer<float> shapeIR (const juce::AudioBuffer<float>& ir, double sampleRate,
                                  bool alignStart, double maxLengthMs)
{
    const int n = ir.getNumSamples();
    juce::AudioBuffer<float> out (1, 1);
    out.clear();
    if (n == 0 || sampleRate <= 0.0)
        return out;

    int start = 0;
    if (alignStart)
    {
        const auto info = analyseIR (ir, sampleRate);
        const int onset = (int) std::round (info.onsetMs * sampleRate / 1000.0);
        start = juce::jmax (0, onset - (int) std::round (alignPreRollMs * sampleRate / 1000.0));
    }

    const int available = n - start;
    int length = available;
    if (maxLengthMs < fullLengthMs)
        length = juce::jlimit (1, available, (int) std::round (maxLengthMs * sampleRate / 1000.0));

    out.setSize (1, length);
    out.copyFrom (0, 0, ir, 0, start, length);

    if (length < available)
    {
        // Half-cosine fade over the last 10 ms (or a quarter of the IR if it is very short).
        const int fade = juce::jmax (1, juce::jmin (length / 4, (int) std::round (0.01 * sampleRate)));
        float* y = out.getWritePointer (0);
        for (int i = 0; i < fade; ++i)
            y[length - 1 - i] *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) fade);
    }
    return out;
}

juce::String formatMs (double ms)
{
    if (ms >= 1000.0)
        return juce::String (ms / 1000.0, 2) + " s";
    if (ms >= 10.0)
        return juce::String (juce::roundToInt (ms)) + " ms";
    return juce::String (ms, 1) + " ms";
}

} // namespace irpaul
