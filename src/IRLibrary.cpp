#include "IRLibrary.h"

#include <set>

namespace irpaul
{

std::vector<LibraryEntry> scanLibraryFolders (const juce::StringArray& folders, const std::atomic<bool>* cancel)
{
    std::vector<LibraryEntry> entries;
    std::set<juce::String> seen;

    for (const auto& path : folders)
    {
        const juce::File root (path);
        if (! root.isDirectory())
            continue;

        // A folder with IR files directly inside it is one pack, subfolders included.
        // A folder holding only subfolders is a folder of packs, one per subfolder.
        bool rootIsPack = false;
        for (const auto& item : juce::RangedDirectoryIterator (root, false, "*", juce::File::findFiles))
            if (item.getFile().hasFileExtension ("wav;aif;aiff;flac") && ! item.getFile().getFileName().startsWithChar ('.'))
            {
                rootIsPack = true;
                break;
            }

        for (const auto& item : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles))
        {
            if (cancel != nullptr && cancel->load())
                return entries;

            const auto file = item.getFile();
            if (! file.hasFileExtension ("wav;aif;aiff;flac") || file.getFileName().startsWithChar ('.'))
                continue;

            const auto fullPath = file.getFullPathName();
            if (! seen.insert (fullPath).second)
                continue;

            const auto relative = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');
            const auto firstFolder = relative.upToFirstOccurrenceOf ("/", false, false);
            const bool inSubfolder = relative.containsChar ('/');

            entries.push_back ({ file, inSubfolder && ! rootIsPack ? firstFolder : root.getFileName(), file.getFileNameWithoutExtension() });
        }
    }

    std::sort (entries.begin(), entries.end(), [] (const LibraryEntry& a, const LibraryEntry& b) {
        const int p = a.pack.compareNatural (b.pack);
        return p != 0 ? p < 0 : a.name.compareNatural (b.name) < 0;
    });
    return entries;
}

std::vector<int> filterLibrary (const std::vector<LibraryEntry>& entries, const juce::String& query, const juce::String& pack)
{
    juce::StringArray words;
    words.addTokens (query.toLowerCase(), " ", "\"");
    words.removeEmptyStrings();

    std::vector<int> result;
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        if (pack.isNotEmpty() && e.pack != pack)
            continue;

        const auto haystack = (e.name + " " + e.pack).toLowerCase();
        bool all = true;
        for (const auto& w : words)
            all = all && haystack.contains (w);

        if (all)
            result.push_back (i);
    }
    return result;
}

std::vector<int> filterFavourites (const std::vector<LibraryEntry>& entries, const std::vector<int>& indices,
                                   const juce::StringArray& favourites)
{
    std::vector<int> result;
    for (int i : indices)
        if (favourites.contains (entries[(size_t) i].file.getFullPathName()))
            result.push_back (i);
    return result;
}

int stepThrough (const std::vector<LibraryEntry>& entries, const std::vector<int>& visible,
                 const juce::File& current, int delta)
{
    const int n = (int) visible.size();
    if (n == 0)
        return -1;

    for (int pos = 0; pos < n; ++pos)
        if (entries[(size_t) visible[(size_t) pos]].file == current)
            return visible[(size_t) (((pos + delta) % n + n) % n)];

    return visible[(size_t) (delta >= 0 ? 0 : n - 1)];
}

juce::StringArray libraryPacks (const std::vector<LibraryEntry>& entries)
{
    juce::StringArray packs;
    for (const auto& e : entries)
        packs.addIfNotAlreadyThere (e.pack);
    return packs;
}

} // namespace irpaul
