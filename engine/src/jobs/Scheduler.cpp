#include "jobs/Scheduler.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <exception>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr std::array allWorkers{Worker::heavy, Worker::light, Worker::download};

Error cancelledError()
{
    return makeError("cancelled", "The job was cancelled.");
}
} // namespace

std::string_view toString(JobState state) noexcept
{
    switch (state)
    {
    case JobState::queued:
        return "queued";
    case JobState::running:
        return "running";
    case JobState::paused:
        return "paused";
    case JobState::succeeded:
        return "succeeded";
    case JobState::failed:
        return "failed";
    case JobState::cancelled:
        return "cancelled";
    }
    return "failed";
}

bool isTerminal(JobState state) noexcept
{
    return state == JobState::succeeded || state == JobState::failed || state == JobState::cancelled;
}

std::string JobSnapshot::toJson() const
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("job_id", id)
        .set("type", type)
        .set("state", toString(state))
        .set("version", static_cast<std::int64_t>(version));
    auto progress = root.setObject("progress");
    if (phase)
        progress.set("phase", *phase);
    else
        progress.setNull("phase");
    progress.set("step", step).set("total", total);
    if (etaSeconds)
        root.set("eta_s", *etaSeconds);
    else
        root.setNull("eta_s");
    const auto setObject = [&root](std::string_view name, const std::optional<std::string>& text)
    {
        const auto parsed = text ? json::Document::parse(*text) : Result<json::Document>(makeError("absent", ""));
        if (parsed.ok())
            root.set(name, parsed.value().root());
        else
            root.setNull(name);
    };
    setObject("partial_result", partialResult);
    setObject("result", result);
    if (error)
        root.setObject("error").set("code", error->code).set("message", error->message);
    else
        root.setNull("error");
    return writer.toString();
}

struct Scheduler::Job
{
    std::string id;
    JobType type;
    std::string params; // JSON text
    JobState state = JobState::queued;
    bool started = false;
    bool pauseRequested = false;
    std::atomic<bool> cancelRequested{false};
    std::uint64_t version = 0;
    std::optional<std::string> phase;
    std::int64_t step = 0;
    std::int64_t total = 0;
    std::optional<double> etaSeconds;
    std::optional<std::string> partialResult;
    std::optional<std::string> result;
    std::optional<Error> error;
    std::chrono::steady_clock::time_point finishedAt;
};

// The JobContext a handler receives: every report goes through the scheduler's lock and wakes waiting clients.
class Scheduler::Context final : public JobContext
{
public:
    Context(Scheduler& owner, std::shared_ptr<Job> running)
        : scheduler(owner)
        , job(std::move(running))
    {
    }

    [[nodiscard]] bool cancelled() const noexcept override { return job->cancelRequested.load(); }

    [[nodiscard]] bool pauseRequested() const override
    {
        const std::scoped_lock lock(scheduler.mutex);
        return job->pauseRequested;
    }

    [[nodiscard]] const std::string& jobId() const noexcept override { return job->id; }

    bool waitWhilePaused() override
    {
        std::unique_lock lock(scheduler.mutex);
        scheduler.changed.wait(lock, [this]
                               { return !job->pauseRequested || job->cancelRequested.load() || scheduler.stopping; });
        if (job->state == JobState::paused && !job->cancelRequested.load())
        {
            job->state = JobState::running;
            scheduler.touch(*job);
        }
        return !job->cancelRequested.load();
    }

    void setProgress(std::string_view phase, std::int64_t step, std::int64_t total) override
    {
        const std::scoped_lock lock(scheduler.mutex);
        job->phase = std::string(phase);
        job->step = std::max<std::int64_t>(0, step);
        job->total = std::max<std::int64_t>(0, total);
        scheduler.touch(*job);
    }

    void setEta(std::optional<double> seconds) override
    {
        const std::scoped_lock lock(scheduler.mutex);
        job->etaSeconds = seconds ? std::optional<double>(std::max(0.0, *seconds)) : std::nullopt;
        scheduler.touch(*job);
    }

    void publishPartial(std::string_view jsonObject) override
    {
        const auto parsed = json::Document::parse(jsonObject);
        if (!parsed.ok() || !parsed.value().root().isObject())
            return; // a partial result is always a JSON object; anything else is a handler bug and is dropped
        const std::scoped_lock lock(scheduler.mutex);
        job->partialResult = std::string(jsonObject);
        scheduler.touch(*job);
    }

private:
    Scheduler& scheduler;
    std::shared_ptr<Job> job;
};

Scheduler::Scheduler()
    : Scheduler(Options{})
{
}

