#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace irpaul
{

/** Lengths at or above this mean "use the whole IR". */
constexpr double fullLengthMs = 2000.0;

/** How much is kept before the first sound when an IR's start is aligned. */
constexpr double alignPreRollMs = 0.1;

/** What a glance at an IR's waveform would tell you. */
struct IRInfo
{
    double lengthMs = 0.0;   // file length
    double onsetMs = 0.0;    // silence before the sound starts (first sample within 30 dB of the peak)
    double tailMs = 0.0;     // where the sound has died away (last sample within 60 dB of the peak)
};

IRInfo analyseIR (const juce::AudioBuffer<float>& ir, double sampleRate);

/** Returns a copy of a mono IR with its leading silence removed (if alignStart) and its tail
    cut to maxLengthMs with a short fade, so a room reflection or stray tail can be dropped.
    The result always holds at least one sample. */
juce::AudioBuffer<float> shapeIR (const juce::AudioBuffer<float>& ir, double sampleRate,
                                  bool alignStart, double maxLengthMs);

/** "142 ms" or "1.24 s". */
juce::String formatMs (double ms);

} // namespace irpaul
