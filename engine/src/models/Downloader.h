#pragma once

#include "common/Result.h"
#include "models/Manifest.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <functional>

namespace sideman::engine
{
// How a download is steered by its job (plan §8.6: downloads can be paused, resumed and cancelled).
struct DownloadControl
{
    std::function<bool()> cancelled;
    std::function<bool()> pauseRequested;
    // Called when the download stops for a pause; blocks until the job is resumed (true) or cancelled (false).
    std::function<bool()> waitWhilePaused;
    // Bytes of the file held on disk so far, after every chunk.
    std::function<void(std::int64_t bytesOnDisk)> progress;
};

// Downloads one manifest file over HTTPS (certificates verified) into <folder>/<name>.part, continuing what that
// partial file already holds with a range request, hashes it while it arrives, checks its size and SHA-256 and only
// then renames it to its final name. Network failures are retried with back-off, resuming each time; a pause closes
// the connection and the download resumes from the partial file. Returns the bytes received over the network.
// Errors: "cancelled", "network_unavailable", "download_failed" (the message says why), "write_failed",
// "corrupt_download" (the finished file did not match the manifest; the partial file is removed).
Result<std::int64_t> downloadFile(const ModelFile& file, const juce::File& folder, const DownloadControl& control);

// Whether this computer can download at all: on Linux the engine loads libcurl when it first downloads (plan §9.2),
// and a missing libcurl is reported as "network_unavailable" instead of failing later.
Result<void> checkNetworkAvailable();

// Keeps the models folder out of backups (macOS: Time Machine through NSURLIsExcludedFromBackupKey, plan §8.9);
// nothing to do elsewhere. Failure is harmless and ignored.
void excludeFromBackup(const juce::File& folder);
} // namespace sideman::engine
