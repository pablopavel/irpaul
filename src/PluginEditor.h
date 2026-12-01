#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "LibraryStore.h"
#include "ResponseScreen.h"
#include "FaceplateControls.h"

/** The hardware-style faceplate from the mock-up.

    Top row: the response screen with its EQ points, and the speaker (mic placement comes with
    IR capture). Bottom row: the IR library, the two slots with the blend between them, and the
    tone and output knobs with the meter. */
class IRPaulEditor : public juce::AudioProcessorEditor,
                     public juce::FileDragAndDropTarget,
                     private juce::ChangeListener,
                     private juce::ListBoxModel,
                     private juce::Timer
{
public:
    explicit IRPaulEditor (IRPaulProcessor&);
    ~IRPaulEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    // ChangeListener: processor slots or library contents changed
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    // ListBoxModel: the library results
    int getNumRows() override { return (int) visible.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;
    void selectedRowsChanged (int) override { results.updateContent(); }
    void returnKeyPressed (int row) override { loadRow (row, juce::ModifierKeys::currentModifiers.isShiftDown() ? 1 : 0); }

    void timerCallback() override;

    void refreshSlots();
    void refreshLibrary();
    void refreshFolderMenu();
    void loadRow (int row, int slot);
    void stepSlot (int slot, int delta);
    void loadFile (int slot, const juce::File& file);
    void chooseFile (int slot);
    void chooseFolder();
    void showStatus (const juce::String& message, bool isError);
    int slotAt (juce::Point<int> pos) const;

    faceplate::Look look;
    IRPaulProcessor& processor;
    juce::SharedResourcePointer<irpaul::LibraryStore> library;

    ResponseScreen screen;
    faceplate::SpeakerView speaker;
    std::array<std::unique_ptr<faceplate::SlotCard>, 2> slots;
    faceplate::ParamToggle keepSetBalance;
    juce::Slider blend;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> blendAttachment;
    faceplate::Knob lowCut, highCut, body, presence, mix, output;
    faceplate::OutputMeter meter;

    juce::TextEditor search;
    juce::TextButton addFolder { "Add folder" }, rescan { "Rescan" }, removeFolder { "Remove" };
    juce::ComboBox folderMenu, packMenu;
    juce::ListBox results { "IR library", this };
    std::vector<int> visible;
    juce::String libraryCount;

    juce::String status;
    bool statusIsError = false;
    int statusTicks = 0;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };

    // Areas worked out in resized() and painted in paint().
    juce::Rectangle<int> bar, lcd, screenSection, speakerSection, librarySection, slotsSection, toneSection,
                         legendArea, speakerText, libraryHead, blendArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IRPaulEditor)
};
