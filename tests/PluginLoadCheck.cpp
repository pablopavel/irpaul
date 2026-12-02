// Loads the built IRPaul VST3 the way a DAW does: scan the bundle, create an instance, set a
// mono-in/stereo-out layout, play audio through it, save and restore its state, and open and
// close its window. A crash or failure here is what makes a DAW hide a plugin after scanning.
//
// Usage: IRPaulLoadCheck <path to IRPaul.vst3>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <cstdio>

namespace
{
int fail (const juce::String& what)
{
    std::printf ("FAIL %s\n", what.toRawUTF8());
    return 1;
}
}

int main (int argc, char** argv)
{
    if (argc < 2)
        return fail ("usage: IRPaulLoadCheck <path to IRPaul.vst3>");

    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File bundle (juce::String::fromUTF8 (argv[1]));
    if (! bundle.exists())
        return fail ("no plugin at " + bundle.getFullPathName());

    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> types;
    vst3.findAllTypesForFile (types, bundle.getFullPathName());
    if (types.isEmpty())
        return fail ("the scan found no plugin in " + bundle.getFullPathName());

    const auto& desc = *types[0];
    std::printf ("ok   scan: %s by %s, %s\n", desc.name.toRawUTF8(), desc.manufacturerName.toRawUTF8(), desc.version.toRawUTF8());

    juce::AudioPluginFormatManager formats;
    formats.addFormat (new juce::VST3PluginFormat());
    juce::String error;
    auto plugin = formats.createPluginInstance (desc, 48000.0, 512, error);
    if (plugin == nullptr)
        return fail ("could not create an instance: " + error);
    std::printf ("ok   instance created\n");

    // Mono in, stereo out is IRPaul's main layout; fall back to whatever the host default is.
    auto layout = plugin->getBusesLayout();
    if (! layout.inputBuses.isEmpty() && ! layout.outputBuses.isEmpty())
    {
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        if (! plugin->setBusesLayout (layout))
            std::printf ("note mono-in/stereo-out refused; using the default layout\n");
    }

    plugin->prepareToPlay (48000.0, 512);
    const int channels = juce::jmax (plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels());
    juce::AudioBuffer<float> buffer (channels, 512);
    juce::MidiBuffer midi;
    juce::Random random (1);
    for (int block = 0; block < 200; ++block)
    {
        buffer.clear();
        for (int i = 0; i < 512; ++i)
            buffer.setSample (0, i, random.nextFloat() * 0.5f - 0.25f);
        plugin->processBlock (buffer, midi);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < 512; ++i)
                if (! std::isfinite (buffer.getSample (ch, i)))
                    return fail ("output contains NaN or infinity");
    }
    std::printf ("ok   processed %d channels of audio\n", channels);

    // With no IR loaded the DI must come out unchanged, in 32-bit and in 64-bit hosts alike.
    // (A host sending 64-bit audio to a 32-bit-only plugin gets pure noise, so this must hold.)
    auto passesDI = [&] (auto sampleType) -> juce::String {
        using T = decltype (sampleType);
        juce::AudioBuffer<T> b (channels, 512);
        juce::Random r (2);
        double worst = 0.0;
        for (int block = 0; block < 100; ++block)
        {
            b.clear();
            std::vector<T> in (512);
            for (int i = 0; i < 512; ++i)
                b.setSample (0, i, in[(size_t) i] = (T) (r.nextFloat() * 0.5f - 0.25f));
            plugin->processBlock (b, midi);
            for (int ch = 0; ch < juce::jmin (2, plugin->getTotalNumOutputChannels()); ++ch)
                for (int i = 0; i < 512; ++i)
                    worst = std::max (worst, std::abs ((double) b.getSample (ch, i) - (double) in[(size_t) i]));
        }
        return worst < 1e-5 ? juce::String() : "the DI changed by up to " + juce::String (worst);
    };

    if (auto err = passesDI (0.0f); err.isNotEmpty())
        return fail ("32-bit: " + err);
    if (! plugin->supportsDoublePrecisionProcessing())
        return fail ("the plugin does not accept 64-bit audio");
    plugin->releaseResources();
    plugin->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    plugin->prepareToPlay (48000.0, 512);
    if (auto err = passesDI (0.0); err.isNotEmpty())
        return fail ("64-bit: " + err);
    plugin->releaseResources();
    plugin->setProcessingPrecision (juce::AudioProcessor::singlePrecision);
    plugin->prepareToPlay (48000.0, 512);
    std::printf ("ok   the DI passes through unchanged in 32-bit and 64-bit audio\n");

    juce::MemoryBlock state;
    plugin->getStateInformation (state);
    plugin->setStateInformation (state.getData(), (int) state.getSize());
    std::printf ("ok   state saved and restored (%d bytes)\n", (int) state.getSize());

    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (plugin->createEditorIfNeeded());
        if (editor == nullptr)
            return fail ("the plugin window could not be created");
        std::printf ("ok   window opened at %dx%d\n", editor->getWidth(), editor->getHeight());
        editor->setVisible (true);
        editor->repaint();
        plugin->editorBeingDeleted (editor.get());
        editor.reset();
    }
    else
        std::printf ("note no display, so the window was not opened\n");

    plugin->releaseResources();
    plugin.reset();
    std::printf ("\nPASSED: the VST3 loads like it would in a DAW\n");
    return 0;
}
