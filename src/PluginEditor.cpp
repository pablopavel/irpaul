#include "PluginEditor.h"

using namespace faceplate;

namespace
{
    constexpr int defaultWidth = 1180, defaultHeight = 820;

    juce::String slotLabel (const juce::File& f) { return f == juce::File() ? juce::String ("empty") : f.getFileNameWithoutExtension(); }
}

IRPaulEditor::IRPaulEditor (IRPaulProcessor& p)
    : AudioProcessorEditor (&p), processor (p), screen (p),
      keepSetBalance (p.apvts, "levelMatch", "Keep set balance"),
      lowCut (p.apvts, "lowCut", "Low cut"), highCut (p.apvts, "highCut", "High cut"),
      body (p.apvts, "bell1Gain", "Body"), presence (p.apvts, "bell2Gain", "Presence"),
      mix (p.apvts, "mix", "Mix"), output (p.apvts, "output", "Output"),
      meter ([&p] { return p.takeOutputPeak(); })
{
    setLookAndFeel (&look);

    addAndMakeVisible (screen);
    speaker.setMic (0.35f, false);
    addAndMakeVisible (speaker);

    for (int s = 0; s < 2; ++s)
    {
        slots[(size_t) s] = std::make_unique<SlotCard> (p.apvts, s);
        slots[(size_t) s]->onLoad = [this, s] { chooseFile (s); };
        slots[(size_t) s]->onClear = [this, s] { processor.clearSlot (s); };
        slots[(size_t) s]->onStep = [this, s] (int delta) { stepSlot (s, delta); };
        addAndMakeVisible (*slots[(size_t) s]);
    }

    keepSetBalance.setTooltip ("Off: every IR is matched to the same loudness. "
                               "On: B gets the same gain as A, so mics captured together keep their recorded balance.");
    addAndMakeVisible (keepSetBalance);

    blend.setSliderStyle (juce::Slider::LinearHorizontal);
    blend.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    blend.setTitle ("Blend A to B");
    blend.setDoubleClickReturnValue (true, 0.0);
    blend.onValueChange = [this] { repaint (blendArea); };
    blendAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "blend", blend);
    addAndMakeVisible (blend);

    for (auto* k : { &lowCut, &highCut, &body, &presence, &mix, &output })
        addAndMakeVisible (k);
    addAndMakeVisible (meter);

    // Library
    search.setTextToShowWhenEmpty ("Search name or pack", colour::mute);
    search.setFont (bodyFont (15.0f));
    search.setIndents (8, 6);
    search.onTextChange = [this] { refreshLibrary(); };
    addFolder.onClick = [this] { chooseFolder(); };
    rescan.onClick = [this] { library->rescan(); };
    removeFolder.onClick = [this] {
        if (folderMenu.getSelectedItemIndex() >= 0)
            library->removeFolder (library->getFolders()[folderMenu.getSelectedItemIndex()]);
    };
    addFolder.setTooltip ("Add a folder of IRs: a pack, or a folder of packs");
    removeFolder.setTooltip ("Remove the folder shown on the left from the library");
    folderMenu.setTextWhenNothingSelected ("No folders yet");
    folderMenu.setTextWhenNoChoicesAvailable ("No folders yet");
    folderMenu.setTooltip ("Folders in the library");
    folderMenu.onChange = [this] { removeFolder.setEnabled (folderMenu.getSelectedItemIndex() >= 0); };
    packMenu.onChange = [this] { refreshLibrary(); };
    results.setRowHeight (40);
    for (auto* c : std::initializer_list<juce::Component*> { &search, &addFolder, &rescan, &removeFolder, &folderMenu, &packMenu, &results })
        addAndMakeVisible (c);

    processor.addChangeListener (this);
    library->addChangeListener (this);
    refreshSlots();
    refreshFolderMenu();
    refreshLibrary();
    startTimerHz (4);

    setResizable (true, true);
    setResizeLimits (1040, 740, 1800, 1250);
    setSize (defaultWidth, defaultHeight);
}

