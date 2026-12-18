#include "common/EngineClient.h"

#include "common/Json.h"

#include <httplib.h>

#include <limits>
#include <utility>

namespace sideman
{
namespace
{
constexpr const char* loopbackHost = "127.0.0.1";
constexpr time_t connectTimeoutSeconds = 2;
constexpr time_t readTimeoutSeconds = 10;

httplib::Client makeClient(int port, const std::string& token)
{
    httplib::Client client(loopbackHost, port);
    client.set_connection_timeout(connectTimeoutSeconds);
    client.set_read_timeout(readTimeoutSeconds);
    client.set_write_timeout(readTimeoutSeconds);
    client.set_bearer_token_auth(token);
    return client;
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
