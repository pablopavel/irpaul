#include "PluginEditor.h"

namespace
{
    const juce::Colour plate { 0xff202123 }, ink { 0xffece6d8 }, mute { 0xff9d988d }, red { 0xffe8492f };
}

IRPaulEditor::IRPaulEditor (IRPaulProcessor& p)
    : AudioProcessorEditor (&p), processor (p), params (p)
{
    for (int s = 0; s < 2; ++s)
    {
        auto& row = slots[(size_t) s];
        row.load.setButtonText (s == 0 ? "Load IR A..." : "Load IR B...");
        row.load.onClick = [this, s] { chooseFile (s); };
        row.clear.onClick = [this, s] { processor.clearSlot (s); };
        row.name.setColour (juce::Label::textColourId, ink);
        addAndMakeVisible (row.load);
        addAndMakeVisible (row.clear);
        addAndMakeVisible (row.name);
    }

    status.setColour (juce::Label::textColourId, mute);
    status.setText ("Drop a WAV, AIFF or FLAC onto a slot, or use Load.", juce::dontSendNotification);
    addAndMakeVisible (status);
    addAndMakeVisible (params);

    processor.addChangeListener (this);
    refreshSlots();
    setResizable (true, true);
    setResizeLimits (460, 520, 1200, 1400);
    setSize (520, 760);
}

IRPaulEditor::~IRPaulEditor()
{
    processor.removeChangeListener (this);
}

void IRPaulEditor::paint (juce::Graphics& g)
{
    g.fillAll (plate);
    g.setColour (ink);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("IRPAUL", 16, 10, 200, 28, juce::Justification::centredLeft);
    g.setColour (red);
    g.fillEllipse (112.0f, 19.0f, 10.0f, 10.0f);
}

void IRPaulEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (34);

    for (auto& row : slots)
    {
        auto line = area.removeFromTop (32);
        row.load.setBounds (line.removeFromLeft (120));
        row.clear.setBounds (line.removeFromRight (64));
        line.removeFromLeft (8);
        row.name.setBounds (line.reduced (4, 0));
        area.removeFromTop (6);
    }

    status.setBounds (area.removeFromTop (24));
    area.removeFromTop (6);
    params.setBounds (area);
}

void IRPaulEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshSlots();
}

void IRPaulEditor::refreshSlots()
{
    for (int s = 0; s < 2; ++s)
    {
        const auto f = processor.getSlotFile (s);
        slots[(size_t) s].name.setText (f == juce::File() ? juce::String ("Empty") : f.getFileName(), juce::dontSendNotification);
        slots[(size_t) s].clear.setEnabled (f != juce::File());
    }
}

void IRPaulEditor::chooseFile (int slot)
{
    const auto start = processor.getSlotFile (slot).existsAsFile() ? processor.getSlotFile (slot).getParentDirectory()
                                                                    : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Choose an impulse response", start, irpaul::irFilePattern());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, slot] (const juce::FileChooser& fc) {
                              if (auto f = fc.getResult(); f.existsAsFile())
                                  if (auto err = processor.loadSlot (slot, f); err.isNotEmpty())
                                      showError (err);
                          });
}

void IRPaulEditor::showError (const juce::String& message)
{
    status.setColour (juce::Label::textColourId, red);
    status.setText (message, juce::dontSendNotification);
}

bool IRPaulEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac"))
            return true;
    return false;
}

void IRPaulEditor::filesDropped (const juce::StringArray& files, int, int y)
{
    // Dropping on the B row (or anything below the A row) loads B; otherwise A.
    const int slot = y >= slots[1].load.getY() - 3 ? 1 : 0;
    if (auto err = processor.loadSlot (slot, juce::File (files[0])); err.isNotEmpty())
        showError (err);
}
