#include "common/JobTracker.h"

#include <algorithm>

namespace sideman
{
namespace
{
constexpr auto firstBackOff = std::chrono::milliseconds(500);
constexpr auto longestBackOff = std::chrono::milliseconds(8000);

Error engineStoppedError()
{
    return makeError("engine_stopped", "The sound engine stopped while working on this.");
}

bool lostEngine(const Error& error)
{
    return error.code == "engine_unreachable";
}
} // namespace

JobTracker::JobTracker(Connect connectToEngine)
    : connect(std::move(connectToEngine))
{
}

std::chrono::milliseconds JobTracker::backOff(int failures) noexcept
{
    if (failures <= 0)
        return std::chrono::milliseconds(0);
    auto delay = firstBackOff;
    for (int i = 1; i < failures && delay < longestBackOff; ++i)
        delay *= 2;
    return std::min(delay, longestBackOff);
}

std::string JobTracker::submit(std::string type, std::string params)
{
    const std::scoped_lock lock(mutex);
    const auto id = "job-" + std::to_string(++counter);
    Entry entry;
    entry.job.id = id;
    entry.job.type = std::move(type);
    entry.job.params = std::move(params);
    entry.job.status.type = entry.job.type;
    entries.push_back(std::move(entry));
    return id;
}

void JobTracker::cancel(const std::string& id)
{
    const std::scoped_lock lock(mutex);
    for (auto& entry : entries)
    {
        if (entry.job.id != id || entry.job.status.ended())
            continue;
        if (entry.job.engineJobId)
            entry.cancelRequested = true;
        else
            entry.job.status.state = JobStatus::State::cancelled; // never reached the engine
    }
}

void JobTracker::cancelAll()
{
    std::vector<std::string> ids;
    std::optional<EngineClient> current;
    {
        const std::scoped_lock lock(mutex);
        current = client;
        for (auto& entry : entries)
        {
            if (entry.job.status.ended())
                continue;
            if (entry.job.engineJobId)
                ids.push_back(*entry.job.engineJobId);
            else
                entry.job.status.state = JobStatus::State::cancelled; // never reached the engine
            entry.cancelRequested = false;
        }
    }
    if (!current)
        return;
    for (const auto& id : ids)
        static_cast<void>(current->cancelJob(id)); // the engine may already have finished it
}

void JobTracker::retry(const std::string& id)
{
    const std::scoped_lock lock(mutex);
    for (auto& entry : entries)
    {
        if (entry.job.id != id || !entry.job.status.ended())
            continue;
        entry.job.engineJobId.reset();
        entry.cancelRequested = false;
        entry.job.status = JobStatus{};
        entry.job.status.type = entry.job.type;
    }
}

void JobTracker::forget(const std::string& id)
{
    const std::scoped_lock lock(mutex);
    std::erase_if(entries, [&](const Entry& entry) { return entry.job.id == id && entry.job.status.ended(); });
}

std::optional<TrackedJob> JobTracker::job(const std::string& id) const
{
    const std::scoped_lock lock(mutex);
    const auto found = std::ranges::find_if(entries, [&](const Entry& entry) { return entry.job.id == id; });
    if (found == entries.end())
        return std::nullopt;
    return found->job;
}

std::vector<TrackedJob> JobTracker::jobs() const
{
    const std::scoped_lock lock(mutex);
    std::vector<TrackedJob> all;
    all.reserve(entries.size());
    for (const auto& entry : entries)
        all.push_back(entry.job);
    return all;
}

bool JobTracker::busy() const
{
    const std::scoped_lock lock(mutex);
    return std::ranges::any_of(entries, [](const Entry& entry) { return !entry.job.status.ended(); });
}

std::optional<EngineClient> JobTracker::engine()
{
    {
        const std::scoped_lock lock(mutex);
        if (client)
            return client;
        if (std::chrono::steady_clock::now() < nextAttempt)
            return std::nullopt;
    }
    auto connected = connect();
    const std::scoped_lock lock(mutex);
    if (!connected.ok())
    {
        ++failures;
        nextAttempt = std::chrono::steady_clock::now() + backOff(failures);
        return std::nullopt;
    }
    failures = 0;
    client = std::move(connected).value();
    return client;
}

// Every job the engine had fails with "engine_stopped"; the engine is started again once (plan §8.3 item 6).
void JobTracker::engineStopped()
{
    {
        const std::scoped_lock lock(mutex);
        for (auto& entry : entries)
        {
            if (!entry.job.engineJobId || entry.job.status.ended())
                continue;
            entry.job.status.state = JobStatus::State::failed;
            entry.job.status.error = engineStoppedError();
            entry.job.engineJobId.reset();
        }
        client.reset();
        nextAttempt = {};
    }
    static_cast<void>(engine());
}

void JobTracker::sendCancels(const EngineClient& engineClient)
{
    std::vector<std::string> ids;
    {
        const std::scoped_lock lock(mutex);
        for (auto& entry : entries)
        {
            if (entry.cancelRequested && entry.job.engineJobId)
            {
                ids.push_back(*entry.job.engineJobId);
                entry.cancelRequested = false;
            }
        }
    }
    for (const auto& id : ids)
        static_cast<void>(engineClient.cancelJob(id)); // the next status shows whether it took
}

bool JobTracker::submitWaiting(const EngineClient& engineClient)
{
    std::vector<std::pair<std::string, std::pair<std::string, std::string>>> waiting;
    {
        const std::scoped_lock lock(mutex);
        for (const auto& entry : entries)
        {
            if (!entry.job.engineJobId && !entry.job.status.ended())
                waiting.push_back({entry.job.id, {entry.job.type, entry.job.params}});
        }
    }
    bool changed = false;
    for (const auto& [id, request] : waiting)
    {
        const auto submitted = engineClient.submitJob(request.first, request.second);
        if (!submitted.ok() && lostEngine(submitted.error()))
        {
            engineStopped();
            return true;
        }
        const std::scoped_lock lock(mutex);
        for (auto& entry : entries)
        {
            if (entry.job.id != id)
                continue;
            ++entry.job.attempts;
            if (submitted.ok())
            {
                entry.job.engineJobId = submitted.value();
                entry.job.status.jobId = submitted.value();
            }
            else
            {
                entry.job.status.state =
                    JobStatus::State::failed; // refused: invalid params, a path outside the folders
                entry.job.status.error = submitted.error();
            }
            changed = true;
        }
    }
    return changed;
}

bool JobTracker::follow(const EngineClient& engineClient, std::chrono::milliseconds wait)
{
    std::vector<std::pair<std::string, std::pair<std::string, std::int64_t>>> running;
    {
        const std::scoped_lock lock(mutex);
        for (const auto& entry : entries)
        {
            if (entry.job.engineJobId && !entry.job.status.ended())
                running.push_back({entry.job.id, {*entry.job.engineJobId, entry.job.status.version}});
        }
    }
    bool changed = false;
    for (std::size_t i = 0; i < running.size(); ++i)
    {
        const auto& [id, engineJob] = running[i];
        // Only the first job is long-polled, so one poll() stays within `wait`.
        const int waitMs = i == 0 ? static_cast<int>(wait.count()) : 0;
        auto status = engineClient.jobStatus(engineJob.first, waitMs, engineJob.second);
        if (!status.ok() && lostEngine(status.error()))
        {
            engineStopped();
            return true;
        }
        const std::scoped_lock lock(mutex);
        const auto entry = std::ranges::find_if(entries, [&](const Entry& e)
                                                { return e.job.id == id && e.job.engineJobId == engineJob.first; });
        if (entry != entries.end())
        {
            if (status.ok())
            {
                changed = changed || status.value().version != entry->job.status.version;
                entry->job.status = std::move(status).value();
            }
            else if (status.error().code == "job_not_found")
            {
                // Another plugin restarted the engine: this engine never had the job.
                entry->job.status.state = JobStatus::State::failed;
                entry->job.status.error = engineStoppedError();
                entry->job.engineJobId.reset();
                changed = true;
            }
        }
    }
    return changed;
}

bool JobTracker::poll(std::chrono::milliseconds wait)
{
    if (!busy())
        return false;
    const auto engineClient = engine();
    if (!engineClient)
        return false;
    sendCancels(*engineClient);
    const bool submitted = submitWaiting(*engineClient);
    const bool followed = follow(*engineClient, wait);
    return submitted || followed;
}
} // namespace sideman