Scheduler::Scheduler(Options options)
    : settings(options)
{
    for (const auto worker : allWorkers)
    {
        queues[worker];
        workers.emplace_back([this, worker] { workerLoop(worker); });
    }
}

Scheduler::~Scheduler()
{
    stop();
}

Result<void> Scheduler::registerType(JobType type)
{
    const std::scoped_lock lock(mutex);
    if (types.contains(type.name))
        return makeError("duplicate_job_type", "The job type " + type.name + " is already registered");
    const std::string name = type.name;
    types.emplace(name, std::move(type));
    return {};
}

Result<std::string> Scheduler::submit(std::string_view typeName, json::Value params)
{
    JobType type;
    {
        const std::scoped_lock lock(mutex);
        if (stopping)
            return makeError("stopping", "The engine is shutting down.");
        const auto found = types.find(typeName);
        if (found == types.end())
            return makeError("unknown_job_type", "There is no job type " + std::string(typeName) + ".");
        type = found->second;
    }
    if (const auto problem = type.params.validate(params))
        return makeError("invalid_params", "params" + problem->path + " " + problem->problem);
    if (type.check)
    {
        if (const auto checked = type.check(params); !checked.ok())
            return checked.error();
    }

    auto job = std::make_shared<Job>();
    job->id = juce::Uuid().toDashedString().toLowerCase().toStdString();
    job->type = std::move(type);
    job->params = params.toJson();
    const std::scoped_lock lock(mutex);
    if (stopping)
        return makeError("stopping", "The engine is shutting down.");
    jobs.emplace(job->id, job);
    queues[job->type.worker].push_back(job);
    touch(*job);
    prune();
    workAvailable.notify_all();
    return job->id;
}

Result<JobSnapshot> Scheduler::get(std::string_view id) const
{
    const std::scoped_lock lock(mutex);
    const auto job = find(id);
    if (!job)
        return makeError("job_not_found", "There is no job " + std::string(id) + ".");
    return snapshotOf(*job);
}

Result<JobSnapshot> Scheduler::wait(std::string_view id, std::optional<std::uint64_t> since,
                                    std::chrono::milliseconds timeout)
{
    std::unique_lock lock(mutex);
    const auto job = find(id);
    if (!job)
        return makeError("job_not_found", "There is no job " + std::string(id) + ".");
    const std::uint64_t seen = since.value_or(job->version);
    changed.wait_for(lock, timeout, [&] { return job->version > seen || isTerminal(job->state) || stopping; });
    return snapshotOf(*job);
}

Result<JobSnapshot> Scheduler::cancel(std::string_view id)
{
    const std::scoped_lock lock(mutex);
    const auto job = find(id);
    if (!job)
        return makeError("job_not_found", "There is no job " + std::string(id) + ".");
    if (isTerminal(job->state))
        return snapshotOf(*job);
    job->cancelRequested = true;
    if (!job->started)
    {
        auto& queue = queues[job->type.worker];
        std::erase(queue, job);
        finish(*job, JobState::cancelled, std::nullopt, cancelledError());
    }
    else
    {
        touch(*job); // wakes a handler that waits while paused
    }
    return snapshotOf(*job);
}

Result<JobSnapshot> Scheduler::pause(std::string_view id)
{
    const std::scoped_lock lock(mutex);
    const auto job = find(id);
    if (!job)
        return makeError("job_not_found", "There is no job " + std::string(id) + ".");
    if (!job->type.pausable)
        return makeError("job_not_pausable", "Jobs of type " + job->type.name + " cannot be paused.");
    if (isTerminal(job->state))
        return makeError("job_state_conflict", "The job has already ended.");
    if (job->state == JobState::paused)
        return snapshotOf(*job);
    if (!job->started)
    {
        auto& queue = queues[job->type.worker];
        std::erase(queue, job);
    }
    job->pauseRequested = true;
    job->state = JobState::paused;
    touch(*job);
    return snapshotOf(*job);
}

Result<JobSnapshot> Scheduler::resume(std::string_view id)
{
    const std::scoped_lock lock(mutex);
    const auto job = find(id);
    if (!job)
        return makeError("job_not_found", "There is no job " + std::string(id) + ".");
    if (!job->type.pausable)
        return makeError("job_not_pausable", "Jobs of type " + job->type.name + " cannot be paused.");
    if (isTerminal(job->state))
        return makeError("job_state_conflict", "The job has already ended.");
    if (job->state != JobState::paused)
        return snapshotOf(*job);
    job->pauseRequested = false;
    if (job->started)
    {
        job->state = JobState::running;
    }
    else
    {
        job->state = JobState::queued;
        queues[job->type.worker].push_back(job);
        workAvailable.notify_all();
    }
    touch(*job);
    return snapshotOf(*job);
}

