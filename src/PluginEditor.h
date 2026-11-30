#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

/** Plain working editor for the first builds: IR slot loaders on top, every parameter below.
    The hardware-style interface from the mock-up replaces this once the engine is proven. */
class IRPaulEditor : public juce::AudioProcessorEditor,
                     public juce::FileDragAndDropTarget,
                     private juce::ChangeListener
{
public:
    explicit IRPaulEditor (IRPaulProcessor&);
    ~IRPaulEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    struct SlotRow
    {
        juce::TextButton load, clear { "Clear" };
        juce::Label name;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshSlots();
    void chooseFile (int slot);
    void showError (const juce::String& message);

    IRPaulProcessor& processor;
    std::array<SlotRow, 2> slots;
    juce::Label status;
    juce::GenericAudioProcessorEditor params;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IRPaulEditor)
};
