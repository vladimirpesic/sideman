#include "models/ModelManager.h"

#include "common/AtomicFile.h"
#include "common/Json.h"
#include "common/Sha256.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <span>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr std::size_t hashChunkBytes = std::size_t{1} << 20;
constexpr auto stopPollInterval = std::chrono::milliseconds(100);

std::int64_t modifiedMs(const juce::File& file)
{
    return file.getLastModificationTime().toMilliseconds();
}

// The SHA-256 of a whole file, read in chunks between stop checks.
Result<std::string> hashFile(const juce::File& file, const ModelManager::StopCheck& shouldStop)
{
    juce::FileInputStream stream(file);
    if (!stream.openedOk())
        return makeError("read_failed", "Cannot read " + file.getFullPathName().toStdString() + ".");
    Sha256 hash;
    std::vector<std::byte> chunk(hashChunkBytes);
    for (;;)
    {
        if (shouldStop())
            return makeError("cancelled", "The check was stopped.");
        const int read = stream.read(chunk.data(), static_cast<int>(chunk.size()));
        if (read < 0)
            return makeError("read_failed", "Cannot read " + file.getFullPathName().toStdString() + ".");
        if (read == 0)
            break;
        hash.update(std::span(chunk.data(), static_cast<std::size_t>(read)));
    }
    return hash.finishHex();
}

// Free bytes on the volume of `folder`, or of its nearest existing parent while it does not exist yet.
std::int64_t freeBytesFor(juce::File folder)
{
    while (!folder.isDirectory() && folder.getParentDirectory() != folder)
        folder = folder.getParentDirectory();
    return folder.getBytesFreeOnVolume();
}
} // namespace

std::string_view toString(ModelStatus status) noexcept
{
    switch (status)
    {
    case ModelStatus::missing:
        return "missing";
    case ModelStatus::downloading:
        return "downloading";
    case ModelStatus::paused:
        return "paused";
    case ModelStatus::verifying:
        return "verifying";
    case ModelStatus::ready:
        return "ready";
    case ModelStatus::corrupt:
        return "corrupt";
    }
    return "missing";
}

ModelManager::ModelManager(Manifest manifest, juce::File models, juce::File checksPath)
    : sets(std::move(manifest))
    , modelsFolder(std::move(models))
    , checksFile(std::move(checksPath))
{
    loadChecks();
}

ModelManager::~ModelManager()
{
    {
        const std::scoped_lock lock(mutex);
        stopping = true;
    }
    wake.notify_all();
    hashingDone.notify_all();
    if (verifier.joinable())
        verifier.join();
}

void ModelManager::startVerifier()
{
    const std::scoped_lock lock(mutex);
    if (verifier.joinable() || stopping)
        return;
    wakeRequested = true;
    verifier = std::thread([this] { verifierLoop(); });
}

juce::File ModelManager::fileOf(const ModelFile& file) const
{
    return modelsFolder.getChildFile(juce::String(file.name));
}

juce::File ModelManager::partOf(const ModelFile& file) const
{
    return modelsFolder.getChildFile(juce::String(file.name + ".part"));
}

FileCondition ModelManager::condition(const ModelFile& file) const
{
    const std::scoped_lock lock(mutex);
    return conditionLocked(file);
}

FileCondition ModelManager::conditionLocked(const ModelFile& file) const
{
    const auto path = fileOf(file);
    if (!path.existsAsFile())
        return partOf(file).existsAsFile() ? FileCondition::partial : FileCondition::absent;
    const auto size = path.getSize();
    if (size != file.size)
        return FileCondition::wrongSize;
    const auto check = checks.find(path.getFullPathName().toStdString());
    if (check == checks.end() || check->second.size != size || check->second.modifiedMs != modifiedMs(path))
        return FileCondition::unverified;
    return check->second.sha256 == file.sha256 ? FileCondition::ready : FileCondition::corrupt;
}

Result<FileCondition> ModelManager::verify(const ModelFile& file, const StopCheck& shouldStop)
{
    const auto path = fileOf(file);
    const auto key = path.getFullPathName().toStdString();
    std::int64_t size = 0;
    std::int64_t modified = 0;
    {
        std::unique_lock lock(mutex);
        while (hashing.contains(key))
        {
            lock.unlock(); // the callback may take locks of its own
            if (shouldStop())
                return makeError("cancelled", "The check was stopped.");
            lock.lock();
            hashingDone.wait_for(lock, stopPollInterval, [&] { return !hashing.contains(key); });
        }
        if (const auto current = conditionLocked(file); current != FileCondition::unverified)
            return current;
        hashing.insert(key);
        size = path.getSize();
        modified = modifiedMs(path);
    }

    const auto digest = hashFile(path, shouldStop);

    const std::scoped_lock lock(mutex);
    hashing.erase(key);
    hashingDone.notify_all();
    if (!digest.ok())
        return digest.error();
    // A file that changed while it was hashed stays unverified; the next check hashes the new content.
    if (path.getSize() == size && modifiedMs(path) == modified)
    {
        checks[key] = Check{.size = size, .modifiedMs = modified, .sha256 = digest.value()};
        saveChecksLocked();
    }
    return conditionLocked(file);
}

