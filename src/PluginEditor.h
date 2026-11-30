#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "LibraryStore.h"
#include "ResponseScreen.h"

/** Plain working editor: the IR library on the left, slots and every parameter on the right.
    The hardware-style interface from the mock-up replaces this once the features settle. */
class IRPaulEditor : public juce::AudioProcessorEditor,
                     public juce::FileDragAndDropTarget,
                     private juce::ChangeListener,
                     private juce::ListBoxModel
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
        juce::Label name, info;
    };

    // ChangeListener: processor slots or library contents changed
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    // ListBoxModel: the library results
    int getNumRows() override { return (int) visible.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override { updateLibraryButtons(); }

    void refreshSlots();
    void refreshLibrary();
    void refreshFolderMenu();
    void updateLibraryButtons();
    void loadSelected (int slot);
    void chooseFile (int slot);
    void chooseFolder();
    void showStatus (const juce::String& message, bool isError);

    IRPaulProcessor& processor;
    juce::SharedResourcePointer<irpaul::LibraryStore> library;

    ResponseScreen screen;
    juce::Label screenLegend;
    std::array<SlotRow, 2> slots;
    juce::Label status;
    juce::GenericAudioProcessorEditor params;

    juce::Label libraryTitle { {}, "IR library" }, libraryCount;
    juce::TextButton addFolder { "Add folder..." }, removeFolder { "Remove" }, rescan { "Rescan" };
    juce::ComboBox folderMenu, packMenu;
    juce::TextEditor search;
    juce::ListBox results { "IR library", this };
    juce::TextButton toA { "Load into A" }, toB { "Load into B" };
    std::vector<int> visible;

    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IRPaulEditor)
};
