#include "common/EngineClient.h"

#include "common/Json.h"

#include <httplib.h>

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace sideman
{
namespace
{
constexpr const char* loopbackHost = "127.0.0.1";
constexpr time_t connectTimeoutSeconds = 2;
constexpr time_t readTimeoutSeconds = 10;
constexpr int longestWaitMs = 20'000;

httplib::Client makeClient(int port, const std::string& token)
{
    httplib::Client client(loopbackHost, port);
    client.set_connection_timeout(connectTimeoutSeconds);
    client.set_read_timeout(readTimeoutSeconds);
    client.set_write_timeout(readTimeoutSeconds);
    client.set_bearer_token_auth(token);
#if defined(SO_NOSIGPIPE)
    // A request on a connection the engine has just closed must not raise SIGPIPE, which would end the host (macOS;
    // on Linux every send carries MSG_NOSIGNAL, cmake/Dependencies.cmake).
    client.set_socket_options([](socket_t sock) { httplib::set_socket_opt(sock, SOL_SOCKET, SO_NOSIGPIPE, 1); });
#endif
    return client;
}

// 200 for answers, 202 for routes that start a job (POST /v1/models/download).
bool succeeded(int status)
{
    constexpr int firstSuccess = 200;
    constexpr int firstRedirect = 300;
    return status >= firstSuccess && status < firstRedirect;
}

Error invalidResponse(const std::string& what)
{
    return makeError("invalid_response", "Unexpected engine response: " + what);
}

// Maps a failed or non-2xx exchange to an Error, using the engine's error body ({"error":{"code","message"}}) when
// it has one.
Error errorFrom(const httplib::Result& result)
{
    if (!result)
        return makeError("engine_unreachable", "Cannot reach the engine: " + httplib::to_string(result.error()));
    if (result->status == 401)
        return makeError("unauthorized", "The engine rejected the session token");

    auto parsed = json::Document::parse(result->body);
    if (parsed.ok())
    {
        const auto error = parsed.value().root()["error"];
        const auto code = error["code"].asString();
        const auto message = error["message"].asString();
        if (code.has_value() && !code->empty())
            return makeError(*code, message.value_or(""));
    }
    return makeError("http_" + std::to_string(result->status),
                     "Engine returned HTTP " + std::to_string(result->status));
}
} // namespace

EngineClient::EngineClient(int port, std::string sessionToken)
    : enginePort(port)
    , token(std::move(sessionToken))
{
}

Result<EngineHealth> EngineClient::health() const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Get("/v1/health");
    if (!result || result->status != 200)
        return errorFrom(result);
    return healthFromJson(result->body);
}

Result<void> EngineClient::shutdown() const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Post("/v1/shutdown", "{}", "application/json");
    if (!result || result->status != 200)
        return errorFrom(result);
    return {};
}

Result<std::string> EngineClient::submitJob(std::string_view type, std::string_view paramsJson) const
{
    const auto params = json::Document::parse(paramsJson);
    if (!params.ok())
        return makeError("invalid_request", "The job's params are not valid JSON.");
    const json::Writer writer;
    writer.root().set("type", type).set("params", params.value().root());
    auto client = makeClient(enginePort, token);
    const auto result = client.Post("/v1/jobs", writer.toString(), "application/json");
    if (!result || result->status != 202)
        return errorFrom(result);
    const auto body = json::Document::parse(result->body);
    if (!body.ok())
        return invalidResponse("job_id");
    auto id = body.value().root()["job_id"].asString();
    if (!id.has_value() || id->empty())
        return invalidResponse("job_id");
    return std::move(*id);
}

Result<JobStatus> EngineClient::jobStatus(std::string_view jobId, int waitMs, std::optional<std::int64_t> since) const
{
    const int wait = std::clamp(waitMs, 0, longestWaitMs);
    std::string path = "/v1/jobs/" + std::string(jobId);
    if (wait > 0)
    {
        path += "?wait_ms=" + std::to_string(wait);
        if (since)
            path += "&since=" + std::to_string(*since);
    }
    auto client = makeClient(enginePort, token);
    // The long-poll holds the response up to `wait`; the read timeout leaves room for it.
    client.set_read_timeout(readTimeoutSeconds + (wait / 1000) + 1);
    const auto result = client.Get(path);
    if (!result || result->status != 200)
        return errorFrom(result);
    return jobStatusFromJson(result->body);
}

Result<void> EngineClient::cancelJob(std::string_view jobId) const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Delete("/v1/jobs/" + std::string(jobId));
    if (!result || result->status / 100 != 2)
        return errorFrom(result);
    return {};
}