bool Scheduler::hasActiveJobs() const
{
    const std::scoped_lock lock(mutex);
    return std::ranges::any_of(jobs, [](const auto& entry) { return !isTerminal(entry.second->state); });
}

void Scheduler::stop()
{
    {
        const std::scoped_lock lock(mutex);
        if (stopping && workers.empty())
            return;
        stopping = true;
        for (const auto& [id, job] : jobs)
        {
            if (isTerminal(job->state))
                continue;
            job->cancelRequested = true;
            if (!job->started)
                finish(*job, JobState::cancelled, std::nullopt, cancelledError());
        }
        for (auto& [worker, queue] : queues)
            queue.clear();
        workAvailable.notify_all();
        changed.notify_all();
    }
    for (auto& worker : workers)
    {
        if (worker.joinable())
            worker.join();
    }
    const std::scoped_lock lock(mutex);
    workers.clear();
}

void Scheduler::workerLoop(Worker worker)
{
    while (true)
    {
        std::shared_ptr<Job> job;
        {
            std::unique_lock lock(mutex);
            workAvailable.wait(lock, [&] { return stopping || !queues[worker].empty(); });
            if (stopping)
                return;
            job = queues[worker].front();
            queues[worker].pop_front();
            if (job->state != JobState::queued)
                continue;
            job->started = true;
            job->state = JobState::running;
            touch(*job);
        }
        runJob(job);
    }
}

void Scheduler::runJob(const std::shared_ptr<Job>& job)
{
    Context context(*this, job);
    std::optional<Result<std::string>> outcome;
    try
    {
        const auto params = json::Document::parse(job->params);
        if (!params.ok())
            outcome.emplace(params.error());
        else
            outcome.emplace(job->type.run(params.value().root(), context));
    }
    catch (const std::exception& error)
    {
        outcome.emplace(makeError("internal_error", std::string("The job stopped with an error: ") + error.what()));
    }
    catch (...)
    {
        outcome.emplace(makeError("internal_error", "The job stopped with an unknown error."));
    }

    // A result must be a JSON object (the result field of job-status.json).
    if (outcome->ok())
    {
        const auto parsed = json::Document::parse(outcome->value());
        if (!parsed.ok() || !parsed.value().root().isObject())
            outcome.emplace(makeError("internal_error", "The job returned a result that is not a JSON object."));
    }

    const std::scoped_lock lock(mutex);
    if (job->cancelRequested.load())
        finish(*job, JobState::cancelled, std::nullopt, cancelledError());
    else if (outcome->ok())
        finish(*job, JobState::succeeded, std::move(*outcome).value(), std::nullopt);
    else
        finish(*job, JobState::failed, std::nullopt, outcome->error());
}

void Scheduler::touch(Job& job)
{
    ++job.version;
    changed.notify_all();
}

void Scheduler::finish(Job& job, JobState state, std::optional<std::string> result, std::optional<Error> error)
{
    job.state = state;
    job.pauseRequested = false;
    job.result = std::move(result);
    job.error = std::move(error);
    job.finishedAt = std::chrono::steady_clock::now();
    touch(job);
    prune();
}

void Scheduler::prune()
{
    const auto now = std::chrono::steady_clock::now();
    std::vector<std::shared_ptr<Job>> finished;
    for (auto entry = jobs.begin(); entry != jobs.end();)
    {
        const auto& job = entry->second;
        if (isTerminal(job->state) && now - job->finishedAt >= settings.retention)
        {
            entry = jobs.erase(entry);
            continue;
        }
        if (isTerminal(job->state))
            finished.push_back(job);
        ++entry;
    }
    if (finished.size() <= settings.maxFinishedJobs)
        return;
    std::ranges::sort(finished, [](const auto& a, const auto& b) { return a->finishedAt < b->finishedAt; });
    for (std::size_t i = 0; i < finished.size() - settings.maxFinishedJobs; ++i)
        jobs.erase(finished[i]->id);
}

std::shared_ptr<Scheduler::Job> Scheduler::find(std::string_view id) const
{
    const auto found = jobs.find(id);
    return found == jobs.end() ? nullptr : found->second;
}

JobSnapshot Scheduler::snapshotOf(const Job& job)
{
    return JobSnapshot{.id = job.id,
                       .type = job.type.name,
                       .state = job.state,
                       .version = job.version,
                       .phase = job.phase,
                       .step = job.step,
                       .total = job.total,
                       .etaSeconds = job.etaSeconds,
                       .partialResult = job.partialResult,
                       .result = job.result,
                       .error = job.error};
}
} // namespace sideman::engine
