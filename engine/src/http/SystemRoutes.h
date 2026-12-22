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

// What the system routes need from the engine.
struct SystemServices
{
    SettingsStore* settings = nullptr;
    // The computer as probed now, or nothing while the compute backends are still loading.
    std::function<std::optional<HardwareSnapshot>()> hardware;
};

// GET /v1/system and GET/PUT /v1/settings (plan §8.6); bodies follow system.json and settings.json.
void addSystemRoutes(httplib::Server& server, SystemServices& services);
} // namespace sideman::engine