Result<void> EngineClient::pauseJob(std::string_view jobId) const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Post("/v1/jobs/" + std::string(jobId) + "/pause", "{}", "application/json");
    if (!result || result->status / 100 != 2)
        return errorFrom(result);
    return {};
}

Result<void> EngineClient::resumeJob(std::string_view jobId) const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Post("/v1/jobs/" + std::string(jobId) + "/resume", "{}", "application/json");
    if (!result || result->status / 100 != 2)
        return errorFrom(result);
    return {};
}

Result<std::string> EngineClient::get(const std::string& path) const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Get(path);
    if (!result || !succeeded(result->status))
        return errorFrom(result);
    return result->body;
}

Result<std::string> EngineClient::post(const std::string& path, const std::string& body) const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Post(path, body, "application/json");
    if (!result || !succeeded(result->status))
        return errorFrom(result);
    return result->body;
}

Result<std::string> EngineClient::put(const std::string& path, const std::string& body) const
{
    auto client = makeClient(enginePort, token);
    const auto result = client.Put(path, body, "application/json");
    if (!result || !succeeded(result->status))
        return errorFrom(result);
    return result->body;
}

Result<JobStatus> jobStatusFromJson(std::string_view text)
{
    auto parsed = json::Document::parse(text);
    if (!parsed.ok())
        return invalidResponse(parsed.error().message);
    const auto root = parsed.value().root();
    static constexpr std::array<std::pair<std::string_view, JobStatus::State>, 6> states{
        {{"queued", JobStatus::State::queued},
         {"running", JobStatus::State::running},
         {"paused", JobStatus::State::paused},
         {"succeeded", JobStatus::State::succeeded},
         {"failed", JobStatus::State::failed},
         {"cancelled", JobStatus::State::cancelled}}};
    const auto stateName = root["state"].asString().value_or("");
    std::optional<JobStatus::State> state;
    for (const auto& [name, value] : states)
    {
        if (name == stateName)
            state = value;
    }
    const auto jobId = root["job_id"].asString();
    const auto version = root["version"].asInt64();
    if (!jobId.has_value() || jobId->empty())
        return invalidResponse("job_id");
    if (!state.has_value())
        return invalidResponse("state");
    if (!version.has_value())
        return invalidResponse("version");
    JobStatus status{.jobId = *jobId,
                     .type = root["type"].asString().value_or(""),
                     .state = state.value_or(JobStatus::State::queued),
                     .version = *version,
                     .phase = root["progress"]["phase"].asString(),
                     .step = root["progress"]["step"].asInt64().value_or(0),
                     .total = root["progress"]["total"].asInt64().value_or(0),
                     .etaSeconds = root["eta_s"].asNumber(),
                     .partialResult = std::nullopt,
                     .result = std::nullopt,
                     .error = std::nullopt};
    if (root["partial_result"].isObject())
        status.partialResult = root["partial_result"].toJson();
    if (root["result"].isObject())
        status.result = root["result"].toJson();
    if (const auto error = root["error"]; error.isObject())
        status.error =
            makeError(error["code"].asString().value_or("engine_error"), error["message"].asString().value_or(""));
    return status;
}

Result<EngineHealth> healthFromJson(std::string_view text)
{
    auto parsed = json::Document::parse(text);
    if (!parsed.ok())
        return invalidResponse(parsed.error().message);
    const auto root = parsed.value().root();

    EngineHealth health;
    const auto version = root["version"].asString();
    const auto protocol = root["protocol"].asInt64();
    const auto pid = root["pid"].asInt64();
    const auto uptime = root["uptime_s"].asNumber();
    const auto backends = root["backends"];
    const auto activeDevice = root["active_device"];

    if (!version.has_value())
        return invalidResponse("version");
    if (!protocol.has_value() || *protocol < 1 || *protocol > std::numeric_limits<int>::max())
        return invalidResponse("protocol");
    if (!pid.has_value() || *pid <= 0)
        return invalidResponse("pid");
    if (!uptime.has_value() || *uptime < 0.0)
        return invalidResponse("uptime_s");
    if (!backends.isArray())
        return invalidResponse("backends");
    if (!activeDevice.isNull() && !activeDevice.asString().has_value())
        return invalidResponse("active_device");

    for (std::size_t index = 0; index < backends.size(); ++index)
    {
        auto name = backends.at(index).asString();
        if (!name.has_value())
            return invalidResponse("backends");
        health.backends.push_back(std::move(*name));
    }

    health.version = *version;
    health.protocol = static_cast<int>(*protocol);
    health.pid = *pid;
    health.uptimeSeconds = *uptime;
    health.activeDevice = activeDevice.asString();
    return health;
}
} // namespace sideman
