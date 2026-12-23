#pragma once

#include <chrono>
#include <optional>

namespace sideman::engine
{
struct EngineOptions
{
    // Stop after this long without requests or jobs; when absent, the setting of <app data>/settings.json applies
    // (plan §8.3: 10 minutes by default).
    std::optional<std::chrono::seconds> idleTimeout;
    // Accept the study settings of audio.generate (the generation settings study, plan §6.11, task P5.6). The plugin
    // never starts the engine this way.
    bool study = false;
};

// Process exit codes of sideman-engine.
inline constexpr int exitSuccess = 0;
inline constexpr int exitFailure = 1;
inline constexpr int exitUsage = 2;
inline constexpr int exitAlreadyRunning = 3; // another engine of the same protocol holds the lock (plan §8.3)

// Runs the engine until it is asked to shut down, receives SIGINT/SIGTERM, or has been idle for
// `options.idleTimeout`; returns the process exit code.
int runEngine(const EngineOptions& options);
} // namespace sideman::engine
