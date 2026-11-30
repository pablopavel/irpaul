#include "IRFile.h"

namespace irpaul
{

IRFile readIRFile (const juce::File& file, double maxSeconds)
{
    IRFile result;

    if (! file.existsAsFile())
    {
        result.error = "File not found: " + file.getFullPathName();
        return result;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        result.error = "Not a readable audio file: " + file.getFileName();
        return result;
    }

    if (reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
    {
        result.error = "The file is empty: " + file.getFileName();
        return result;
    }

    const auto maxSamples = (juce::int64) std::ceil (maxSeconds * reader->sampleRate);
    const int numSamples = (int) juce::jmin (reader->lengthInSamples, maxSamples);
    const int numChannels = (int) juce::jmax (1u, reader->numChannels);

    juce::AudioBuffer<float> all (numChannels, numSamples);
    reader->read (&all, 0, numSamples, 0, true, numChannels > 1);

    result.buffer.setSize (1, numSamples);
    result.buffer.clear();
    for (int ch = 0; ch < numChannels; ++ch)
        result.buffer.addFrom (0, 0, all, ch, 0, numSamples, 1.0f / (float) numChannels);

    result.sampleRate = reader->sampleRate;
    return result;
}

} // namespace irpaul
