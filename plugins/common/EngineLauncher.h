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

// The engine executable inside the plugin package whose binary is `pluginBinary` (plan §8.3, §9.5). If the binary's
// grandparent folder is `Contents` (a bundle: VST3 on every platform, AU, CLAP on macOS), the engine is under
// Contents/Resources; otherwise (a single-file CLAP on Windows and Linux) it is under Resources beside the binary.
[[nodiscard]] juce::File engineInPluginPackage(const juce::File& pluginBinary);
// The licence notices in the same package (Resources/licenses/THIRD_PARTY_NOTICES.md, cmake/EmbedEngine.cmake).
[[nodiscard]] juce::File noticesInPluginPackage(const juce::File& pluginBinary);
// A user document in the same package (Resources/docs/<name>: USER_GUIDE.md, DAW_SETUP.md, TROUBLESHOOTING.md).
[[nodiscard]] juce::File documentInPluginPackage(const juce::File& pluginBinary, const juce::String& name);

// Finds the running engine of this protocol, or starts one and waits until it is healthy (plan §8.3).
class EngineLauncher
{
public:
    static constexpr std::chrono::milliseconds pollInterval{100};
    static constexpr std::chrono::milliseconds launchTimeout{20000};
    static constexpr std::chrono::milliseconds relaunchInterval{2000};

    // `engineExecutable` is the engine binary to start when none is running (inside the plugin's own bundle).
    EngineLauncher(juce::File engineExecutable, StorageLocations locations, int protocol);

    // The engine named by the discovery file, if it answers /v1/health with its token and the expected protocol.
    [[nodiscard]] Result<EngineConnection> discover() const;

    // discover(); on failure starts the engine and polls the discovery file until the engine is healthy or the
    // launch timeout passes, starting it again every relaunchInterval meanwhile (an engine still stopping holds the
    // instance lock). `shouldStop` is checked between polls so the caller can abandon the wait.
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
