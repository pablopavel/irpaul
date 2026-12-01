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

/** As above, keeping only entries whose full paths are in `favourites`. */
std::vector<int> filterFavourites (const std::vector<LibraryEntry>& entries, const std::vector<int>& indices,
                                   const juce::StringArray& favourites);

/** Distinct pack names in the order they appear. */
juce::StringArray libraryPacks (const std::vector<LibraryEntry>& entries);

/** For stepping through the list with previous and next: the entry `delta` places away from
    `current` within `visible` (indices into entries), wrapping around at either end. If `current`
    isn't in the list, next goes to the first entry and previous to the last. -1 if the list is empty. */
int stepThrough (const std::vector<LibraryEntry>& entries, const std::vector<int>& visible,
                 const juce::File& current, int delta);

} // namespace irpaul
