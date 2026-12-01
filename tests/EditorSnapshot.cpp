// Builds the plugin's processor and editor directly (no plugin wrapper), loads a synthetic cab IR,
// sets some EQ, and saves a picture of the editor. It checks that the window paints with an IR
// loaded, and gives a picture to look at without opening a DAW.
//
// Usage: IRPaulEditorSnapshot <output.png>

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "LibraryStore.h"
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
    juce::Random r (file.getFileName().hashCode());   // each file sounds a little different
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
    file.getParentDirectory().createDirectory();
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

    // A library of its own, with its own settings file, so the user's real library is never touched.
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("irpaul-snapshot");
    root.deleteRecursively();
    const auto settingsFolder = root.getChildFile ("settings").getFullPathName();
   #if JUCE_WINDOWS
    _putenv_s ("IRPAUL_SETTINGS_FOLDER", settingsFolder.toRawUTF8());
   #else
    setenv ("IRPAUL_SETTINGS_FOLDER", settingsFolder.toRawUTF8(), 1);
   #endif

    juce::ScopedJuceInitialiser_GUI gui;
    const auto packs = root.getChildFile ("IRs");
    for (auto name : { "Greenback 4x12/SM57 cap edge", "Greenback 4x12/SM57 cone", "Greenback 4x12/R121 cap edge",
                       "Alnico 2x12/57 edge", "Alnico 2x12/Condenser room" })
        writeTestIR (packs.getChildFile (juce::String (name) + ".wav"), 48000.0);

    juce::SharedResourcePointer<irpaul::LibraryStore> library;
    library->addFolder (packs);
    for (int i = 0; i < 100 && (library->isScanning() || library->getEntries().size() < 5); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    if (library->getEntries().size() != 5)
        return fail ("the test library scan found " + juce::String ((int) library->getEntries().size()) + " IRs, expected 5");
    library->setFavourite (packs.getChildFile ("Greenback 4x12/R121 cap edge.wav"), true);

    IRPaulProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    const auto ir = packs.getChildFile ("Greenback 4x12/SM57 cap edge.wav");
    if (auto err = processor.loadSlot (0, ir); err.isNotEmpty())
        return fail ("could not load the test IR: " + err);
    if (processor.getSlotSpectrum (0).empty())
        return fail ("slot A has no response curve after loading");
    processor.loadSlot (1, packs.getChildFile ("Alnico 2x12/57 edge.wav"));

    auto set = [&processor] (const char* id, float value) {
        auto* p = processor.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    set ("bell1Gain", 4.0f);
    set ("bell2Gain", -3.0f);

    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    {
        std::printf ("note no display, so the editor was not painted\n");
        root.deleteRecursively();
        return 0;
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr)
        return fail ("the editor could not be created");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);   // let change messages reach it

    // Play a second of noise at about -20 dBFS through it, so the live spectrum has something to show.
    {
        juce::AudioBuffer<float> audio (2, 512);
        juce::MidiBuffer midi;
        juce::Random noise (8);
        for (int blockIndex = 0; blockIndex < 94; ++blockIndex)
        {
            audio.clear();
            for (int i = 0; i < 512; ++i)
                audio.setSample (0, i, (noise.nextFloat() * 2.0f - 1.0f) * 0.17f);
            processor.processBlock (audio, midi);
            if (blockIndex % 3 == 0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
    }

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
    root.deleteRecursively();
    return 0;
}
