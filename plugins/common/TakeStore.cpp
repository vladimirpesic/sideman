#include "common/TakeStore.h"

#include "common/Sha256.h"

#include <algorithm>
#include <array>

namespace sideman
{
namespace
{
constexpr std::size_t hashChunk = std::size_t{1} << 20;

// A file name made only of characters every file system takes.
std::string safeName(const std::string& name)
{
    std::string safe;
    for (const char c : name)
    {
        const bool allowed = std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_' || c == ' '
                             || c == '.' || static_cast<unsigned char>(c) >= 0x80;
        safe.push_back(allowed ? c : '_');
    }
    while (!safe.empty() && (safe.back() == ' ' || safe.back() == '.'))
        safe.pop_back();
    return safe.empty() ? std::string("Sideman take") : safe;
}

// Moves a file, copying it when the two folders are on different volumes.
bool moveFile(const juce::File& from, const juce::File& to)
{
    return from.moveFileTo(to) || (from.copyFileTo(to) && from.deleteFile());
}
} // namespace

Result<std::string> sha256OfFile(const juce::File& file)
{
    juce::FileInputStream in(file);
    if (!in.openedOk())
        return makeError("file_unreadable", "Cannot read " + file.getFullPathName().toStdString());
    Sha256 hash;
    std::vector<std::byte> chunk(hashChunk);
    for (;;)
    {
        const auto read = in.read(chunk.data(), static_cast<int>(chunk.size()));
        if (read <= 0)
            break;
        hash.update(std::span<const std::byte>(chunk.data(), static_cast<std::size_t>(read)));
    }
    return hash.finishHex();
}

TakeStore::TakeStore(StorageLocations storage, std::string projectId)
    : locations(std::move(storage))
    , project(std::move(projectId))
{
}

std::string TakeStore::newId()
{
    return juce::Uuid().toDashedString().toLowerCase().toStdString();
}

Result<TakeInfo> TakeStore::add(TakeInfo take)
{
    const juce::File file(juce::String(take.file));
    if (take.file.empty() || !file.existsAsFile())
        return makeError("take_missing", "The take's file is missing: " + take.file);
    auto hash = sha256OfFile(file);
    if (!hash.ok())
        return hash.error();
    take.sha256 = hash.value();
    if (take.id.empty())
        take.id = newId();
    std::erase_if(takes, [&](const TakeInfo& existing) { return existing.id == take.id; });
    takes.push_back(take);
    return take;
}

Result<void> TakeStore::update(TakeInfo take)
{
    const auto found = std::ranges::find(takes, take.id, &TakeInfo::id);
    if (found == takes.end())
        return makeError("take_not_found", "There is no take " + take.id);
    auto hash = sha256OfFile(juce::File(juce::String(take.file)));
    if (!hash.ok())
        return makeError("take_missing", "The take's file is missing: " + take.file);
    take.sha256 = hash.value();
    *found = std::move(take);
    return {};
}

void TakeStore::remove(const std::string& id)
{
    // Found first, then erased: `id` may be the stored take's own, which erasing moves over.
    if (const auto found = std::ranges::find(takes, id, &TakeInfo::id); found != takes.end())
        takes.erase(found);
}

void TakeStore::move(const std::string& id, std::size_t index)
{
    const auto found = std::ranges::find(takes, id, &TakeInfo::id);
    if (found == takes.end())
        return;
    auto take = std::move(*found);
    takes.erase(found);
    takes.insert(takes.begin() + static_cast<std::ptrdiff_t>(std::min(index, takes.size())), std::move(take));
}

void TakeStore::insert(TakeInfo take, std::size_t index)
{
    takes.insert(takes.begin() + static_cast<std::ptrdiff_t>(std::min(index, takes.size())), std::move(take));
}

void TakeStore::setNotes(const std::string& id, const std::string& notes)
{
    const auto found = std::ranges::find(takes, id, &TakeInfo::id);
    if (found != takes.end())
        found->notes = notes;
}

void TakeStore::restore(std::vector<TakeInfo> saved)
{
    takes = std::move(saved);
}

const TakeInfo* TakeStore::find(const std::string& id) const
{
    const auto found = std::ranges::find(takes, id, &TakeInfo::id);
    return found == takes.end() ? nullptr : &*found;
}

TakeFileState TakeStore::fileState(const TakeInfo& take)
{
    const juce::File file(juce::String(take.file));
    if (!file.existsAsFile())
        return TakeFileState::missing;
    const auto hash = sha256OfFile(file);
    return hash.ok() && hash.value() == take.sha256 ? TakeFileState::present : TakeFileState::changed;
}

juce::File TakeStore::keptFolder() const
{
    return locations.keptTakesDirectory().getChildFile(juce::String(project));
}

Result<int> TakeStore::keepTakes()
{
    const auto folder = keptFolder();
    int moved = 0;
    for (auto& take : takes)
    {
        const juce::File file(juce::String(take.file));
        if (!file.existsAsFile() || file.isAChildOf(folder))
            continue;
        if (!file.isAChildOf(locations.cache))
            continue; // only takes in the cache move; other files stay where they are
        if (!folder.createDirectory())
            return makeError("write_failed", "Cannot create " + folder.getFullPathName().toStdString());
        const auto target = folder.getChildFile(juce::String(take.id) + ".wav");
        if (!moveFile(file, target))
            return makeError("write_failed", "Cannot keep the take " + take.id);
        // The take's notes go with it (plan §8.9).
        const auto notes = file.withFileExtension("notes.json");
        if (notes.existsAsFile())
            static_cast<void>(moveFile(notes, target.withFileExtension("notes.json")));
        take.file = target.getFullPathName().toStdString();
        ++moved;
    }
    return moved;
}

Result<juce::File> TakeStore::exportTake(const std::string& id, const std::string& baseName) const
{
    const auto* take = find(id);
    if (take == nullptr)
        return makeError("take_not_found", "There is no take " + id);
    const juce::File file(juce::String(take->file));
    if (!file.existsAsFile())
        return makeError("take_missing", "The take's file is missing: " + take->file);
    const auto exports = locations.exportsDirectory();
    if (!exports.createDirectory())
        return makeError("write_failed", "Cannot create " + exports.getFullPathName().toStdString());
    const auto target = exports.getNonexistentChildFile(juce::String(safeName(baseName)), ".wav", false);
    if (!file.copyFileTo(target))
        return makeError("write_failed", "Cannot write " + target.getFullPathName().toStdString());
    return target;
}
} // namespace sideman