void ModelManager::recordVerified(const ModelFile& file)
{
    const auto path = fileOf(file);
    const std::scoped_lock lock(mutex);
    checks[path.getFullPathName().toStdString()] =
        Check{.size = path.getSize(), .modifiedMs = modifiedMs(path), .sha256 = file.sha256};
    saveChecksLocked();
}

Result<juce::File> ModelManager::readyFile(const ModelFile& file, const StopCheck& shouldStop)
{
    auto current = condition(file);
    if (current == FileCondition::unverified)
    {
        const auto checked = verify(file, shouldStop);
        if (!checked.ok())
            return checked.error();
        current = checked.value();
    }
    switch (current)
    {
    case FileCondition::ready:
        return fileOf(file);
    case FileCondition::absent:
    case FileCondition::partial:
        return makeError("model_missing", "The model file " + file.name + " has not been downloaded.");
    case FileCondition::unverified:
    case FileCondition::wrongSize:
    case FileCondition::corrupt:
        break;
    }
    return makeError("model_corrupt", "The model file " + file.name + " is damaged; download it again.");
}

void ModelManager::setDownloadActivity(const std::string& jobId, const std::vector<std::string>& setIds,
                                       ModelStatus state)
{
    const std::scoped_lock lock(mutex);
    activities[jobId] = Activity{.setIds = setIds, .state = state};
}

void ModelManager::endDownloadActivity(const std::string& jobId)
{
    {
        const std::scoped_lock lock(mutex);
        activities.erase(jobId);
        wakeRequested = true;
    }
    wake.notify_all();
}

std::optional<ModelStatus> ModelManager::activityFor(const std::string& setId) const
{
    for (const auto& [job, activity] : activities)
    {
        if (std::ranges::find(activity.setIds, setId) != activity.setIds.end())
            return activity.state;
    }
    return std::nullopt;
}

ModelStatus ModelManager::status(const ModelSet& set)
{
    bool unverified = false;
    ModelStatus result = ModelStatus::ready;
    {
        const std::scoped_lock lock(mutex);
        if (const auto activity = activityFor(set.id))
            return *activity;
        bool missing = false;
        bool corrupt = false;
        for (const auto& file : set.files)
        {
            switch (conditionLocked(file))
            {
            case FileCondition::absent:
            case FileCondition::partial:
                missing = true;
                break;
            case FileCondition::wrongSize:
            case FileCondition::corrupt:
                corrupt = true;
                break;
            case FileCondition::unverified:
                unverified = true;
                break;
            case FileCondition::ready:
                break;
            }
        }
        // Precedence: what the user must do first. A damaged file needs a download, as does a missing one; a file
        // that is only waiting for its check needs nothing.
        if (corrupt)
            result = ModelStatus::corrupt;
        else if (missing)
            result = ModelStatus::missing;
        else if (unverified)
            result = ModelStatus::verifying;
        if (unverified)
            wakeRequested = true;
    }
    if (unverified)
        wake.notify_all();
    return result;
}

Result<std::int64_t> ModelManager::removeSet(std::string_view setId)
{
    const auto target = std::ranges::find(sets.sets, setId, &ModelSet::id);
    if (target == sets.sets.end())
        return makeError("unknown_set", "There is no model set " + std::string(setId) + ".");
    // Files another ready set needs stay.
    std::set<std::string, std::less<>> kept;
    for (const auto& other : sets.sets)
    {
        if (other.id == target->id)
            continue;
        if (const auto state = status(other); state == ModelStatus::ready || state == ModelStatus::verifying)
        {
            for (const auto& file : other.files)
                kept.insert(file.name);
        }
    }
    std::unique_lock lock(mutex);
    if (activityFor(target->id))
        return makeError("set_busy", "The model set is being downloaded.");
    hashingDone.wait(lock,
                     [&]
                     {
                         return std::ranges::none_of(
                             target->files, [&](const ModelFile& file)
                             { return hashing.contains(fileOf(file).getFullPathName().toStdString()); });
                     });
    std::int64_t freed = 0;
    for (const auto& file : target->files)
    {
        if (kept.contains(file.name))
            continue;
        for (const auto& path : {fileOf(file), partOf(file)})
        {
            if (!path.existsAsFile())
                continue;
            const auto size = path.getSize();
            if (!path.deleteFile())
                return makeError("delete_failed", "Cannot delete " + path.getFullPathName().toStdString());
            freed += size;
        }
        checks.erase(fileOf(file).getFullPathName().toStdString());
    }
    saveChecksLocked();
    return freed;
}

