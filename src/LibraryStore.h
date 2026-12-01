#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include "IRLibrary.h"

namespace irpaul
{

/** The IR library shared by every IRPaul instance in the process.

    Folder choices are saved to a settings file in the user's app-data folder, so the library
    is the same in every project. Scanning runs on a background thread; listeners are told on
    the message thread when the results change. Use through juce::SharedResourcePointer. */
class LibraryStore : public juce::ChangeBroadcaster,
                     private juce::Thread
{
public:
    LibraryStore();
    ~LibraryStore() override;

    juce::StringArray getFolders() const;
    void addFolder (const juce::File& folder);
    void removeFolder (const juce::String& path);
    void rescan();

    /** Favourite IRs, by full path, saved with the folders so they're shared by every project. */
    juce::StringArray getFavourites() const { return favourites; }
    bool isFavourite (const juce::File& file) const { return favourites.contains (file.getFullPathName()); }
    void setFavourite (const juce::File& file, bool favourite);

    /** A snapshot of the current entries. Message thread only. */
    const std::vector<LibraryEntry>& getEntries() const { return entries; }
    bool isScanning() const { return scanning.load(); }

private:
    void run() override;
    void saveFolders();

    std::unique_ptr<juce::PropertiesFile> settings;
    juce::StringArray folders, favourites;   // favourites: message thread only
    mutable juce::CriticalSection folderLock;

    std::vector<LibraryEntry> entries;
    std::atomic<bool> scanning { false }, rescanRequested { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryStore)
};

} // namespace irpaul
