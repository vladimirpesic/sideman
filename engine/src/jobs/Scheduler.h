#pragma once

#include "common/Json.h"
#include "common/Result.h"
#include "http/JsonSchema.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace sideman::engine
{
// The worker a job type runs on (plan §8.4, ADR-039): one job at a time per worker, in submission order.
enum class Worker
{
    heavy,    // generation
    light,    // analysis, polish, post-processing, tempo fit, transcription
    download, // model downloads, which take minutes and must not hold up the light worker
};

enum class JobState
{
    queued,
    running,
    paused,
    succeeded,
    failed,
    cancelled,
};

std::string_view toString(JobState state) noexcept;
bool isTerminal(JobState state) noexcept;

// What a running job's handler uses to report progress and to notice cancel and pause requests.
class JobContext
{
public:
    virtual ~JobContext() = default;
    JobContext() = default;
    JobContext(const JobContext&) = delete;
    JobContext& operator=(const JobContext&) = delete;
    JobContext(JobContext&&) = delete;
    JobContext& operator=(JobContext&&) = delete;

    // True once the job was cancelled; long loops poll it and return an error with code "cancelled".
    [[nodiscard]] virtual bool cancelled() const noexcept = 0;
    // True once a pause was requested (pausable types only): the handler stops what it holds open (a download's
    // connection), then calls waitWhilePaused().
    [[nodiscard]] virtual bool pauseRequested() const = 0;
    // Blocks while the job is paused (pausable types only); returns false when the job was cancelled meanwhile.
    virtual bool waitWhilePaused() = 0;
    // The job's id, as the API reports it.
    [[nodiscard]] virtual const std::string& jobId() const noexcept = 0;
    // The current phase and its position ("download", 3, 11).
    virtual void setProgress(std::string_view phase, std::int64_t step, std::int64_t total) = 0;
    // Estimated seconds left, or nothing when unknown.
    virtual void setEta(std::optional<double> seconds) = 0;
    // A result available before the job ends (a JSON object), e.g. the key phase of audio.analyze (plan §6.4).
    virtual void publishPartial(std::string_view jsonObject) = 0;
};

// A job type: its name ("audio.analyze"), worker, whether it can be paused, the schema of its params (from
// engine/src/http/schemas/, see embeddedSchema()), and its handler, which returns the result as a JSON object or an
// error.
struct JobType
{
    std::string name;
    Worker worker = Worker::light;
    bool pausable = false;
    JsonSchema params;
    std::function<Result<std::string>(json::Value params, JobContext& context)> run;
    // Checks beyond the schema made before the job is queued (paths in the allowed roots, plan §8.6), when set; its
    // error is returned by submit() as it is.
    std::function<Result<void>(const json::Value& params)> check;
};

// A consistent copy of a job's visible state (the body of GET /v1/jobs/{id}).
struct JobSnapshot
{
    std::string id;
    std::string type;
    JobState state = JobState::queued;
    std::uint64_t version = 0;
    std::optional<std::string> phase;
    std::int64_t step = 0;
    std::int64_t total = 0;
    std::optional<double> etaSeconds;
    std::optional<std::string> partialResult; // JSON object
    std::optional<std::string> result;        // JSON object
    std::optional<Error> error;

    [[nodiscard]] std::string toJson() const;
};

// Runs jobs on the heavy, light and download workers (plan §8.4): state machine, progress, cooperative cancel,
// pause and resume of pausable types, partial results, and waiting for changes (long-polling, plan §8.6). Finished
// jobs stay visible for `retention` and at most `maxFinishedJobs` of them are kept.
class Scheduler
{
public:
    struct Options
    {
        std::chrono::seconds retention{std::chrono::minutes(30)};
        std::size_t maxFinishedJobs = 500;
    };

    Scheduler();
    explicit Scheduler(Options options);
    ~Scheduler();

    Scheduler(const Scheduler&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;
    Scheduler(Scheduler&&) = delete;
    Scheduler& operator=(Scheduler&&) = delete;

    // Adds a job type; error "duplicate_job_type".
    Result<void> registerType(JobType type);

    // Queues a job; errors "unknown_job_type", "invalid_params" (message names the place and the problem), those of
    // the type's check, and "stopping".
    Result<std::string> submit(std::string_view type, json::Value params);

    // The job's state; error "job_not_found".
    [[nodiscard]] Result<JobSnapshot> get(std::string_view id) const;

    // Waits until the job's version exceeds `since` (default: its version now) or the job has ended, at most
    // `timeout`, then returns its state; error "job_not_found".
    Result<JobSnapshot> wait(std::string_view id, std::optional<std::uint64_t> since,
                             std::chrono::milliseconds timeout);

    // Cooperative cancel: a queued or paused job ends at once, a running one when its handler notices. Cancelling a
    // finished job changes nothing. Error "job_not_found".
    Result<JobSnapshot> cancel(std::string_view id);

    // Pausable types only; errors "job_not_found", "job_not_pausable", "job_state_conflict".
    Result<JobSnapshot> pause(std::string_view id);
    Result<JobSnapshot> resume(std::string_view id);

    // True while any job is queued, running or paused (the engine does not shut down when idle then, plan §8.3).
    [[nodiscard]] bool hasActiveJobs() const;

    // Cancels every job, waits for the running handlers to return and stops the workers.
    void stop();

private:
    struct Job;
    class Context;

    void workerLoop(Worker worker);
    void runJob(const std::shared_ptr<Job>& job);
    void touch(Job& job); // the caller holds `mutex`
    void finish(Job& job, JobState state, std::optional<std::string> result, std::optional<Error> error);
    void prune();                                                       // the caller holds `mutex`
    [[nodiscard]] std::shared_ptr<Job> find(std::string_view id) const; // the caller holds `mutex`
    [[nodiscard]] static JobSnapshot snapshotOf(const Job& job);

    Options settings;
    mutable std::mutex mutex;
    std::condition_variable workAvailable;
    std::condition_variable changed;
    std::map<std::string, JobType, std::less<>> types;
    std::map<std::string, std::shared_ptr<Job>, std::less<>> jobs;
    std::map<Worker, std::deque<std::shared_ptr<Job>>> queues;
    bool stopping = false;
    std::vector<std::thread> workers;
};
} // namespace sideman::engine
