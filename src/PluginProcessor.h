#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "IREngine.h"
#include "IRFile.h"
#include "IRTools.h"
#include "ResponseCurve.h"

/** IRPaul: a two-slot cabinet impulse response loader for DI guitar. */
class IRPaulProcessor : public juce::AudioProcessor,
                        public juce::ChangeBroadcaster,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater
{
public:
    IRPaulProcessor();
    ~IRPaulProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return irpaul::IREngine::maxIRSeconds; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Loads an IR file into slot 0 (A) or 1 (B). Safe to call from the message thread.
        Returns an empty string on success, or a plain-language error. */
    juce::String loadSlot (int slot, const juce::File& file);
    void clearSlot (int slot);
    juce::File getSlotFile (int slot) const;

    /** Analysis of the IR as loaded from disk, and how long it is after Align and Length. */
    struct SlotInfo { bool loaded = false; irpaul::IRInfo original; double playedMs = 0.0; };
    SlotInfo getSlotInfo (int slot) const;

    /** Response of a slot's IR as the engine plays it (after Align and Length, at unit energy),
        on irpaul::responseFrequencies(). Empty when the slot is empty. */
    irpaul::Spectrum getSlotSpectrum (int slot) const;

    /** The first 10 ms of a slot's IR as it plays (after Align and Length), for drawing. */
    std::vector<float> getSlotWaveform (int slot) const;

    /** The highest absolute output sample since the last call, for the meter. */
    float takeOutputPeak() { return outputPeak.exchange (0.0f); }

    /** The engine settings the current parameter values give. */
    irpaul::EngineParams getEngineParams() const { return readParams(); }

    /** The session rate, or 48 kHz before the host has started the plugin. */
    double getSessionRate() const { return getSampleRate() > 0.0 ? getSampleRate() : 48000.0; }

    juce::AudioProcessorValueTreeState apvts;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    irpaul::EngineParams readParams() const;
    void parameterChanged (const juce::String& id, float) override;
    void handleAsyncUpdate() override;
    void pushSlotToEngine (int slot);

    struct RawIR { juce::AudioBuffer<float> buffer; double sampleRate = 0.0; irpaul::IRInfo info; double playedMs = 0.0; irpaul::Spectrum spectrum; std::vector<float> waveform; };
    std::atomic<float> outputPeak { 0.0f };
    std::array<RawIR, irpaul::IREngine::numSlots> raw;

    irpaul::IREngine engine;
    juce::AudioBuffer<float> mono;
    std::array<juce::File, irpaul::IREngine::numSlots> slotFiles;
    mutable juce::CriticalSection slotLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IRPaulProcessor)
};
