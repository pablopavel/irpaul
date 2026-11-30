#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <vector>

namespace irpaul
{

/** One IR file found while scanning the library folders. */
struct LibraryEntry
{
    juce::File file;
    juce::String pack;   // the folder it belongs to, used as a filter
    juce::String name;   // file name without its extension
};

/** Finds every WAV, AIFF and FLAC file under the given folders, including subfolders.

    A folder with IR files directly inside it is treated as one pack (named after the folder,
    subfolders included). A folder holding only subfolders is a folder of packs, one pack per
    subfolder; any deeper subfolders stay inside their pack.
    Results are sorted by pack, then name, with duplicates removed. Set `cancel` to stop early. */
std::vector<LibraryEntry> scanLibraryFolders (const juce::StringArray& folders,
                                              const std::atomic<bool>* cancel = nullptr);

/** Indices of entries matching every word of `query` (in the name or pack, ignoring case)
    and, unless `pack` is empty, belonging to that pack. */
std::vector<int> filterLibrary (const std::vector<LibraryEntry>& entries,
                                const juce::String& query, const juce::String& pack);

/** Distinct pack names in the order they appear. */
juce::StringArray libraryPacks (const std::vector<LibraryEntry>& entries);

} // namespace irpaul
