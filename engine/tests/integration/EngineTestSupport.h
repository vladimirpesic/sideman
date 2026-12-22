#pragma once

// Helpers shared by the T2 engine integration tests (plan §10.2): they drive the real sideman-engine binary over real
// HTTP with real files and processes.

#include "common/DiscoveryFile.h"
#include "common/EngineLauncher.h"
#include "common/Json.h"
#include "http/Schemas.h"

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>
#include <sideman/Product.h>

#include <chrono>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace sideman::test
{
using namespace std::chrono_literals;

inline juce::File engineExecutable()
{
    return {SIDEMAN_TEST_ENGINE_PATH};
}

inline sideman::EngineLauncher makeLauncher(const sideman::StorageLocations& storage)
{
    return {engineExecutable(), storage, sideman::product::engineProtocol};
}

template <typename Predicate>
inline bool waitFor(Predicate condition, std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (condition())
            return true;
        std::this_thread::sleep_for(50ms);
    }
    return condition();
}

// Stops the engine named by the discovery file (if any) and waits until it has removed the file.
inline void stopEngine(const sideman::StorageLocations& storage)
{
    const auto file = storage.discoveryFile(sideman::product::engineProtocol);
    const auto discovery = sideman::readDiscoveryFile(file);
    if (!discovery.ok())
        return;
    const sideman::EngineClient client(discovery.value().port, discovery.value().token);
    if (client.shutdown().ok())
        waitFor([&] { return !file.existsAsFile(); }, 10s);
}

// Stops the test's engine at the end of the scope.
class EngineGuard
{
public:
    explicit EngineGuard(const sideman::StorageLocations& locations)
        : storage(locations)
    {
    }

    ~EngineGuard() { stopEngine(storage); }

    EngineGuard(const EngineGuard&) = delete;
    EngineGuard& operator=(const EngineGuard&) = delete;
    EngineGuard(EngineGuard&&) = delete;
    EngineGuard& operator=(EngineGuard&&) = delete;

private:
    const sideman::StorageLocations& storage;
};

inline httplib::Result rawRequest(int port, const std::string& method, const std::string& path,
                                  const std::string& authorization)
{
    httplib::Client client("127.0.0.1", port);
    httplib::Headers headers;
    if (!authorization.empty())
        headers.emplace("Authorization", authorization);
    if (method == "POST")
        return client.Post(path, headers, "{}", "application/json");
    return client.Get(path, headers);
}

inline std::string errorCode(const httplib::Result& result)
{
    const auto parsed = sideman::json::Document::parse(result->body);
    REQUIRE(parsed.ok());
    return parsed.value().root()["error"]["code"].asString().value_or("");
}

// A request with the session token and an optional JSON body; the response must be JSON valid against `schema`.
inline httplib::Result jobRequest(int port, const std::string& token, const std::string& method,
                                  const std::string& path, const std::string& body = {})
{
    httplib::Client client("127.0.0.1", port);
    client.set_read_timeout(40s);
    const httplib::Headers headers{{"Authorization", "Bearer " + token}};
    if (method == "POST")
        return client.Post(path, headers, body, "application/json");
    if (method == "PUT")
        return client.Put(path, headers, body, "application/json");
    if (method == "DELETE")
        return client.Delete(path, headers);
    return client.Get(path, headers);
}

inline void expectSchemaValid(const httplib::Result& result, std::string_view schemaName)
{
    REQUIRE(result);
    const auto document = sideman::json::Document::parse(result->body);
    REQUIRE(document.ok());
    const auto schema = sideman::engine::embeddedSchema(schemaName);
    REQUIRE(schema.ok());
    const auto problem = schema.value()->validate(document.value().root());
    INFO(result->body);
    CHECK_FALSE(problem.has_value());
}

inline void expectJobError(const httplib::Result& result, int status, const std::string& code)
{
    REQUIRE(result);
    CHECK(result->status == status);
    CHECK(errorCode(result) == code);
    expectSchemaValid(result, "error.json");
}

inline sideman::json::Document parseBody(const httplib::Result& result)
{
    REQUIRE(result);
    auto document = sideman::json::Document::parse(result->body);
    REQUIRE(document.ok());
    return std::move(document).value();
}

inline bool neverStop()
{
    return false;
}
} // namespace sideman::test
