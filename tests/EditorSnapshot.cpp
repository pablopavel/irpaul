// Builds the plugin's processor and editor directly (no plugin wrapper), loads a synthetic cab IR,
// sets some EQ, and saves a picture of the editor. It checks that the window paints with an IR
// loaded, and gives a picture to look at without opening a DAW.
//
// Usage: IRPaulEditorSnapshot <output.png>

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>

namespace
{
int fail (const juce::String& what)
{
    std::printf ("FAIL %s\n", what.toRawUTF8());
    return 1;
}

// A rough 4x12-like IR: decaying noise through a resonant low end and a falling top end.
juce::File writeTestIR (const juce::File& file, double rate)
{
    juce::AudioBuffer<float> b (1, (int) (0.2 * rate));
    juce::Random r (3);
    juce::dsp::IIR::Filter<float> body, top, top2;
    using AC = juce::dsp::IIR::Coefficients<float>;
    body.coefficients = AC::makePeakFilter (rate, 110.0f, 1.5f, 3.0f);
    top.coefficients = AC::makeLowPass (rate, 5000.0f, 0.9f);
    top2.coefficients = AC::makePeakFilter (rate, 2500.0f, 1.2f, 2.5f);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float x = (r.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-i / (0.004 * rate));
        b.setSample (0, i, top2.processSample (top.processSample (body.processSample (x))));
    }

    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
    auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (1).withBitsPerSample (24));
    if (writer != nullptr)
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return file;
}
}

int main (int argc, char** argv)
{
    if (argc < 2)
        return fail ("usage: IRPaulEditorSnapshot <output.png>");

    juce::ScopedJuceInitialiser_GUI gui;
    IRPaulProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    const auto ir = writeTestIR (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("IRPaul test 4x12.wav"), 48000.0);
    if (auto err = processor.loadSlot (0, ir); err.isNotEmpty())
        return fail ("could not load the test IR: " + err);
    if (processor.getSlotSpectrum (0).empty())
        return fail ("slot A has no response curve after loading");

    auto set = [&processor] (const char* id, float value) {
        auto* p = processor.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    set ("bell1Gain", 4.0f);
    set ("bell2Gain", -3.0f);

    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    {
        std::printf ("note no display, so the editor was not painted\n");
        ir.deleteFile();
        return 0;
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr)
        return fail ("the editor could not be created");

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    const juce::File png (juce::String::fromUTF8 (argv[1]));
    png.deleteFile();
    {
        juce::FileOutputStream stream (png);
        if (! stream.openedOk() || ! juce::PNGImageFormat().writeImageToStream (image, stream))
            return fail ("could not write " + png.getFullPathName());
    }
    std::printf ("ok   editor painted at %dx%d with an IR loaded, saved to %s\n",
                 image.getWidth(), image.getHeight(), png.getFullPathName().toRawUTF8());

    editor.reset();
    ir.deleteFile();
    return 0;
}
