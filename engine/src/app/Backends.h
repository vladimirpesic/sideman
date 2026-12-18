#pragma once

#include "app/Log.h"

#include <juce_core/juce_core.h>

#include <string>
#include <vector>

namespace sideman::engine
{
// Routes ggml's diagnostic output into `log` (instead of standard error) for the rest of the process.
void routeComputeLibraryLogTo(Log& log);

// Loads the compute backends shipped beside the engine executable in `directory` (CPU variants, Vulkan, or the
// statically linked backends) and returns the names of all registered backends, e.g. {"CPU", "Vulkan"}.
std::vector<std::string> loadComputeBackends(const juce::File& directory);
} // namespace sideman::engine
