#pragma once

#include "common/EngineLauncher.h"

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <mutex>
#include <optional>
#include <string>

namespace sideman
{
// The plugin's model without any UI (plan §8.2). In this version it manages the connection to the shared engine on a
// background worker: it finds or starts the engine, checks its health while the status is being watched (so that an
// unwatched engine can still reach its idle shutdown, plan §8.3), and restarts it on request. Status changes are
// announced on the message thread through statusBroadcaster().
class SidemanCore final : private juce::Thread
{
public:
    enum class EngineState
    {
        notStarted,
        starting,
        restarting,
        ready,
        failed
    };

    struct EngineStatus
    {
        EngineState state = EngineState::notStarted;
        std::string errorCode;                   // set when state == failed
        std::optional<std::string> activeDevice; // from the engine's health report
    };

    static constexpr int healthCheckIntervalMs = 2000;

    // `engineExecutable` is the engine inside the plugin's bundle; `storage` holds the per-user folders, or the reason
    // they could not be resolved.
    SidemanCore(const juce::File& engineExecutable, const Result<StorageLocations>& storage);
    ~SidemanCore() override;

    SidemanCore(const SidemanCore&) = delete;
    SidemanCore& operator=(const SidemanCore&) = delete;
    SidemanCore(SidemanCore&&) = delete;
    SidemanCore& operator=(SidemanCore&&) = delete;

    // While watched, the worker finds or starts the engine and checks its health every healthCheckIntervalMs.
    // Starting to watch always re-checks the engine.
    void setEngineWatched(bool shouldWatch);

    // Stops the engine and starts it again, in the background.
    void restartEngine();

    [[nodiscard]] EngineStatus engineStatus() const;

    // Sends a change message (on the message thread) whenever engineStatus() changes.
    [[nodiscard]] juce::ChangeBroadcaster& statusBroadcaster() noexcept { return broadcaster; }

    // The engine executable inside the plugin package that contains this plugin binary (plan §8.3, §9.5).
    static juce::File bundledEngineExecutable();

private:
    enum class Request
    {
        none,
        connect,
        restart
    };

    void run() override;
    void connect(EngineState whileConnecting);
    void restart();
    void checkHealth();
    void setStatus(EngineStatus status);

    const std::optional<EngineLauncher> launcher;
    const std::string storageError;

    mutable std::mutex mutex;
    EngineStatus status;
    Request pending = Request::none;
    bool watched = false;
    std::optional<EngineClient> client;

    juce::ChangeBroadcaster broadcaster;
};
} // namespace sideman
