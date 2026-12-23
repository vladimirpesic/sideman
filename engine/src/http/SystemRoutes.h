#pragma once

#include "system/Hardware.h"

#include <functional>
#include <optional>

namespace httplib
{
class Server;
}

namespace sideman::engine
{
class SettingsStore;
class TimingsStore;

// What the system routes need from the engine.
struct SystemServices
{
    SettingsStore* settings = nullptr;
    TimingsStore* timings = nullptr; // measured timings, for GET /v1/estimate
    // The computer as probed now, or nothing while the compute backends are still loading.
    std::function<std::optional<HardwareSnapshot>()> hardware;
};

// GET /v1/system, GET/PUT /v1/settings and GET /v1/estimate (plan §8.6, §8.7); bodies follow system.json,
// settings.json and estimate.json.
void addSystemRoutes(httplib::Server& server, SystemServices& services);
} // namespace sideman::engine
