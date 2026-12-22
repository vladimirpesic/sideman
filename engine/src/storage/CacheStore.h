#pragma once

#include <juce_core/juce_core.h>

#include <chrono>
#include <cstdint>
#include <string_view>
#include <vector>

namespace sideman::engine
{
// The cache folder's layout (plan §8.5, §8.9) and its size limit. Every entry is a folder:
//   <cache>/inputs/<uuid>/      song captures and their notes, written by the plugin
//   <cache>/results/<job id>/   job outputs (takes, notes)
//   <cache>/analysis/<id>/      analysis data kept for later generations (P3.2)
// Kept takes (<app data>/takes) and exports (<app data>/exports) are outside the cache and never cleaned up.
class CacheStore
{
public:
    // Entries used more recently than this are kept even above the limit, so an open session never loses its song
    // or its takes (takes the project keeps move to <app data>/takes when it is saved, plan §8.9).
    static constexpr auto minimumAge = std::chrono::hours(24);

    struct Cleanup
    {
        int removedEntries = 0;
        std::int64_t removedBytes = 0;
        std::int64_t remainingBytes = 0;
    };

    // `protectedFolders`: folders that are never removed even if they lie inside the cache (the kept takes and the
    // exports, in case the user pointed the cache and the app data at the same folder).
    CacheStore(juce::File cacheRoot, std::vector<juce::File> protectedFolderList);

    [[nodiscard]] const juce::File& root() const noexcept { return cache; }

    [[nodiscard]] juce::File inputsFolder() const;
    [[nodiscard]] juce::File resultsFolder(std::string_view jobId) const;
    [[nodiscard]] juce::File analysisFolder(std::string_view analysisId) const;

    // Marks the entry that contains `file` as used now; files outside the entry folders are ignored.
    void touch(const juce::File& file) const;

    // The bytes the entries hold.
    [[nodiscard]] std::int64_t sizeBytes() const;

    // Removes the least recently used entries until the cache holds at most `limitBytes`, never an entry used after
    // `now - minimumAge` and never a protected folder. Entries that cannot be removed (a file still open on Windows)
    // are left for the next cleanup.
    Cleanup cleanUp(std::int64_t limitBytes, juce::Time now = juce::Time::getCurrentTime()) const;

private:
    struct Entry
    {
        juce::File folder;
        std::int64_t bytes = 0;
        juce::Time lastUsed;
    };

    [[nodiscard]] std::vector<Entry> entries() const;
    [[nodiscard]] bool isProtected(const juce::File& folder) const;

    juce::File cache;
    std::vector<juce::File> protectedFolders;
};
} // namespace sideman::engine
