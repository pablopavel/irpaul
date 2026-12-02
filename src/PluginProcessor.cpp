#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ids
{
    const juce::String blend = "blend", panA = "panA", panB = "panB", phaseA = "phaseA", phaseB = "phaseB",
                       lowCut = "lowCut", highCut = "highCut",
                       bell1Freq = "bell1Freq", bell1Gain = "bell1Gain", bell1Q = "bell1Q",
                       bell2Freq = "bell2Freq", bell2Gain = "bell2Gain", bell2Q = "bell2Q",
                       mix = "mix", output = "output",
                       alignA = "alignA", alignB = "alignB", lengthA = "lengthA", lengthB = "lengthB",
                       levelMatch = "levelMatch";
}

namespace
{
    juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    }

    juce::String hz (float v, int)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    }

    juce::AudioParameterFloatAttributes withText (std::function<juce::String (float, int)> f, juce::String unit = {})
    {
        return juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (f)).withLabel (unit);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout IRPaulProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using B = juce::AudioParameterBool;
    using ID = juce::ParameterID;
    const auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; };
    const auto pan = [] (float v, int) {
        const int p = juce::roundToInt (v);
        return p == 0 ? juce::String ("Centre") : juce::String (std::abs (p)) + (p < 0 ? " L" : " R");
    };
    const auto db = [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; };
    const auto q = [] (float v, int) { return "Q " + juce::String (v, 2); };

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<F> (ID { ids::blend, 1 }, "Blend A/B", juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, withText (pct)));
    layout.add (std::make_unique<F> (ID { ids::panA, 1 }, "Pan A", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f, withText (pan)));
    layout.add (std::make_unique<F> (ID { ids::panB, 1 }, "Pan B", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f, withText (pan)));
    layout.add (std::make_unique<B> (ID { ids::phaseA, 1 }, "Phase flip A", false));
    layout.add (std::make_unique<B> (ID { ids::phaseB, 1 }, "Phase flip B", false));
    layout.add (std::make_unique<F> (ID { ids::lowCut, 1 }, "Low cut", logRange (irpaul::lowCutOffHz, 300.0f), 80.0f,
                                     withText ([] (float v, int i) { return v <= irpaul::lowCutOffHz + 0.5f ? juce::String ("Off") : hz (v, i); })));
    layout.add (std::make_unique<F> (ID { ids::highCut, 1 }, "High cut", logRange (2000.0f, irpaul::highCutOffHz), 9000.0f,
                                     withText ([] (float v, int i) { return v >= irpaul::highCutOffHz - 1.0f ? juce::String ("Off") : hz (v, i); })));
    layout.add (std::make_unique<F> (ID { ids::bell1Freq, 1 }, "Body freq", logRange (60.0f, 600.0f), 180.0f, withText (hz)));
    layout.add (std::make_unique<F> (ID { ids::bell1Gain, 1 }, "Body gain", juce::NormalisableRange<float> (-12.0f, 12.0f), 0.0f, withText (db)));
    layout.add (std::make_unique<F> (ID { ids::bell1Q, 1 }, "Body width (Q)", logRange (0.3f, 5.0f), 1.0f, withText (q)));
    layout.add (std::make_unique<F> (ID { ids::bell2Freq, 1 }, "Presence freq", logRange (1000.0f, 8000.0f), 3200.0f, withText (hz)));
    layout.add (std::make_unique<F> (ID { ids::bell2Gain, 1 }, "Presence gain", juce::NormalisableRange<float> (-12.0f, 12.0f), 0.0f, withText (db)));
    layout.add (std::make_unique<F> (ID { ids::bell2Q, 1 }, "Presence width (Q)", logRange (0.3f, 5.0f), 1.3f, withText (q)));
    layout.add (std::make_unique<F> (ID { ids::mix, 1 }, "Mix", juce::NormalisableRange<float> (0.0f, 100.0f), 100.0f, withText (pct)));
    layout.add (std::make_unique<F> (ID { ids::output, 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 12.0f), 0.0f, withText (db)));
    const auto len = [] (float v, int) { return v >= (float) irpaul::fullLengthMs - 0.5f ? juce::String ("Full") : irpaul::formatMs (v); };
    layout.add (std::make_unique<B> (ID { ids::alignA, 1 }, "Align start A", true));
    layout.add (std::make_unique<B> (ID { ids::alignB, 1 }, "Align start B", true));
    layout.add (std::make_unique<F> (ID { ids::lengthA, 1 }, "Length A", logRange (10.0f, (float) irpaul::fullLengthMs), (float) irpaul::fullLengthMs, withText (len)));
    layout.add (std::make_unique<F> (ID { ids::lengthB, 1 }, "Length B", logRange (10.0f, (float) irpaul::fullLengthMs), (float) irpaul::fullLengthMs, withText (len)));
    // Each IR: every IR is brought to the same loudness. Keep set balance: A and B get the same gain
    // (worked out from A), so mics captured together keep the levels they were recorded at.
    layout.add (std::make_unique<juce::AudioParameterChoice> (ID { ids::levelMatch, 1 }, "Level match",
                                                               juce::StringArray { "Each IR", "Keep set balance" }, 0));
    return layout;
}

