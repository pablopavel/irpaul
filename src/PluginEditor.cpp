#include "PluginEditor.h"

namespace
{
    const juce::Colour plate { 0xff202123 }, well { 0xff111213 }, ink { 0xffece6d8 }, mute { 0xff9d988d }, red { 0xffe8492f };
    constexpr int libraryWidth = 340;
}

IRPaulEditor::IRPaulEditor (IRPaulProcessor& p)
    : AudioProcessorEditor (&p), processor (p), screen (p), params (p)
{
    screenLegend.setText ("Solid: output after EQ.  Dashed: IR alone.  Drag points, scroll a bell for width, double-click to reset.",
                          juce::dontSendNotification);
    screenLegend.setColour (juce::Label::textColourId, mute);
    screenLegend.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (screen);
    addAndMakeVisible (screenLegend);

    for (int s = 0; s < 2; ++s)
    {
        auto& row = slots[(size_t) s];
        row.load.setButtonText (s == 0 ? "Load IR A..." : "Load IR B...");
        row.load.onClick = [this, s] { chooseFile (s); };
        row.clear.onClick = [this, s] { processor.clearSlot (s); };
        row.name.setColour (juce::Label::textColourId, ink);
        row.info.setColour (juce::Label::textColourId, mute);
        row.info.setFont (juce::FontOptions (13.0f));
        for (auto* c : std::initializer_list<juce::Component*> { &row.load, &row.clear, &row.name, &row.info })
            addAndMakeVisible (c);
    }

    status.setColour (juce::Label::textColourId, mute);
    status.setFont (juce::FontOptions (13.0f));
    showStatus ("Pick an IR from the library, drop a file on a slot, or use Load.", false);
    addAndMakeVisible (status);
    addAndMakeVisible (params);

    // Library panel
    libraryTitle.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    libraryTitle.setColour (juce::Label::textColourId, ink);
    libraryCount.setColour (juce::Label::textColourId, mute);
    libraryCount.setFont (juce::FontOptions (13.0f));
    libraryCount.setJustificationType (juce::Justification::centredRight);

    addFolder.onClick = [this] { chooseFolder(); };
    rescan.onClick = [this] { library->rescan(); };
    removeFolder.onClick = [this] {
        if (folderMenu.getSelectedItemIndex() >= 0)
            library->removeFolder (library->getFolders()[folderMenu.getSelectedItemIndex()]);
    };
    folderMenu.setTextWhenNothingSelected ("No folders yet");
    folderMenu.setTextWhenNoChoicesAvailable ("No folders yet");
    folderMenu.onChange = [this] { removeFolder.setEnabled (folderMenu.getSelectedItemIndex() >= 0); };

    packMenu.onChange = [this] { refreshLibrary(); };
    search.setTextToShowWhenEmpty ("Search name or pack", mute);
    search.onTextChange = [this] { refreshLibrary(); };

    results.setRowHeight (34);
    results.setColour (juce::ListBox::backgroundColourId, well);
    toA.onClick = [this] { loadSelected (0); };
    toB.onClick = [this] { loadSelected (1); };

    for (auto* c : std::initializer_list<juce::Component*> { &libraryTitle, &libraryCount, &addFolder, &removeFolder, &rescan,
                                                             &folderMenu, &packMenu, &search, &results, &toA, &toB })
        addAndMakeVisible (c);

    processor.addChangeListener (this);
    library->addChangeListener (this);
    refreshSlots();
    refreshFolderMenu();
    refreshLibrary();

    setResizable (true, true);
    setResizeLimits (860, 760, 1600, 1400);
    setSize (960, 900);
}

IRPaulEditor::~IRPaulEditor()
{
    processor.removeChangeListener (this);
    library->removeChangeListener (this);
}

void IRPaulEditor::paint (juce::Graphics& g)
{
    g.fillAll (plate);
    g.setColour (ink);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("IRPAUL", 16, 10, 200, 28, juce::Justification::centredLeft);
    g.setColour (red);
    g.fillEllipse (112.0f, 19.0f, 10.0f, 10.0f);

    g.setColour (juce::Colours::black);
    g.fillRect (libraryWidth + 16, 48, 1, getHeight() - 64);
}

void IRPaulEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (34);

    // Library on the left
    auto lib = area.removeFromLeft (libraryWidth);
    area.removeFromLeft (17);

    auto head = lib.removeFromTop (24);
    libraryTitle.setBounds (head.removeFromLeft (120));
    libraryCount.setBounds (head);
    lib.removeFromTop (6);

    auto folderRow = lib.removeFromTop (28);
    removeFolder.setBounds (folderRow.removeFromRight (70));
    folderRow.removeFromRight (6);
    folderMenu.setBounds (folderRow);
    lib.removeFromTop (6);

    auto buttons = lib.removeFromTop (28);
    addFolder.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 3));
    buttons.removeFromLeft (6);
    rescan.setBounds (buttons);
    lib.removeFromTop (10);

    search.setBounds (lib.removeFromTop (28));
    lib.removeFromTop (6);
    packMenu.setBounds (lib.removeFromTop (28));
    lib.removeFromTop (6);

    auto loadRow = lib.removeFromBottom (30);
    toA.setBounds (loadRow.removeFromLeft (loadRow.getWidth() / 2 - 3));
    loadRow.removeFromLeft (6);
    toB.setBounds (loadRow);
    lib.removeFromBottom (6);
    results.setBounds (lib);

    // Response screen, slots and parameters on the right
    screen.setBounds (area.removeFromTop (juce::jlimit (220, 380, area.getHeight() * 3 / 10)));
    screenLegend.setBounds (area.removeFromTop (22));
    area.removeFromTop (8);

    for (auto& row : slots)
    {
        auto line = area.removeFromTop (30);
        row.load.setBounds (line.removeFromLeft (110));
        row.clear.setBounds (line.removeFromRight (60));
        line.removeFromLeft (8);
        row.name.setBounds (line);
        auto infoLine = area.removeFromTop (20);
        infoLine.removeFromLeft (118);
        row.info.setBounds (infoLine);
        area.removeFromTop (6);
    }

    status.setBounds (area.removeFromTop (22));
    area.removeFromTop (6);
    params.setBounds (area);
}

void IRPaulEditor::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == static_cast<juce::ChangeBroadcaster*> (&library.getObject()))
    {
        refreshFolderMenu();
        refreshLibrary();
    }
    else
        refreshSlots();
}

void IRPaulEditor::refreshSlots()
{
    for (int s = 0; s < 2; ++s)
    {
        auto& row = slots[(size_t) s];
        const auto f = processor.getSlotFile (s);
        const auto info = processor.getSlotInfo (s);
        row.name.setText (f == juce::File() ? juce::String ("Empty") : f.getFileName(), juce::dontSendNotification);
        row.clear.setEnabled (f != juce::File());

        juce::String text;
        if (info.loaded)
        {
            text << irpaul::formatMs (info.original.lengthMs) << " file";
            if (info.original.onsetMs >= 0.05)
                text << " · starts " << irpaul::formatMs (info.original.onsetMs) << " in";
            text << " · sound dies away by " << irpaul::formatMs (info.original.tailMs);
            if (std::abs (info.playedMs - info.original.lengthMs) > 0.05)
                text << " · playing " << irpaul::formatMs (info.playedMs);
        }
        row.info.setText (text, juce::dontSendNotification);
    }
    screen.refreshIR();
    updateLibraryButtons();
}

void IRPaulEditor::refreshFolderMenu()
{
    const auto folders = library->getFolders();
    const auto previous = folderMenu.getText();
    folderMenu.clear (juce::dontSendNotification);
    for (int i = 0; i < folders.size(); ++i)
        folderMenu.addItem (folders[i], i + 1);

    const int keep = folders.indexOf (previous);
    folderMenu.setSelectedItemIndex (keep >= 0 ? keep : (folders.isEmpty() ? -1 : 0), juce::dontSendNotification);
    removeFolder.setEnabled (folderMenu.getSelectedItemIndex() >= 0);
}

