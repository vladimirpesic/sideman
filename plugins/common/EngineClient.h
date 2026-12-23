#pragma once

#include "common/Result.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sideman
{
// GET /v1/health (plan §8.6).
struct EngineHealth
{
    std::string version;
    int protocol = 0;
    std::int64_t pid = 0;
    double uptimeSeconds = 0.0;
    std::vector<std::string> backends;       // compute backends the engine loaded, e.g. "CPU", "Vulkan"
    std::optional<std::string> activeDevice; // device the loaded models run on; empty while no models are loaded
};

// A job's state as GET /v1/jobs/{id} reports it (plan §8.6, job-status.json).
struct JobStatus
{
    enum class State
    {
        queued,
        running,
        paused,
        succeeded,
        failed,
        cancelled,
    };

    std::string jobId;
    std::string type;
    State state = State::queued;
    std::int64_t version = 0;
    std::optional<std::string> phase;
    std::int64_t step = 0;
    std::int64_t total = 0;
    std::optional<double> etaSeconds;
    std::optional<std::string> partialResult; // JSON object text
    std::optional<std::string> result;        // JSON object text
    std::optional<Error> error;

    [[nodiscard]] bool ended() const noexcept
    {
        return state == State::succeeded || state == State::failed || state == State::cancelled;
    }
};

// Typed HTTP client for the engine on 127.0.0.1, authenticated with the session token. Each call opens its own
// connection, so one client may be used from several threads.
class EngineClient
{
public:
    EngineClient(int port, std::string token);

    [[nodiscard]] int port() const noexcept { return enginePort; }

    // Error codes: "engine_unreachable", "unauthorized", "invalid_response", or the engine's own error code.
    [[nodiscard]] Result<EngineHealth> health() const;

    // POST /v1/shutdown: asks the engine to stop gracefully.
    [[nodiscard]] Result<void> shutdown() const;

    // POST /v1/jobs: the new job's id. `paramsJson` is the params object's text.
    [[nodiscard]] Result<std::string> submitJob(std::string_view type, std::string_view paramsJson) const;
    // GET /v1/jobs/{id}, waiting up to `waitMs` (at most 20 000) for a version after `since`.
    [[nodiscard]] Result<JobStatus> jobStatus(std::string_view jobId, int waitMs = 0,
                                              std::optional<std::int64_t> since = std::nullopt) const;
    [[nodiscard]] Result<void> cancelJob(std::string_view jobId) const;
    [[nodiscard]] Result<void> pauseJob(std::string_view jobId) const;
    [[nodiscard]] Result<void> resumeJob(std::string_view jobId) const;

    // A synchronous route's response body (the prompt routes, GET /v1/models, …), for callers that parse it; any 2xx
    // status succeeds.
    [[nodiscard]] Result<std::string> get(const std::string& path) const;
    [[nodiscard]] Result<std::string> post(const std::string& path, const std::string& body) const;
    [[nodiscard]] Result<std::string> put(const std::string& path, const std::string& body) const;

private:
    int enginePort;
    std::string token;
};

// Parses a health response body; error code "invalid_response" when a field is missing or has the wrong type.
Result<EngineHealth> healthFromJson(std::string_view text);
// Parses a job status body (job-status.json); error code "invalid_response" likewise.
Result<JobStatus> jobStatusFromJson(std::string_view text);
} // namespace sideman