IRPaulProcessor::IRPaulProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "IRPaul", createLayout())
{
    for (auto* id : { &ids::alignA, &ids::alignB, &ids::lengthA, &ids::lengthB, &ids::levelMatch })
        apvts.addParameterListener (*id, this);
}

IRPaulProcessor::~IRPaulProcessor()
{
    for (auto* id : { &ids::alignA, &ids::alignB, &ids::lengthA, &ids::lengthB, &ids::levelMatch })
        apvts.removeParameterListener (*id, this);
    cancelPendingUpdate();
}

void IRPaulProcessor::parameterChanged (const juce::String&, float)
{
    // May arrive on the audio thread during automation; the reshaping happens on the message thread.
    triggerAsyncUpdate();
}

void IRPaulProcessor::handleAsyncUpdate()
{
    for (int s = 0; s < irpaul::IREngine::numSlots; ++s)
        pushSlotToEngine (s);
    sendChangeMessage();
}

bool IRPaulProcessor::shapedSlot (int slot, juce::AudioBuffer<float>& shaped, double& rate)
{
    const bool align = apvts.getRawParameterValue (slot == 0 ? ids::alignA : ids::alignB)->load() > 0.5f;
    const double lengthMs = apvts.getRawParameterValue (slot == 0 ? ids::lengthA : ids::lengthB)->load();

    const juce::ScopedLock sl (slotLock);
    auto& r = raw[(size_t) slot];
    if (r.buffer.getNumSamples() == 0)
        return false;
    shaped = irpaul::shapeIR (r.buffer, r.sampleRate, align, lengthMs);
    rate = r.sampleRate;
    r.playedMs = 1000.0 * shaped.getNumSamples() / rate;
    return true;
}

bool IRPaulProcessor::keepsSetBalance() const
{
    return apvts.getRawParameterValue (ids::levelMatch)->load() > 0.5f;
}

void IRPaulProcessor::pushSlotToEngine (int slot)
{
    juce::AudioBuffer<float> shaped;
    double rate = 0.0;
    if (! shapedSlot (slot, shaped, rate))
        return;

    // Each IR is brought to the same loudness, unless the set's balance is kept: then slot B gets
    // slot A's gain, so the difference in level between them stays as it was recorded.
    float gain = irpaul::loudnessGain (shaped, rate);
    if (slot == 1 && keepsSetBalance())
    {
        juce::AudioBuffer<float> reference;
        double referenceRate = 0.0;
        if (shapedSlot (0, reference, referenceRate))
            gain = irpaul::loudnessGain (reference, referenceRate);
    }

    auto spectrum = irpaul::irSpectrum (shaped, rate, irpaul::responseFrequencies(), gain);
    const int previewSamples = juce::jmin (shaped.getNumSamples(), (int) std::ceil (0.01 * rate));
    std::vector<float> waveform (shaped.getReadPointer (0), shaped.getReadPointer (0) + previewSamples);
    {
        const juce::ScopedLock sl (slotLock);
        raw[(size_t) slot].spectrum = std::move (spectrum);
        raw[(size_t) slot].waveform = std::move (waveform);
        raw[(size_t) slot].gainDb = juce::Decibels::gainToDecibels (gain);
    }
    engine.loadIR (slot, std::move (shaped), rate, gain);
}