std::int64_t ModelManager::bytesOnDisk(const ModelSet& set) const
{
    std::int64_t total = 0;
    for (const auto& file : set.files)
    {
        if (const auto path = fileOf(file); path.existsAsFile())
            total += path.getSize();
        else if (const auto part = partOf(file); part.existsAsFile())
            total += part.getSize();
    }
    return total;
}

std::string ModelManager::reportJson()
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("folder", modelsFolder.getFullPathName().toStdString());
    std::int64_t totalOnDisk = 0;
    std::set<std::string, std::less<>> counted; // a file shared by two sets is on disk once
    auto list = root.setArray("sets");
    for (const auto& set : sets.sets)
    {
        const auto state = status(set);
        auto entry = list.appendObject();
        entry.set("id", set.id)
            .set("display_name", set.displayName)
            .set("status", toString(state))
            .set("size_bytes", set.totalSize())
            .set("on_disk_bytes", bytesOnDisk(set))
            .set("licence", set.licence);
        auto usedBy = entry.setArray("used_by");
        for (const auto& job : set.usedBy)
            usedBy.append(job);
        std::optional<std::string> job;
        {
            const std::scoped_lock lock(mutex);
            for (const auto& [id, activity] : activities)
            {
                if (std::ranges::find(activity.setIds, set.id) != activity.setIds.end())
                    job = id;
            }
        }
        if (job)
            entry.set("download_job_id", *job);
        else
            entry.setNull("download_job_id");
        for (const auto& file : set.files)
        {
            if (!counted.insert(file.name).second)
                continue;
            if (const auto path = fileOf(file); path.existsAsFile())
                totalOnDisk += path.getSize();
            else if (const auto part = partOf(file); part.existsAsFile())
                totalOnDisk += part.getSize();
        }
    }
    root.set("total_on_disk_bytes", totalOnDisk).set("free_bytes", freeBytesFor(modelsFolder));
    return writer.toString();
}

bool ModelManager::hasUnverifiedFiles() const
{
    const std::scoped_lock lock(mutex);
    for (const auto& set : sets.sets)
    {
        for (const auto& file : set.files)
        {
            if (conditionLocked(file) == FileCondition::unverified)
                return true;
        }
    }
    return false;
}

void ModelManager::verifierLoop()
{
    const auto shouldStop = [this]
    {
        return stopping.load();
    };
    for (;;)
    {
        {
            std::unique_lock lock(mutex);
            wake.wait(lock, [this] { return wakeRequested || stopping; });
            if (stopping)
                return;
            wakeRequested = false;
        }
        if (!hasUnverifiedFiles())
            continue;
        std::set<std::string, std::less<>> seen;
        for (const auto& set : sets.sets)
        {
            for (const auto& file : set.files)
            {
                if (shouldStop())
                    return;
                // A file that cannot be read stays unverified and is tried again on the next wake.
                if (seen.insert(file.name).second && condition(file) == FileCondition::unverified)
                    static_cast<void>(verify(file, shouldStop));
            }
        }
    }
}

void ModelManager::loadChecks()
{
    const auto text = checksFile.loadFileAsString().toStdString();
    const auto document = json::Document::parse(text);
    if (!document.ok() || document.value().root()["version"].asInt64() != 1)
        return; // no file yet, or an unreadable one: every file is checked again
    const auto files = document.value().root()["files"];
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const auto entry = files.at(i);
        const auto path = entry["path"].asString();
        const auto size = entry["size"].asInt64();
        const auto modified = entry["modified_ms"].asInt64();
        const auto digest = entry["sha256"].asString();
        if (path && size && modified && digest)
            checks[*path] = Check{.size = *size, .modifiedMs = *modified, .sha256 = *digest};
    }
}

void ModelManager::saveChecksLocked() const
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("version", 1);
    auto files = root.setArray("files");
    for (const auto& [path, check] : checks)
    {
        files.appendObject()
            .set("path", path)
            .set("size", check.size)
            .set("modified_ms", check.modifiedMs)
            .set("sha256", check.sha256);
    }
    // A record that cannot be saved only means the file is checked again at the next start.
    static_cast<void>(checksFile.getParentDirectory().createDirectory());
    static_cast<void>(writeFileAtomically(checksFile, writer.toString()));
}
} // namespace sideman::engine
