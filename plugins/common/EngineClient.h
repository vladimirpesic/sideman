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

private:
    int enginePort;
    std::string token;
};

// Parses a health response body; error code "invalid_response" when a field is missing or has the wrong type.
Result<EngineHealth> healthFromJson(std::string_view text);
} // namespace sideman
