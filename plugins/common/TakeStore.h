#pragma once

#include "common/Result.h"
#include "common/StorageLocations.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sideman
{
// What Sideman knows about a take (task P6.4, plan §8.5, §8.9).
struct TakeInfo
{
    std::string id;   // a UUID
    std::string file; // the take's WAV: in the cache's results until the project is saved, then a kept take
    std::string sha256;
    double startSeconds = 0.0; // where it plays in the project
    double startQuarterNotes = 0.0;
    double lengthSeconds = 0.0;
    std::string instrument;
    std::string captionUsed;
    std::int64_t seed = 0;
    std::string quality; // draft, good, best
    double bpm = 120.0;  // the tempo it was generated at
    std::string timeSignature;
    std::string keyscale; // empty when generated without a key
    std::string created;  // when it was made (ISO 8601, UTC); empty for takes saved before it was recorded
    std::string notes;    // its notes (<take>.notes.json beside the file): "" not written out, "ready" or "failed"

    bool operator==(const TakeInfo&) const = default;
};

enum class TakeFileState
{
    present,
    missing, // e.g. a project opened on another computer
    changed, // the file's content is not the take's any more
};

// The takes of one project (task P6.4): their metadata with each file's SHA-256, keeping them when the project is
// saved (moved from the cache into <app data>/takes/<project id>/ with their .notes.json, plan §8.9), and copies for
// export into <app data>/exports/, which is never cleaned up automatically. Message thread or worker only.
class TakeStore
{
public:
    TakeStore(StorageLocations storage, std::string projectId);

    static std::string newId();

    // Adds a take whose file exists, hashing it; a take without an id gets one. Error "take_missing".
    Result<TakeInfo> add(TakeInfo take);
    void remove(const std::string& id);
    // Replaces a take's record in place (a fitted take: new file, tempo, length and start), hashing its file; errors
    // "take_not_found", "take_missing".
    Result<void> update(TakeInfo take);
    // Records a take's notes state ("", "ready" or "failed"); nothing happens for an unknown take.
    void setNotes(const std::string& id, const std::string& notes);
    // Moves a take to `index` in the order (the tray's reorder).
    void move(const std::string& id, std::size_t index);
    // Puts a removed take back at `index` (Undo), as it was.
    void insert(TakeInfo take, std::size_t index);
    void restore(std::vector<TakeInfo> saved);

    [[nodiscard]] const TakeInfo* find(const std::string& id) const;

    [[nodiscard]] const std::vector<TakeInfo>& all() const noexcept { return takes; }

    [[nodiscard]] static TakeFileState fileState(const TakeInfo& take);

    // Moves every take that is still in the cache into the kept takes, with its notes; returns how many moved.
    Result<int> keepTakes();
    // A copy of the take in the exports folder, named `baseName` (with a number added when the name is taken).
    [[nodiscard]] Result<juce::File> exportTake(const std::string& id, const std::string& baseName) const;

    [[nodiscard]] juce::File keptFolder() const;

    [[nodiscard]] const std::string& projectId() const noexcept { return project; }

private:
    StorageLocations locations;
    std::string project;
    std::vector<TakeInfo> takes;
};

// The SHA-256 of a file's content as 64 lowercase hexadecimal digits; error "file_unreadable".
Result<std::string> sha256OfFile(const juce::File& file);
} // namespace sideman