void IRPaulEditor::refreshLibrary()
{
    const auto& entries = library->getEntries();

    // Rebuild the pack filter, keeping the current choice if it still exists.
    const auto currentPack = packMenu.getSelectedId() > 1 ? packMenu.getText() : juce::String();
    const auto packs = irpaul::libraryPacks (entries);
    packMenu.clear (juce::dontSendNotification);
    packMenu.addItem ("All packs", 1);
    for (int i = 0; i < packs.size(); ++i)
        packMenu.addItem (packs[i], i + 2);
    const int packIndex = packs.indexOf (currentPack);
    packMenu.setSelectedId (packIndex >= 0 ? packIndex + 2 : 1, juce::dontSendNotification);

    visible = irpaul::filterLibrary (entries, search.getText(), packIndex >= 0 ? currentPack : juce::String());
    results.updateContent();
    results.deselectAllRows();
    results.repaint();

    if (library->getFolders().isEmpty())
        libraryCount.setText ("Add a folder of IRs to start", juce::dontSendNotification);
    else if (library->isScanning())
        libraryCount.setText ("Scanning...", juce::dontSendNotification);
    else
        libraryCount.setText (juce::String ((int) visible.size()) + " of " + juce::String ((int) entries.size()) + " IRs, "
                                  + juce::String (packs.size()) + (packs.size() == 1 ? " pack" : " packs"),
                              juce::dontSendNotification);
    updateLibraryButtons();
}

void IRPaulEditor::updateLibraryButtons()
{
    const bool any = results.getSelectedRow() >= 0;
    toA.setEnabled (any);
    toB.setEnabled (any);
}

void IRPaulEditor::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= (int) visible.size())
        return;
    const auto& e = library->getEntries()[(size_t) visible[(size_t) row]];

    if (selected)
        g.fillAll (ink.withAlpha (0.16f));

    // Mark IRs already loaded in a slot, A in cream and B in red, as in the mock-up.
    for (int s = 0; s < 2; ++s)
        if (processor.getSlotFile (s) == e.file)
        {
            g.setColour (s == 0 ? ink : red);
            g.fillRect (s * 4, 0, 3, height);
        }

    g.setColour (ink);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (e.name, 10, 2, width - 14, height / 2, juce::Justification::bottomLeft, true);
    g.setColour (mute);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (e.pack, 10, height / 2, width - 14, height / 2 - 2, juce::Justification::topLeft, true);
}

void IRPaulEditor::listBoxItemDoubleClicked (int row, const juce::MouseEvent& e)
{
    results.selectRow (row);
    loadSelected (e.mods.isShiftDown() ? 1 : 0);
}

void IRPaulEditor::loadSelected (int slot)
{
    const int row = results.getSelectedRow();
    if (row < 0 || row >= (int) visible.size())
        return;
    const auto file = library->getEntries()[(size_t) visible[(size_t) row]].file;
    if (auto err = processor.loadSlot (slot, file); err.isNotEmpty())
        showStatus (err, true);
    else
        showStatus ("Loaded " + file.getFileName() + " into " + (slot == 0 ? "A" : "B") + ".", false);
    results.repaint();
}

void IRPaulEditor::chooseFile (int slot)
{
    const auto current = processor.getSlotFile (slot);
    const auto start = current.existsAsFile() ? current.getParentDirectory()
                                              : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Choose an impulse response", start, irpaul::irFilePattern());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, slot] (const juce::FileChooser& fc) {
                              if (auto f = fc.getResult(); f.existsAsFile())
                              {
                                  if (auto err = processor.loadSlot (slot, f); err.isNotEmpty())
                                      showStatus (err, true);
                                  else
                                      showStatus ({}, false);
                              }
                          });
}

void IRPaulEditor::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder of IRs (a pack, or a folder of packs)",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc) {
                              if (auto f = fc.getResult(); f.isDirectory())
                                  library->addFolder (f);
                          });
}

void IRPaulEditor::showStatus (const juce::String& message, bool isError)
{
    status.setColour (juce::Label::textColourId, isError ? red : mute);
    status.setText (message, juce::dontSendNotification);
}

bool IRPaulEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac") || juce::File (f).isDirectory())
            return true;
    return false;
}

void IRPaulEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    const juce::File first (files[0]);

    // A folder dropped anywhere joins the library.
    if (first.isDirectory())
    {
        for (auto& f : files)
            if (juce::File (f).isDirectory())
                library->addFolder (juce::File (f));
        return;
    }

    if (x < libraryWidth + 16)
    {
        showStatus ("Drop a folder on the library, or drop an IR file on slot A or B.", false);
        return;
    }

    // Dropping on the B row (or anything below the A row) loads B; otherwise A.
    const int slot = y >= slots[1].load.getY() - 3 ? 1 : 0;
    if (auto err = processor.loadSlot (slot, first); err.isNotEmpty())
        showStatus (err, true);
}