IRPaulEditor::~IRPaulEditor()
{
    processor.removeChangeListener (this);
    library->removeChangeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
void IRPaulEditor::resized()
{
    auto area = getLocalBounds();
    bar = area.removeFromTop (66);
    lcd = bar.withTrimmedLeft (330).withTrimmedRight (34).reduced (0, 15);

    auto deck = area.reduced (10, 0).withTrimmedBottom (14);
    auto top = deck.removeFromTop (juce::roundToInt (deck.getHeight() * 0.45f));
    screenSection = top.removeFromLeft (juce::roundToInt (top.getWidth() * 0.66f));
    speakerSection = top;
    librarySection = deck.removeFromLeft (juce::roundToInt (deck.getWidth() * 0.31f));
    slotsSection = deck.removeFromLeft (juce::roundToInt (deck.getWidth() * 0.53f));
    toneSection = deck;

    auto inner = [] (juce::Rectangle<int> r) { return r.reduced (18, 14).withTrimmedTop (28); };

    // Response screen
    {
        auto r = inner (screenSection);
        legendArea = r.removeFromBottom (20);
        r.removeFromBottom (6);
        screen.setBounds (r);
    }

    // Speaker, with a few words underneath
    {
        auto r = inner (speakerSection);
        speakerText = r.removeFromBottom (64);
        speaker.setBounds (r);
    }

    // Library
    {
        auto r = inner (librarySection);
        libraryHead = librarySection.reduced (18, 14).withHeight (24);
        search.setBounds (r.removeFromTop (32));
        r.removeFromTop (8);
        auto buttons = r.removeFromTop (32);
        const int w = (buttons.getWidth() - 12) / 3;
        addFolder.setBounds (buttons.removeFromLeft (w)); buttons.removeFromLeft (6);
        rescan.setBounds (buttons.removeFromLeft (w));    buttons.removeFromLeft (6);
        removeFolder.setBounds (buttons);
        r.removeFromTop (8);
        auto menus = r.removeFromTop (30);
        folderMenu.setBounds (menus.removeFromLeft (menus.getWidth() / 2 - 3));
        menus.removeFromLeft (6);
        packMenu.setBounds (menus);
        r.removeFromTop (8);
        results.setBounds (r);
    }

    // Slots and blend
    {
        keepSetBalance.setBounds (slotsSection.reduced (18, 14).withHeight (24).removeFromRight (170).translated (0, -3).withHeight (28));
        auto r = inner (slotsSection);
        const int card = (r.getHeight() - 46) / 2;
        slots[0]->setBounds (r.removeFromTop (card));
        blendArea = r.removeFromTop (46);
        blend.setBounds (blendArea.withTrimmedLeft (24).withTrimmedRight (72).reduced (0, 6));
        slots[1]->setBounds (r);
    }

    // Tone and output
    {
        auto r = inner (toneSection);
        meter.setBounds (r.removeFromBottom (36));
        r.removeFromBottom (12);
        const int rowH = r.getHeight() / 2, colW = r.getWidth() / 3;
        faceplate::Knob* knobs[] = { &lowCut, &highCut, &body, &presence, &mix, &output };
        for (int i = 0; i < 6; ++i)
            knobs[i]->setBounds (juce::Rectangle<int> (r.getX() + (i % 3) * colW, r.getY() + (i / 3) * rowH, colW, rowH).reduced (2, 4));
    }
}

void IRPaulEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (colour::background);
    paintPlate (g, bounds);
    paintScrew (g, { 14.0f, 14.0f }, 35.0f);
    paintScrew (g, { bounds.getRight() - 14.0f, 14.0f }, -20.0f);
    paintScrew (g, { 14.0f, bounds.getBottom() - 14.0f }, 80.0f);
    paintScrew (g, { bounds.getRight() - 14.0f, bounds.getBottom() - 14.0f }, 10.0f);

    // Header: jewel, logo, LCD
    const float cy = (float) bar.getCentreY();
    const auto jewel = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ 44.0f, cy });
    g.setColour (juce::Colour (0xff555555));
    g.fillEllipse (jewel.expanded (4.0f));
    g.setColour (juce::Colour (0xff111111));
    g.fillEllipse (jewel.expanded (3.0f));
    g.setColour (colour::red.withAlpha (0.35f));
    g.fillEllipse (jewel.expanded (6.0f));
    juce::ColourGradient gem (juce::Colour (0xffffc0b4), jewel.getX() + 5.0f, jewel.getY() + 5.0f, juce::Colour (0xff7a1d10), jewel.getRight(), jewel.getBottom(), true);
    gem.addColour (0.55, colour::red);
    g.setGradientFill (gem);
    g.fillEllipse (jewel);

    const auto logo = juce::Rectangle<float> (64.0f, cy - 19.0f, 112.0f, 38.0f);
    g.setColour (colour::ink);
    g.drawRect (logo, 2.0f);
    g.setFont (juce::Font (logoFont (31.0f)).withExtraKerningFactor (0.04f));
    g.drawText ("IRPAUL", logo, juce::Justification::centred, false);
    g.setColour (colour::mute);
    g.setFont (panelFont (15.0f, false));
    g.drawText ("Cabinet IR loader", juce::Rectangle<float> (188.0f, cy - 17.0f, 130.0f, 17.0f), juce::Justification::centredLeft, false);
    g.drawText ("v" JucePlugin_VersionString, juce::Rectangle<float> (188.0f, cy, 130.0f, 17.0f), juce::Justification::centredLeft, false);

    paintWell (g, lcd.toFloat());
    juce::String lcdText = status;
    if (lcdText.isEmpty())
        lcdText = "A: " + slotLabel (processor.getSlotFile (0)) + "   " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "   B: " + slotLabel (processor.getSlotFile (1));
    g.setColour (statusIsError ? colour::red : colour::green);
    g.setFont (juce::Font (panelFont (16.0f, false)).withExtraKerningFactor (0.03f));
    g.drawText (lcdText, lcd.toFloat().reduced (12.0f, 0.0f), juce::Justification::centredLeft, true);

    // Section grooves and titles
    paintGroove (g, { 0.0f, (float) bar.getBottom(), bounds.getRight(), (float) bar.getBottom() });
    paintGroove (g, { (float) screenSection.getRight(), (float) screenSection.getY(), (float) screenSection.getRight(), (float) screenSection.getBottom() });
    paintGroove (g, { (float) screenSection.getX(), (float) screenSection.getBottom(), (float) speakerSection.getRight(), (float) screenSection.getBottom() });
    paintGroove (g, { (float) librarySection.getRight(), (float) librarySection.getY(), (float) librarySection.getRight(), (float) librarySection.getBottom() });
    paintGroove (g, { (float) slotsSection.getRight(), (float) slotsSection.getY(), (float) slotsSection.getRight(), (float) slotsSection.getBottom() });

    auto title = [&g] (juce::Rectangle<int> section, const juce::String& text) {
        paintSectionTitle (g, section.reduced (18, 14).withHeight (20).toFloat(), text);
    };
    title (screenSection, "Response and EQ");
    title (speakerSection, "Mic placement");
    title (slotsSection, "Slots");
    title (toneSection, "Tone and output");
    paintSectionTitle (g, libraryHead.toFloat().withHeight (20.0f), "IR library");
    g.setColour (colour::mute);
    g.setFont (bodyFont (13.0f));
    g.drawText (libraryCount, libraryHead.toFloat().withHeight (20.0f), juce::Justification::centredRight, true);

    // Screen legend
    auto legend = legendArea.toFloat();
    auto swatch = [&] (juce::Colour c, float thickness, const juce::String& text, float width) {
        auto item = legend.removeFromLeft (width);
        g.setColour (c);
        g.fillRect (item.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, thickness));
        g.setColour (colour::mute);
        g.drawText (text, item.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
    };
    g.setFont (bodyFont (13.0f));
    swatch (colour::ink, 3.0f, "Output after EQ", 132.0f);
    swatch (juce::Colour (0xff8f988f), 1.0f, "IR alone", 92.0f);
    swatch (colour::green, 3.0f, "Live output", 106.0f);
    g.setColour (colour::mute);
    g.drawText (juce::String::fromUTF8 ("Drag points \xc2\xb7 scroll a bell for width \xc2\xb7 double-click resets"), legend, juce::Justification::centredLeft, true);

    // Speaker caption
    auto caption = speakerText.toFloat();
    g.setColour (colour::ink);
    g.setFont (panelFont (22.0f));
    g.drawText ("Comes with IR capture", caption.removeFromTop (28.0f), juce::Justification::centredLeft, false);
    g.setColour (colour::mute);
    g.setFont (bodyFont (13.0f));
    g.drawFittedText ("Capture a grid of mic positions on your cab, and IRPaul will move between them as you drag the mic.",
                      caption.toNearestInt(), juce::Justification::topLeft, 2);

    // Blend labels
    g.setColour (colour::mute);
    g.setFont (juce::Font (panelFont (14.0f)).withExtraKerningFactor (0.06f));
    g.drawText ("A", blendArea.withWidth (18).toFloat(), juce::Justification::centredLeft, false);
    g.setColour (colour::ink);
    g.drawText ("B " + juce::String (juce::roundToInt (blend.getValue())) + "%",
                blendArea.withTrimmedLeft (blendArea.getWidth() - 64).toFloat(), juce::Justification::centredRight, false);
}

