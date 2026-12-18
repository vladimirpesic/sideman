#pragma once

#include "common/DiscoveryFile.h"
#include "common/EngineClient.h"
#include "common/Result.h"
#include "common/StorageLocations.h"

#include <juce_core/juce_core.h>

#include <chrono>
#include <functional>

namespace sideman
{
// A healthy engine and the client that talks to it.
struct EngineConnection
{
    EngineDiscovery discovery;
    EngineHealth health;
    EngineClient client;
};

// Finds the running engine of this protocol, or starts one and waits until it is healthy (plan §8.3).
class EngineLauncher
{
public:
    static constexpr std::chrono::milliseconds pollInterval{100};
    static constexpr std::chrono::milliseconds launchTimeout{20000};

    // `engineExecutable` is the engine binary to start when none is running (inside the plugin's own bundle).
    EngineLauncher(juce::File engineExecutable, StorageLocations locations, int protocol);

    // The engine named by the discovery file, if it answers /v1/health with its token and the expected protocol.
    [[nodiscard]] Result<EngineConnection> discover() const;

    // discover(); on failure starts the engine and polls the discovery file until the engine is healthy or the
    // launch timeout passes. `shouldStop` is checked between polls so the caller can abandon the wait.
    // Error codes: "engine_missing", "engine_launch_failed", "engine_start_timeout", "cancelled".
    [[nodiscard]] Result<EngineConnection> connect(const std::function<bool()>& shouldStop) const;

    // Starts the engine as a detached background process that outlives this process and inherits none of its open
    // files.
    [[nodiscard]] Result<void> launch() const;

    [[nodiscard]] const juce::File& executable() const noexcept { return engine; }

private:
    juce::File engine;
    StorageLocations storage;
    int engineProtocol;
};
} // namespace sideman
