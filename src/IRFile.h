#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

namespace irpaul
{

/** A mono impulse response read from disk, at the file's own sample rate. */
struct IRFile
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 0.0;
    juce::String error;   // empty on success

    bool ok() const { return error.isEmpty(); }
};

/** Reads a WAV, AIFF or FLAC IR. Stereo files are summed to mono, and anything longer than
    maxSeconds is cut. Never throws; on failure `error` says why in plain words. */
IRFile readIRFile (const juce::File& file, double maxSeconds = 2.0);

/** File extensions IRPaul accepts, as a pattern for file choosers. */
inline const char* irFilePattern() { return "*.wav;*.aif;*.aiff;*.flac"; }

} // namespace irpaul