irpaul::Spectrum IRPaulProcessor::getSlotSpectrum (int slot) const
{
    const juce::ScopedLock sl (slotLock);
    return raw[(size_t) slot].spectrum;
}

std::vector<float> IRPaulProcessor::getSlotWaveform (int slot) const
{
    const juce::ScopedLock sl (slotLock);
    return raw[(size_t) slot].waveform;
}

IRPaulProcessor::SlotInfo IRPaulProcessor::getSlotInfo (int slot) const
{
    const juce::ScopedLock sl (slotLock);
    const auto& r = raw[(size_t) slot];
    return { r.buffer.getNumSamples() > 0, r.info, r.playedMs, r.gainDb, r.fromSong, r.missingName };
}

bool IRPaulProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk;
}

void IRPaulProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    setLatencySamples (0);

    // Some hosts prepare again while a song plays, with nothing changed. Rebuilding would cut off the
    // convolution's tail and click every time, so only rebuild for a new rate or a bigger block.
    samplesPerBlock = juce::jmax (1, samplesPerBlock);
    if (sampleRate == preparedRate && samplesPerBlock <= preparedBlock)
        return;
    preparedRate = sampleRate;
    preparedBlock = samplesPerBlock;

    engine.prepare (sampleRate, samplesPerBlock);
    mono.setSize (3, samplesPerBlock, false, true, false);
    fromDouble.setSize (juce::jmax (2, getTotalNumInputChannels(), getTotalNumOutputChannels()), samplesPerBlock, false, true, false);

    // The convolution resamples IRs to the session rate when they are loaded, so reload after a rate change.
    for (int s = 0; s < irpaul::IREngine::numSlots; ++s)
        pushSlotToEngine (s);
}

irpaul::EngineParams IRPaulProcessor::readParams() const
{
    auto v = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    irpaul::EngineParams p;
    p.blend = v (ids::blend) / 100.0f;
    p.panA = v (ids::panA) / 100.0f;
    p.panB = v (ids::panB) / 100.0f;
    p.phaseA = v (ids::phaseA) > 0.5f;
    p.phaseB = v (ids::phaseB) > 0.5f;
    p.lowCutHz = v (ids::lowCut);
    p.highCutHz = v (ids::highCut);
    p.bell1Hz = v (ids::bell1Freq); p.bell1Db = v (ids::bell1Gain); p.bell1Q = v (ids::bell1Q);
    p.bell2Hz = v (ids::bell2Freq); p.bell2Db = v (ids::bell2Gain); p.bell2Q = v (ids::bell2Q);
    p.mix = v (ids::mix) / 100.0f;
    p.outputDb = v (ids::output);
    return p;
}

void IRPaulProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOut = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels());

    // A host that sends audio before preparing the plugin (against the VST3 rules) still gets sound.
    if (preparedRate <= 0.0)
        prepareToPlay (getSampleRate() > 0.0 ? getSampleRate() : 48000.0, juce::jmax (n, getBlockSize()));

    if (mono.getNumSamples() < n)
        mono.setSize (3, n, false, false, true);   // only if the host breaks its block-size promise

    // Sum whatever comes in to mono; a stereo track still gets a single DI signal.
    auto* in = mono.getWritePointer (0);
    if (numIn == 0)
        juce::FloatVectorOperations::clear (in, n);
    else
    {
        juce::FloatVectorOperations::copy (in, buffer.getReadPointer (0), n);
        for (int ch = 1; ch < numIn; ++ch)
            juce::FloatVectorOperations::add (in, buffer.getReadPointer (ch), n);
        if (numIn > 1)
            juce::FloatVectorOperations::multiply (in, 1.0f / (float) numIn, n);
    }

    engine.setParams (readParams());
    auto* l = mono.getWritePointer (1);
    auto* r = mono.getWritePointer (2);
    engine.process (in, l, r, n);

    const auto rangeL = juce::FloatVectorOperations::findMinAndMax (l, n);
    const auto rangeR = juce::FloatVectorOperations::findMinAndMax (r, n);
    const float peak = juce::jmax (std::abs (rangeL.getStart()), std::abs (rangeL.getEnd()),
                                   std::abs (rangeR.getStart()), std::abs (rangeR.getEnd()));
    for (float seen = outputPeak.load(); peak > seen && ! outputPeak.compare_exchange_weak (seen, peak);) {}
    if (scopeActive.load())
        pushScope (l, r, n);

    if (numOut >= 2)
    {
        buffer.copyFrom (0, 0, l, n);
        buffer.copyFrom (1, 0, r, n);
        for (int ch = 2; ch < numOut; ++ch)
            buffer.clear (ch, 0, n);
    }
    else if (numOut == 1)
    {
        juce::FloatVectorOperations::add (l, r, n);
        juce::FloatVectorOperations::multiply (l, 0.5f, n);
        buffer.copyFrom (0, 0, l, n);
    }
}

void IRPaulProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi)
{
    // The engine works in 32-bit, which is plenty for a cab; this only converts the host's audio.
    const int n = buffer.getNumSamples(), channels = buffer.getNumChannels();
    if (fromDouble.getNumChannels() < channels || fromDouble.getNumSamples() < n)
        fromDouble.setSize (juce::jmax (channels, fromDouble.getNumChannels()), juce::jmax (n, fromDouble.getNumSamples()), false, false, true);

    juce::AudioBuffer<float> view (fromDouble.getArrayOfWritePointers(), channels, n);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < n; ++i)
            view.setSample (ch, i, (float) buffer.getSample (ch, i));

    processBlock (view, midi);

    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < n; ++i)
            buffer.setSample (ch, i, (double) view.getSample (ch, i));
}

void IRPaulProcessor::pushScope (const float* l, const float* r, int n)
{
    // Audio thread: no locks, no allocation. If the screen hasn't kept up, the newest samples are dropped.
    int start1, size1, start2, size2;
    scopeFifo.prepareToWrite (n, start1, size1, start2, size2);
    for (int i = 0; i < size1; ++i) scopeBuffer[(size_t) (start1 + i)] = 0.5f * (l[i] + r[i]);
    for (int i = 0; i < size2; ++i) scopeBuffer[(size_t) (start2 + i)] = 0.5f * (l[size1 + i] + r[size1 + i]);
    scopeFifo.finishedWrite (size1 + size2);
}

int IRPaulProcessor::readScope (float* dest, int maxSamples)
{
    int start1, size1, start2, size2;
    scopeFifo.prepareToRead (maxSamples, start1, size1, start2, size2);
    std::copy_n (scopeBuffer.begin() + start1, size1, dest);
    std::copy_n (scopeBuffer.begin() + start2, size2, dest + size1);
    scopeFifo.finishedRead (size1 + size2);
    return size1 + size2;
}

juce::String IRPaulProcessor::loadSlot (int slot, const juce::File& file)
{
    auto ir = irpaul::readIRFile (file, irpaul::IREngine::maxIRSeconds);
    if (! ir.ok())
        return ir.error;

    setSlot (slot, std::move (ir.buffer), ir.sampleRate, file, false);
    return {};
}