//==============================================================================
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

void IRPaulEditor::timerCallback()
{
    if (statusTicks > 0 && --statusTicks == 0)
    {
        status.clear();
        statusIsError = false;
        repaint (lcd);
    }
}

void IRPaulEditor::refreshSlots()
{
    for (int s = 0; s < 2; ++s)
    {
        const auto f = processor.getSlotFile (s);
        const auto info = processor.getSlotInfo (s);

        juce::String text;
        if (info.loaded)
        {
            text << irpaul::formatMs (info.original.lengthMs);
            if (info.original.onsetMs >= 0.05)
                text << " · starts " << irpaul::formatMs (info.original.onsetMs) << " in";
            text << " · dies away by " << irpaul::formatMs (info.original.tailMs);
            if (std::abs (info.playedMs - info.original.lengthMs) > 0.05)
                text << " · playing " << irpaul::formatMs (info.playedMs);
            // Non-breaking spaces keep "level -3.1 dB" together when the line wraps.
            const juce::String nbsp (juce::CharPointer_UTF8 ("\xc2\xa0"));
            text << " · level" << nbsp << (info.gainDb >= 0.0f ? "+" : "") << juce::String (info.gainDb, 1) << nbsp << "dB";
            if (info.fromSong)
                text = "File missing: playing the copy saved in the song · " + text;
        }
        else if (info.missingName.isNotEmpty())
            text = "Couldn't find " + info.missingName + ", and the song has no copy of it";
        else
            text = "No IR loaded";

        juce::String name = "Empty";
        if (f != juce::File())
            name = f.getFileNameWithoutExtension();
        else if (info.missingName.isNotEmpty())
            name = "Missing file";

        slots[(size_t) s]->setContents (name, text, processor.getSlotWaveform (s), info.loaded);
    }
    screen.refreshIR();
    results.updateContent();
    repaint (lcd);
}

