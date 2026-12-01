#include "LibraryStore.h"

namespace irpaul
{

namespace
{
    juce::PropertiesFile::Options settingsOptions()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "IRPaul";
       #if JUCE_LINUX || JUCE_BSD
        o.folderName = ".config/IRPaul";   // JUCE would otherwise use a visible ~/IRPaul
       #else
        o.folderName = "IRPaul";           // %APPDATA%\IRPaul on Windows
       #endif
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        return o;
    }

    // Test tools point this at a temporary folder so they never touch the user's own library.
    std::unique_ptr<juce::PropertiesFile> openSettings()
    {
        const auto overrideFolder = juce::SystemStats::getEnvironmentVariable ("IRPAUL_SETTINGS_FOLDER", {});
        if (overrideFolder.isNotEmpty() && juce::File::isAbsolutePath (overrideFolder))
            return std::make_unique<juce::PropertiesFile> (juce::File (overrideFolder).getChildFile ("IRPaul.settings"), settingsOptions());
        return std::make_unique<juce::PropertiesFile> (settingsOptions());
    }
}

LibraryStore::LibraryStore()
    : juce::Thread ("IRPaul library scan"),
      settings (openSettings())
{
    folders.addLines (settings->getValue ("libraryFolders"));
    folders.removeEmptyStrings();
    favourites.addLines (settings->getValue ("favourites"));
    favourites.removeEmptyStrings();
    startThread (juce::Thread::Priority::low);
    rescan();
}

LibraryStore::~LibraryStore()
{
    alive->store (false);
    signalThreadShouldExit();
    notify();
    stopThread (4000);
}

juce::StringArray LibraryStore::getFolders() const
{
    const juce::ScopedLock sl (folderLock);
    return folders;
}

void LibraryStore::addFolder (const juce::File& folder)
{
    {
        const juce::ScopedLock sl (folderLock);
        if (folders.contains (folder.getFullPathName()))
            return;
        folders.add (folder.getFullPathName());
    }
    saveFolders();
    rescan();
}

void LibraryStore::removeFolder (const juce::String& path)
{
    {
        const juce::ScopedLock sl (folderLock);
        folders.removeString (path);
    }
    saveFolders();
    rescan();
}

void LibraryStore::setFavourite (const juce::File& file, bool favourite)
{
    const auto path = file.getFullPathName();
    if (favourite == favourites.contains (path))
        return;
    if (favourite)
        favourites.add (path);
    else
        favourites.removeString (path);
    settings->setValue ("favourites", favourites.joinIntoString ("\n"));
    settings->saveIfNeeded();
    sendChangeMessage();
}

void LibraryStore::saveFolders()
{
    settings->setValue ("libraryFolders", getFolders().joinIntoString ("\n"));
    settings->saveIfNeeded();
}

void LibraryStore::rescan()
{
    rescanRequested = true;
    scanning = true;
    sendChangeMessage();
    notify();
}

void LibraryStore::run()
{
    while (! threadShouldExit())
    {
        if (! rescanRequested.exchange (false))
        {
            wait (-1);   // woken by rescan() or the destructor
            continue;
        }

        auto found = scanLibraryFolders (getFolders(), nullptr);
        if (threadShouldExit())
            return;
        if (rescanRequested.load())
            continue;   // the folders changed mid-scan; scan again before publishing

        // The callback runs on the message thread, as does the destructor, so checking
        // `alive` there is enough to know the store still exists.
        juce::MessageManager::callAsync ([this, flag = alive, result = std::move (found)]() mutable {
            if (! flag->load())
                return;
            entries = std::move (result);
            scanning = rescanRequested.load();
            sendChangeMessage();
        });
    }
}

} // namespace irpaul
