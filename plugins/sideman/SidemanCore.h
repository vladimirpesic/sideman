#pragma once

#include "common/EngineLauncher.h"
#include "common/JobTracker.h"

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace sideman
{
// The plugin's model without any UI (plan §8.2). It manages the connection to the shared engine on a background
// worker: it finds or starts the engine, checks its health while the status is being watched (so that an unwatched
// engine can still reach its idle shutdown, plan §8.3), restarts it on request, and follows the instance's jobs
// whether or not the editor is open (plan §8.3 item 7, task P6.3). Status changes are announced on the message thread
// through statusBroadcaster(), job changes through jobsBroadcaster().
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
    static constexpr int jobPollMs = 1000; // the long-poll for news of a running job
    static constexpr int jobIdleMs = 10;   // between job polls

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

    // The instance's jobs: submit, cancel, retry and read them from any thread but the audio thread.
    [[nodiscard]] JobTracker& jobs() noexcept { return tracker; }

    // Queues a job and wakes the worker; returns the tracker's id for it.
    std::string submitJob(std::string type, std::string params);

    // The engine's synchronous routes (prompt suggestions and checks, models) off the message thread: `done` receives
    // the response body, or the error ("engine_not_running" before the engine is connected), on the message thread,
    // unless the core has been destroyed by then.
    using ResponseHandler = std::function<void(Result<std::string>)>;
    void get(std::string path, ResponseHandler done);
    void post(std::string path, std::string body, ResponseHandler done);
    void put(std::string path, std::string body, ResponseHandler done);

    // Sends a change message (on the message thread) whenever a job changes.
    [[nodiscard]] juce::ChangeBroadcaster& jobsBroadcaster() noexcept { return jobBroadcaster; }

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

    enum class Method
    {
        get,
        post,
        put,
    };

    void request(Method method, std::string path, std::string body, ResponseHandler done);
    void run() override;
    void connect(EngineState whileConnecting);
    void restart();
    void checkHealth();
    Result<EngineClient> connectForJobs();
    void setStatus(EngineStatus status);

    const std::optional<EngineLauncher> launcher;
    const std::string storageError;

    mutable std::mutex mutex;
    EngineStatus status;
    Request pending = Request::none;
    bool watched = false;
    std::optional<EngineClient> client;

    juce::ChangeBroadcaster broadcaster;
    juce::ChangeBroadcaster jobBroadcaster;
    JobTracker tracker;
    // The synchronous routes run here; `alive` tells their answers whether the core still exists.
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    juce::ThreadPool requests{juce::ThreadPoolOptions{}.withThreadName("Sideman requests").withNumberOfThreads(1)};
};
} // namespace sideman
