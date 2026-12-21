#pragma once

#include "app/Log.h"

#include <juce_core/juce_core.h>

#include <string>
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
} // namespace sideman::engine
