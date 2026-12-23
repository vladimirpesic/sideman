#pragma once

#include "common/Result.h"
#include "models/Manifest.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace sideman::engine
{
// The status of a model set (plan §8.6, GET /v1/models).
enum class ModelStatus
{
    missing,     // a file is absent or only partly downloaded
    downloading, // a download job is fetching the set
    paused,      // that download job is paused
    verifying,   // a file is being checked against its SHA-256
    ready,       // every file is present and verified
    corrupt,     // a file has the wrong size or content (a download repairs it)
};

std::string_view toString(ModelStatus status) noexcept;

// What is on disk for one manifest file.
enum class FileCondition
{
    absent,     // neither the file nor a partial download
    partial,    // only <name>.part, from an interrupted download
    unverified, // present with the manifest's size, not yet checked (or changed since it was checked)
    ready,      // present and checked: its SHA-256 matches the manifest
    wrongSize,  // present with another size
    corrupt,    // present with the manifest's size but another SHA-256
};

// Keeps track of the model files in the models folder (plan §8.9): which are present, which have been verified by
// SHA-256 (every file is verified before use, .claude/rules/engine.md), and what the download jobs are doing.
// Verification results are remembered in <app data>/model-checks.json by path, size and modification time, so a
// file is hashed again only when it changes. Files that appear unverified are checked by a background thread.
class ModelManager
{
public:
    // Stops the background checks; a hash in progress ends at its next chunk.
    using StopCheck = std::function<bool()>;

    ModelManager(Manifest manifest, juce::File models, juce::File checksPath);
    ~ModelManager();

    ModelManager(const ModelManager&) = delete;
    ModelManager& operator=(const ModelManager&) = delete;
    ModelManager(ModelManager&&) = delete;
    ModelManager& operator=(ModelManager&&) = delete;

    [[nodiscard]] const Manifest& manifest() const noexcept { return sets; }

    [[nodiscard]] const juce::File& folder() const noexcept { return modelsFolder; }

    // Starts the background verification thread (once).
    void startVerifier();

    // The body of GET /v1/models; wakes the background verification when it finds unverified files.
    [[nodiscard]] std::string reportJson();

    // The status of one set.
    [[nodiscard]] ModelStatus status(const ModelSet& set);

    [[nodiscard]] FileCondition condition(const ModelFile& file) const;

    // Checks a present file against the manifest now, unless a still-valid check exists; waits while another check
    // runs. Returns the file's condition afterwards (ready, corrupt, wrongSize or absent); error "cancelled" when
    // `shouldStop` returned true, "read_failed" when the file cannot be read.
    Result<FileCondition> verify(const ModelFile& file, const StopCheck& shouldStop);

    // Records a file that a download has just verified while writing it (hash computed over the received bytes).
    void recordVerified(const ModelFile& file);

    // The verified file, checking it first when needed (for loading a model, P3.2); errors "model_missing",
    // "model_corrupt", "cancelled", "read_failed".
    Result<juce::File> readyFile(const ModelFile& file, const StopCheck& shouldStop);

    // A download job announces what it is doing with which sets; the sets report downloading, paused or verifying
    // until the activity ends.
    void setDownloadActivity(const std::string& jobId, const std::vector<std::string>& setIds, ModelStatus state);
    void endDownloadActivity(const std::string& jobId);

    // Deletes the files of the set `setId` that no other ready set uses, with their partial downloads and check
    // records (after any check of them ends); returns the bytes freed. Errors "unknown_set", "set_busy" while a
    // download job works on it, "delete_failed".
    Result<std::int64_t> removeSet(std::string_view setId);

    // Bytes of the manifest's files (and their partial downloads) present in the models folder.
    [[nodiscard]] std::int64_t bytesOnDisk(const ModelSet& set) const;

private:
    struct Check
    {
        std::int64_t size = 0;
        std::int64_t modifiedMs = 0;
        std::string sha256;
    };

    struct Activity
    {
        std::vector<std::string> setIds;
        ModelStatus state = ModelStatus::downloading;
    };

    [[nodiscard]] juce::File fileOf(const ModelFile& file) const;
    [[nodiscard]] juce::File partOf(const ModelFile& file) const;
    [[nodiscard]] FileCondition conditionLocked(const ModelFile& file) const;             // the caller holds `mutex`
    [[nodiscard]] std::optional<ModelStatus> activityFor(const std::string& setId) const; // the caller holds `mutex`
    void loadChecks();
    void saveChecksLocked() const; // the caller holds `mutex`
    void verifierLoop();
    [[nodiscard]] bool hasUnverifiedFiles() const;

    Manifest sets;
    juce::File modelsFolder;
    juce::File checksFile;

    mutable std::mutex mutex;
    std::map<std::string, Check, std::less<>> checks;        // by full path
    std::map<std::string, Activity, std::less<>> activities; // by job id
    std::set<std::string, std::less<>> hashing;              // full paths being hashed now
    std::condition_variable hashingDone;

    std::condition_variable wake;
    bool wakeRequested = false;
    std::atomic<bool> stopping{false};
    std::thread verifier;
};
} // namespace sideman::engine