void IRPaulEditor::refreshFolderMenu()
{
    const auto folders = library->getFolders();
    const auto previous = folderMenu.getText();
    folderMenu.clear (juce::dontSendNotification);
    for (int i = 0; i < folders.size(); ++i)
        folderMenu.addItem (juce::File (folders[i]).getFileName(), i + 1);

    int keep = -1;
    for (int i = 0; i < folders.size(); ++i)
        if (juce::File (folders[i]).getFileName() == previous)
            keep = i;
    folderMenu.setSelectedItemIndex (keep >= 0 ? keep : (folders.isEmpty() ? -1 : 0), juce::dontSendNotification);
    removeFolder.setEnabled (folderMenu.getSelectedItemIndex() >= 0);
}

void IRPaulEditor::refreshLibrary()
{
    const auto& entries = library->getEntries();

    // Rebuild the filter menu (all packs, favourites, then each pack), keeping the current choice if it still exists.
    constexpr int allId = 1, favouritesId = 2, firstPackId = 3;
    const bool favouritesOnly = packMenu.getSelectedId() == favouritesId;
    const auto currentPack = packMenu.getSelectedId() >= firstPackId ? packMenu.getText() : juce::String();
    const auto packs = irpaul::libraryPacks (entries);
    packMenu.clear (juce::dontSendNotification);
    packMenu.addItem ("All packs", allId);
    packMenu.addItem ("Favourites", favouritesId);
    packMenu.addSeparator();
    for (int i = 0; i < packs.size(); ++i)
        packMenu.addItem (packs[i], i + firstPackId);
    const int packIndex = packs.indexOf (currentPack);
    packMenu.setSelectedId (favouritesOnly ? favouritesId : packIndex >= 0 ? packIndex + firstPackId : allId, juce::dontSendNotification);

    visible = irpaul::filterLibrary (entries, search.getText(), packIndex >= 0 ? currentPack : juce::String());
    if (favouritesOnly)
        visible = irpaul::filterFavourites (entries, visible, library->getFavourites());
    results.deselectAllRows();
    results.updateContent();
    results.repaint();

    if (library->getFolders().isEmpty())
        libraryCount = "Add a folder of IRs to start";
    else if (library->isScanning())
        libraryCount = "Scanning...";
    else
        libraryCount = juce::String ((int) visible.size()) + " of " + juce::String ((int) entries.size()) + " IRs, "
                       + juce::String (packs.size()) + (packs.size() == 1 ? " pack" : " packs");
    repaint (libraryHead);
}

