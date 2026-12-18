#pragma once

#include "common/Result.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace httplib
{
class Server;
}

namespace sideman::engine
{
// The engine's HTTP/1.1 API on 127.0.0.1 (plan §8.6). Every request must carry "Authorization: Bearer <token>";
// errors use {"error":{"code","message","details"}} with a matching status.
class HttpServer
{
public:
    struct Routes
    {
        std::function<std::string()> health; // body of GET /v1/health
        std::function<void()> shutdown;      // POST /v1/shutdown (after the response is sent)
    };

    static constexpr std::size_t workerThreads = 4; // plan §8.4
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

// {"error":{"code":…,"message":…,"details":{}}}
std::string errorBody(std::string_view code, std::string_view message);
} // namespace sideman::engine