void IRPaulProcessor::setSlot (int slot, juce::AudioBuffer<float>&& buffer, double rate, const juce::File& file, bool fromSong)
{
    {
        const juce::ScopedLock sl (slotLock);
        slotFiles[(size_t) slot] = file;
        auto& r = raw[(size_t) slot];
        r = RawIR();
        r.info = irpaul::analyseIR (buffer, rate);
        r.buffer = std::move (buffer);
        r.sampleRate = rate;
        r.fromSong = fromSong;
    }
    pushSlotToEngine (slot);
    if (slot == 0 && keepsSetBalance())
        pushSlotToEngine (1);    // B takes its gain from A
    sendChangeMessage();
}

void IRPaulProcessor::clearSlot (int slot, const juce::String& missingName)
{
    engine.clearIR (slot);
    {
        const juce::ScopedLock sl (slotLock);
        slotFiles[(size_t) slot] = juce::File();
        raw[(size_t) slot] = RawIR();
        raw[(size_t) slot].missingName = missingName;
    }
    if (slot == 0 && keepsSetBalance())
        pushSlotToEngine (1);
    sendChangeMessage();
}

juce::File IRPaulProcessor::getSlotFile (int slot) const
{
    const juce::ScopedLock sl (slotLock);
    return slotFiles[(size_t) slot];
}

namespace
{
    // IR audio is saved in the song as a 32-bit float WAV, base64-encoded, so it comes back exactly.
    juce::String encodeIR (const juce::AudioBuffer<float>& buffer, double rate)
    {
        juce::MemoryBlock block;
        {
            std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::MemoryOutputStream> (block, false);
            juce::WavAudioFormat wav;
            auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (rate)
                                                                                    .withNumChannels (1)
                                                                                    .withBitsPerSample (32)
                                                                                    .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples()))
                return {};
        }
        return block.toBase64Encoding();
    }

    bool decodeIR (const juce::String& text, juce::AudioBuffer<float>& buffer, double& rate)
    {
        juce::MemoryBlock block;
        if (text.isEmpty() || ! block.fromBase64Encoding (text))
            return false;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (new juce::MemoryInputStream (block, false), true));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
            return false;
        buffer.setSize (1, (int) reader->lengthInSamples);
        rate = reader->sampleRate;
        return reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, false);
    }

    const char* pathKey (int slot)  { return slot == 0 ? "slotA" : "slotB"; }
    const char* audioKey (int slot) { return slot == 0 ? "slotAAudio" : "slotBAudio"; }
}

void IRPaulProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    for (int s = 0; s < irpaul::IREngine::numSlots; ++s)
    {
        const juce::ScopedLock sl (slotLock);
        state.setProperty (pathKey (s), slotFiles[(size_t) s].getFullPathName(), nullptr);
        const auto& r = raw[(size_t) s];
        state.setProperty (audioKey (s), r.buffer.getNumSamples() > 0 ? encodeIR (r.buffer, r.sampleRate) : juce::String(), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void IRPaulProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    juce::String paths[2], audio[2];
    for (int s = 0; s < irpaul::IREngine::numSlots; ++s)
    {
        paths[s] = state.getProperty (pathKey (s)).toString();
        audio[s] = state.getProperty (audioKey (s)).toString();
        state.removeProperty (audioKey (s), nullptr);    // keep the big audio out of the live parameter state
    }
    apvts.replaceState (state);

    for (int s = 0; s < irpaul::IREngine::numSlots; ++s)
    {
        const juce::File file = paths[s].isNotEmpty() && juce::File::isAbsolutePath (paths[s]) ? juce::File (paths[s]) : juce::File();

        // The copy saved in the song wins, so the song sounds as it did even if the file has changed.
        juce::AudioBuffer<float> saved;
        double rate = 0.0;
        if (decodeIR (audio[s], saved, rate))
            setSlot (s, std::move (saved), rate, file, ! file.existsAsFile());
        else if (file.existsAsFile() && loadSlot (s, file).isEmpty())
            continue;
        else
            clearSlot (s, paths[s].isNotEmpty() ? juce::File (paths[s]).getFileName() : juce::String());
    }
}

juce::AudioProcessorEditor* IRPaulProcessor::createEditor()
{
    return new IRPaulEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new IRPaulProcessor();
}