juce::Component* IRPaulEditor::refreshComponentForRow (int row, bool selected, juce::Component* existing)
{
    if (row < 0 || row >= (int) visible.size())
    {
        delete existing;
        return nullptr;
    }

    auto* rowComponent = dynamic_cast<LibraryRow*> (existing);
    if (rowComponent == nullptr)
    {
        delete existing;
        rowComponent = new LibraryRow (results);
        rowComponent->onLoad = [this] (int r, int slot) { loadRow (r, slot); };
        rowComponent->onFavourite = [this] (int r) {
            if (r >= 0 && r < (int) visible.size())
            {
                const auto file = library->getEntries()[(size_t) visible[(size_t) r]].file;
                library->setFavourite (file, ! library->isFavourite (file));
            }
        };
    }

    const auto& e = library->getEntries()[(size_t) visible[(size_t) row]];
    rowComponent->set (row, e.name, e.pack, processor.getSlotFile (0) == e.file, processor.getSlotFile (1) == e.file,
                       selected, library->isFavourite (e.file));
    return rowComponent;
}

void IRPaulEditor::stepSlot (int slot, int delta)
{
    const auto& entries = library->getEntries();
    const int index = irpaul::stepThrough (entries, visible, processor.getSlotFile (slot), delta);
    if (index < 0)
    {
        showStatus ("The library list is empty: add a folder, or clear the search", false);
        return;
    }

    loadFile (slot, entries[(size_t) index].file);
    const auto pos = std::find (visible.begin(), visible.end(), index);
    if (pos != visible.end())
        results.selectRow ((int) (pos - visible.begin()));   // also scrolls it into view
}

void IRPaulEditor::loadRow (int row, int slot)
{
    if (row < 0 || row >= (int) visible.size())
        return;
    results.selectRow (row);
    loadFile (slot, library->getEntries()[(size_t) visible[(size_t) row]].file);
}

void IRPaulEditor::loadFile (int slot, const juce::File& file)
{
    if (auto err = processor.loadSlot (slot, file); err.isNotEmpty())
        showStatus (err, true);
    else
        showStatus ("Loaded " + file.getFileNameWithoutExtension() + " into " + (slot == 0 ? "A" : "B"), false);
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
                                  loadFile (slot, f);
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
    status = message;
    statusIsError = isError;
    statusTicks = isError ? 24 : 12;    // 6 s for errors, 3 s otherwise, at 4 ticks a second
    repaint (lcd);
}

//==============================================================================
int IRPaulEditor::slotAt (juce::Point<int> pos) const
{
    for (int s = 0; s < 2; ++s)
        if (slots[(size_t) s]->getBounds().contains (pos))
            return s;
    return -1;
}

bool IRPaulEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac") || juce::File (f).isDirectory())
            return true;
    return false;
}

void IRPaulEditor::fileDragMove (const juce::StringArray& files, int x, int y)
{
    const bool isFile = ! juce::File (files[0]).isDirectory();
    const int over = isFile ? slotAt ({ x, y }) : -1;
    for (int s = 0; s < 2; ++s)
        slots[(size_t) s]->setDropHighlight (s == over);
}

void IRPaulEditor::fileDragExit (const juce::StringArray&)
{
    for (auto& s : slots)
        s->setDropHighlight (false);
}

void IRPaulEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    fileDragExit (files);
    const juce::File first (files[0]);

    // A folder dropped anywhere joins the library.
    if (first.isDirectory())
    {
        for (auto& f : files)
            if (juce::File (f).isDirectory())
                library->addFolder (juce::File (f));
        showStatus ("Added to the library", false);
        return;
    }

    const int slot = slotAt ({ x, y });
    if (slot < 0)
    {
        showStatus ("Drop an IR file on slot A or B, or a folder anywhere to add it to the library", false);
        return;
    }
    loadFile (slot, first);
}
