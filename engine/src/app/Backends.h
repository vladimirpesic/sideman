#pragma once

#include "app/Log.h"

#include <juce_core/juce_core.h>

#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace sideman::engine
{
// Routes ggml's diagnostic output into `log` (instead of standard error) while the object exists; afterwards ggml
// writes to standard error again. Only one route may exist at a time, and it must not outlive `log`.
class ComputeLibraryLogRoute
{
public:
    explicit ComputeLibraryLogRoute(Log& log);
    ~ComputeLibraryLogRoute();

    ComputeLibraryLogRoute(const ComputeLibraryLogRoute&) = delete;
    ComputeLibraryLogRoute& operator=(const ComputeLibraryLogRoute&) = delete;
    ComputeLibraryLogRoute(ComputeLibraryLogRoute&&) = delete;
    ComputeLibraryLogRoute& operator=(ComputeLibraryLogRoute&&) = delete;
};

// Loads the compute backends shipped beside the engine executable in `directory` (CPU variants, Vulkan, or the
// statically linked backends) and returns the names of all registered backends, e.g. {"CPU", "Vulkan"}.
std::vector<std::string> loadComputeBackends(const juce::File& directory);

// Loads the compute backends from `directory` on a background thread and logs them. Loading can take many seconds
// (ggml's Metal backend compiles its shader library when it registers), and the engine reports ready without waiting
// for it (plan §8.3). The destructor waits for loading to finish; the loader must not outlive `log`.
class ComputeBackendLoader
{
public:
    ComputeBackendLoader(juce::File directory, Log& log);
    ~ComputeBackendLoader();

    ComputeBackendLoader(const ComputeBackendLoader&) = delete;
    ComputeBackendLoader& operator=(const ComputeBackendLoader&) = delete;
    ComputeBackendLoader(ComputeBackendLoader&&) = delete;
    ComputeBackendLoader& operator=(ComputeBackendLoader&&) = delete;

    // The names of the registered backends once loading has finished; std::nullopt while it runs.
    [[nodiscard]] std::optional<std::vector<std::string>> names() const;

private:
    mutable std::mutex mutex;
    std::optional<std::vector<std::string>> loaded;
    std::thread loader; // last: starts once the members above exist
};
} // namespace sideman::engine
