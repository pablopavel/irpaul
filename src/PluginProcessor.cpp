#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ids
{
    const juce::String blend = "blend", panA = "panA", panB = "panB", phaseA = "phaseA", phaseB = "phaseB",
                       lowCut = "lowCut", highCut = "highCut",
                       bell1Freq = "bell1Freq", bell1Gain = "bell1Gain", bell1Q = "bell1Q",
                       bell2Freq = "bell2Freq", bell2Gain = "bell2Gain", bell2Q = "bell2Q",
                       mix = "mix", output = "output",
                       alignA = "alignA", alignB = "alignB", lengthA = "lengthA", lengthB = "lengthB";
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
    return layout;
}

IRPaulProcessor::IRPaulProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "IRPaul", createLayout())
{
    for (auto* id : { &ids::alignA, &ids::alignB, &ids::lengthA, &ids::lengthB })
        apvts.addParameterListener (*id, this);
}

IRPaulProcessor::~IRPaulProcessor()
{
    for (auto* id : { &ids::alignA, &ids::alignB, &ids::lengthA, &ids::lengthB })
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

void IRPaulProcessor::pushSlotToEngine (int slot)
{
    const bool align = apvts.getRawParameterValue (slot == 0 ? ids::alignA : ids::alignB)->load() > 0.5f;
    const double lengthMs = apvts.getRawParameterValue (slot == 0 ? ids::lengthA : ids::lengthB)->load();

    juce::AudioBuffer<float> shaped;
    double rate = 0.0;
    {
        const juce::ScopedLock sl (slotLock);
        auto& r = raw[(size_t) slot];
        if (r.buffer.getNumSamples() == 0)
            return;
        shaped = irpaul::shapeIR (r.buffer, r.sampleRate, align, lengthMs);
        rate = r.sampleRate;
        r.playedMs = 1000.0 * shaped.getNumSamples() / rate;
    }

    auto spectrum = irpaul::irSpectrum (shaped, rate, irpaul::responseFrequencies());
    const int previewSamples = juce::jmin (shaped.getNumSamples(), (int) std::ceil (0.01 * rate));
    std::vector<float> waveform (shaped.getReadPointer (0), shaped.getReadPointer (0) + previewSamples);
    {
        const juce::ScopedLock sl (slotLock);
        raw[(size_t) slot].spectrum = std::move (spectrum);
        raw[(size_t) slot].waveform = std::move (waveform);
    }
    engine.loadIR (slot, std::move (shaped), rate);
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
    return { r.buffer.getNumSamples() > 0, r.info, r.playedMs };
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
    engine.prepare (sampleRate, samplesPerBlock);
    mono.setSize (3, samplesPerBlock, false, true, false);
    setLatencySamples (0);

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
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();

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

juce::String IRPaulProcessor::loadSlot (int slot, const juce::File& file)
{
    auto ir = irpaul::readIRFile (file, irpaul::IREngine::maxIRSeconds);
    if (! ir.ok())
        return ir.error;

    {
        const juce::ScopedLock sl (slotLock);
        slotFiles[(size_t) slot] = file;
        auto& r = raw[(size_t) slot];
        r.info = irpaul::analyseIR (ir.buffer, ir.sampleRate);
        r.buffer = std::move (ir.buffer);
        r.sampleRate = ir.sampleRate;
    }
    pushSlotToEngine (slot);
    sendChangeMessage();
    return {};
}

void IRPaulProcessor::clearSlot (int slot)
{
    engine.clearIR (slot);
    {
        const juce::ScopedLock sl (slotLock);
        slotFiles[(size_t) slot] = juce::File();
        raw[(size_t) slot] = RawIR();
    }
    sendChangeMessage();
}

juce::File IRPaulProcessor::getSlotFile (int slot) const
{
    const juce::ScopedLock sl (slotLock);
    return slotFiles[(size_t) slot];
}

void IRPaulProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("slotA", getSlotFile (0).getFullPathName(), nullptr);
    state.setProperty ("slotB", getSlotFile (1).getFullPathName(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void IRPaulProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (state);

    for (int s = 0; s < irpaul::IREngine::numSlots; ++s)
    {
        const juce::String path = state.getProperty (s == 0 ? "slotA" : "slotB").toString();
        if (path.isNotEmpty() && juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
            loadSlot (s, juce::File (path));
        else
            clearSlot (s);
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
