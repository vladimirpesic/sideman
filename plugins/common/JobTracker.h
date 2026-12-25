#pragma once

#include "common/EngineClient.h"
#include "common/Result.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace sideman
{
// A job one plugin instance started, as the instance follows it.
struct TrackedJob
{
    std::string id; // the instance's own id; it stays when the job is retried
    std::string type;
    std::string params;                     // the params object's JSON text
    std::optional<std::string> engineJobId; // nothing until submitted, and again after the engine stopped
    JobStatus status;                       // the last state seen (queued until the engine has it)
    int attempts = 0;                       // submissions so far
};

// The jobs of one plugin instance (plan §8.3 items 6–7, task P6.3). The instance's background worker calls poll(), so
// jobs are followed and their results kept while the editor is closed. When the engine stops during a job, the job
// fails with "engine_stopped" and the engine is started again once; retry() submits the job anew. Connecting backs off
// after failures (0.5 s, doubling up to 8 s). All functions may be called from any thread except the audio thread.
class JobTracker
{
public:
    // Finds the engine or starts it (EngineLauncher::connect).
    using Connect = std::function<Result<EngineClient>()>;

    explicit JobTracker(Connect connectToEngine);

    // Queues a job; the worker submits it. Returns the tracker's id for it.
    std::string submit(std::string type, std::string params);
    void cancel(const std::string& id);
    // Submits an ended job again (after "engine_stopped" or any failure), keeping its id.
    void retry(const std::string& id);
    // Drops an ended job.
    void forget(const std::string& id);
    // The instance goes away (plan P10.2): every job it has in the engine is cancelled at once, so the engine does not
    // go on working for nobody, and jobs not yet submitted end as cancelled.
    void cancelAll();

    [[nodiscard]] std::optional<TrackedJob> job(const std::string& id) const;
    [[nodiscard]] std::vector<TrackedJob> jobs() const;
    // Whether a job waits for submission or has not ended.
    [[nodiscard]] bool busy() const;

    // The worker: connects when needed (with back-off), submits waiting jobs, asks for news of running ones (waiting up
    // to `wait` for the first), and handles a stopped engine. Returns whether a job changed.
    bool poll(std::chrono::milliseconds wait);

    static std::chrono::milliseconds backOff(int failures) noexcept;

private:
    struct Entry
    {
        TrackedJob job;
        bool cancelRequested = false;
    };

    [[nodiscard]] std::optional<EngineClient> engine();
    void engineStopped();
    bool submitWaiting(const EngineClient& client);
    bool follow(const EngineClient& client, std::chrono::milliseconds wait);
    void sendCancels(const EngineClient& client);

    Connect connect;
    mutable std::mutex mutex;
    std::vector<Entry> entries;
    std::optional<EngineClient> client;
    int failures = 0;
    std::chrono::steady_clock::time_point nextAttempt;
    std::uint64_t counter = 0;
};
} // namespace sideman
