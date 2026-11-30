#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "IREngine.h"
#include "IRFile.h"

/** IRPaul: a two-slot cabinet impulse response loader for DI guitar. */
class IRPaulProcessor : public juce::AudioProcessor,
                        public juce::ChangeBroadcaster
{
public:
    IRPaulProcessor();
    ~IRPaulProcessor() override = default;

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

    juce::AudioProcessorValueTreeState apvts;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    irpaul::EngineParams readParams() const;

    irpaul::IREngine engine;
    juce::AudioBuffer<float> mono;
    std::array<juce::File, irpaul::IREngine::numSlots> slotFiles;
    mutable juce::CriticalSection slotLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IRPaulProcessor)
};
