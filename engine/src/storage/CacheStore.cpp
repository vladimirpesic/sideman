#include "storage/CacheStore.h"

#include "storage/PathGuard.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <system_error>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr std::array<const char*, 3> entryKinds{"inputs", "results", "analysis"};
constexpr const char* usedMarker = ".last-used";

// A single folder name taken from an id: anything that could leave the folder is replaced.
juce::String folderName(std::string_view id)
{
    auto name = juce::String::fromUTF8(id.data(), static_cast<int>(id.size()));
    name = juce::File::createLegalFileName(name).replaceCharacters("/\\", "__");
    return name.isEmpty() || name == "." || name == ".." ? juce::String("_") : name;
}
} // namespace

CacheStore::CacheStore(juce::File cacheRoot, std::vector<juce::File> protectedFolderList)
    : cache(std::move(cacheRoot))
    , protectedFolders(std::move(protectedFolderList))
{
}

juce::File CacheStore::inputsFolder() const
{
    return cache.getChildFile("inputs");
}

juce::File CacheStore::resultsFolder(std::string_view jobId) const
{
    return cache.getChildFile("results").getChildFile(folderName(jobId));
}

juce::File CacheStore::analysisFolder(std::string_view analysisId) const
{
    return cache.getChildFile("analysis").getChildFile(folderName(analysisId));
}

void CacheStore::touch(const juce::File& file) const
{
    for (const auto* kind : entryKinds)
    {
        const auto kindFolder = cache.getChildFile(kind);
        if (!file.isAChildOf(kindFolder))
            continue;
        auto entry = file;
        while (entry.getParentDirectory() != kindFolder)
            entry = entry.getParentDirectory();
        if (entry.isDirectory())
        {
            // An empty marker file whose modification time is the time of use.
            const auto marker = entry.getChildFile(usedMarker);
            if (marker.create().wasOk())
                static_cast<void>(marker.setLastModificationTime(juce::Time::getCurrentTime()));
        }
        return;
    }
}

bool CacheStore::isProtected(const juce::File& folder) const
{
    return std::ranges::any_of(protectedFolders, [&](const juce::File& kept)
                               { return folder == kept || folder.isAChildOf(kept) || kept.isAChildOf(folder); });
}

std::vector<CacheStore::Entry> CacheStore::entries() const
{
    std::vector<Entry> found;
    for (const auto* kind : entryKinds)
    {
        const auto kindFolder = cache.getChildFile(kind);
        for (const auto& item :
             kindFolder.findChildFiles(juce::File::findFilesAndDirectories, false, "*", juce::File::FollowSymlinks::no))
        {
            Entry entry{.folder = item, .bytes = 0, .lastUsed = item.getLastModificationTime()};
            if (item.isDirectory() && !item.isSymbolicLink())
            {
                // An entry was last used when one of its files was last written or touched; a folder's own time
                // counts only while it holds no files (it cannot be set on every system).
                bool hasFiles = false;
                for (const auto& file :
                     item.findChildFiles(juce::File::findFiles, true, "*", juce::File::FollowSymlinks::no))
                {
                    entry.bytes += file.isSymbolicLink() ? 0 : file.getSize();
                    entry.lastUsed = hasFiles ? std::max(entry.lastUsed, file.getLastModificationTime())
                                              : file.getLastModificationTime();
                    hasFiles = true;
                }
            }
            else if (!item.isSymbolicLink())
            {
                entry.bytes = item.getSize();
            }
            found.push_back(std::move(entry));
        }
    }
    return found;
}

std::int64_t CacheStore::sizeBytes() const
{
    std::int64_t total = 0;
    for (const auto& entry : entries())
        total += entry.bytes;
    return total;
}

CacheStore::Cleanup CacheStore::cleanUp(std::int64_t limitBytes, juce::Time now) const
{
    auto all = entries();
    Cleanup report;
    for (const auto& entry : all)
        report.remainingBytes += entry.bytes;
    if (report.remainingBytes <= limitBytes)
        return report;
    std::ranges::sort(all, [](const Entry& a, const Entry& b) { return a.lastUsed < b.lastUsed; });
    const auto keepAfter = now
                           - juce::RelativeTime::hours(
                               static_cast<double>(std::chrono::duration_cast<std::chrono::hours>(minimumAge).count()));
    for (const auto& entry : all)
    {
        if (report.remainingBytes <= limitBytes || entry.lastUsed > keepAfter)
            break;
        if (isProtected(entry.folder))
            continue;
        // std::filesystem removes a symbolic link itself and never follows it, also inside the entry.
        std::error_code error;
        std::filesystem::remove_all(PathGuard::toPath(entry.folder.getFullPathName()), error);
        const bool removed = !error;
        if (!removed)
            continue;
        ++report.removedEntries;
        report.removedBytes += entry.bytes;
        report.remainingBytes -= entry.bytes;
    }
    return report;
}
} // namespace sideman::engine
