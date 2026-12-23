#pragma once

#include "common/Result.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace httplib
{
class Server;
}

namespace sideman::engine
{
class CacheStore;
class ModelManager;
class Scheduler;
struct SystemServices;

// The engine's HTTP/1.1 API on 127.0.0.1 (plan §8.6). Every request must carry "Authorization: Bearer <token>";
// errors use {"error":{"code","message","details"}} with a matching status.
class HttpServer
{
public:
    struct Routes
    {
        std::function<std::string()> health; // body of GET /v1/health
        std::function<void()> shutdown;      // POST /v1/shutdown (after the response is sent)
        Scheduler* jobs = nullptr;           // the job routes (plan §8.6), when set
        SystemServices* system = nullptr;    // GET /v1/system and GET/PUT /v1/settings, when set
        ModelManager* models = nullptr;      // GET /v1/models, POST /v1/models/download and /delete (need jobs)
        std::function<void()> unloadModels;  // before a model set is deleted, when set
        const CacheStore* prompts = nullptr; // the prompt routes (plan §6.4; analyses from this cache), when set
    };

    // Long-polls hold a thread for up to 30 s, so the pool leaves room for several waiting plugin instances next to
    // the quick routes (ADR-039; plan §8.4 named 4).
    static constexpr std::size_t workerThreads = 16;
    static constexpr std::size_t maxRequestBytes = std::size_t{1024} * 1024;

    HttpServer(std::string sessionToken, Routes routes);
    ~HttpServer();

    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;
    HttpServer(HttpServer&&) = delete;
    HttpServer& operator=(HttpServer&&) = delete;

    // Binds 127.0.0.1 on an ephemeral port and returns it; connections queue until serve() runs.
    Result<int> bind();

    // Serves requests on the calling thread until stop() is called.
    Result<void> serve();

    // Stops serve(); safe to call from any thread, also from a request handler.
    void stop();

    // Time of the last authenticated request (idle shutdown, plan §8.3).
    [[nodiscard]] std::chrono::steady_clock::time_point lastActivity() const noexcept;

private:
    void markActivity() noexcept;

    std::string token;
    Routes handlers;
    std::unique_ptr<httplib::Server> server;
    std::atomic<std::int64_t> lastActivityTicks;
};

// {"error":{"code":…,"message":…,"details":{…}}}, the details as string members.
std::string errorBody(std::string_view code, std::string_view message,
                      const std::vector<std::pair<std::string, std::string>>& details = {});
} // namespace sideman::engine
