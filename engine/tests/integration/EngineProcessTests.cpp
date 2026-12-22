// T2 engine integration tests (plan §10.2): the real sideman-engine binary, real HTTP, real files, real processes.
// Every test points the per-user storage folders at its own temporary folder (ScopedTestStorage), which the engine
// inherits, and stops the engines it starts.

#include "common/DiscoveryFile.h"
#include "common/EngineLauncher.h"
#include "common/Json.h"
#include "http/Schemas.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>
#include <sideman/Product.h>

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace
{
using namespace std::chrono_literals;

juce::File engineExecutable()
{
    return {SIDEMAN_TEST_ENGINE_PATH};
}

sideman::EngineLauncher makeLauncher(const sideman::StorageLocations& storage)
{
    return {engineExecutable(), storage, sideman::product::engineProtocol};
}

template <typename Predicate>
bool waitFor(Predicate condition, std::chrono::milliseconds timeout)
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
void stopEngine(const sideman::StorageLocations& storage)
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

httplib::Result rawRequest(int port, const std::string& method, const std::string& path,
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

std::string errorCode(const httplib::Result& result)
{
    const auto parsed = sideman::json::Document::parse(result->body);
    REQUIRE(parsed.ok());
    return parsed.value().root()["error"]["code"].asString().value_or("");
}

// Sends a request with `authorization` and checks that it is answered with `status` and the JSON error `code`.
void expectError(int port, const std::string& path, const std::string& authorization, int status,
                 const std::string& code)
{
    const auto result = rawRequest(port, "GET", path, authorization);
    REQUIRE(result);
    CHECK(result->status == status);
    CHECK(errorCode(result) == code);
}

const auto neverStop = []
{
    return false;
};

// The engine reports ready before its compute backends have loaded: they load in the background, and health lists
// none until then.
sideman::EngineHealth healthOnceBackendsLoaded(const sideman::EngineClient& client, sideman::EngineHealth health)
{
    const auto deadline = std::chrono::steady_clock::now() + 2min;
    while (health.backends.empty() && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(20ms);
        auto next = client.health();
        REQUIRE(next.ok());
        health = std::move(next).value();
    }
    return health;
}
} // namespace

TEST_CASE("The launcher starts an engine on demand and the engine reports its health", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto launcher = makeLauncher(storage.locations());

    REQUIRE_FALSE(launcher.discover().ok());
    const auto connection = launcher.connect(neverStop);
    REQUIRE(connection.ok());

    const auto& health = connection.value().health;
    CHECK(health.version == sideman::product::version);
    CHECK(health.protocol == sideman::product::engineProtocol);
    CHECK(health.pid == connection.value().discovery.pid);
    CHECK(health.uptimeSeconds >= 0.0);
    CHECK_FALSE(health.activeDevice.has_value());
    const auto loaded = healthOnceBackendsLoaded(connection.value().client, health);
    CHECK(std::ranges::find(loaded.backends, "CPU") != loaded.backends.end());

#if !defined(_WIN32)
    struct stat status{};
    const auto discoveryPath = storage.locations().discoveryFile(sideman::product::engineProtocol).getFullPathName();
    REQUIRE(::stat(discoveryPath.toRawUTF8(), &status) == 0);
    CHECK((status.st_mode & 0777U) == 0600U);
#endif

    // A second connect finds the same engine instead of starting another one.
    const auto again = launcher.connect(neverStop);
    REQUIRE(again.ok());
    CHECK(again.value().discovery.pid == connection.value().discovery.pid);
}

TEST_CASE("Requests without the session token are rejected", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const int port = connection.value().discovery.port;
    const auto& token = connection.value().discovery.token;

    for (const auto& authorization :
         {std::string(), "Bearer " + std::string(64, '0'), "Basic " + token, "Bearer " + token.substr(1)})
        expectError(port, "/v1/health", authorization, 401, "unauthorized");

    const auto wrongClient = sideman::EngineClient(port, std::string(64, 'f')).health();
    REQUIRE_FALSE(wrongClient.ok());
    CHECK(wrongClient.error().code == "unauthorized");

    expectError(port, "/v1/unknown", "Bearer " + token, 404, "not_found");
}

TEST_CASE("A second engine of the same protocol exits with code 3", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    REQUIRE(makeLauncher(storage.locations()).connect(neverStop).ok());

    juce::ChildProcess second;
    REQUIRE(second.start(engineExecutable().getFullPathName(), 0));
    REQUIRE(second.waitForProcessToFinish(10000));
    CHECK(second.getExitCode() == 3);
}

TEST_CASE("An idle engine shuts down and removes its discovery file", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const auto discoveryFile = storage.locations().discoveryFile(sideman::product::engineProtocol);

    juce::ChildProcess engine;
    REQUIRE(engine.start(juce::StringArray{engineExecutable().getFullPathName(), "--idle-timeout", "1"}, 0));
    REQUIRE(waitFor([&] { return discoveryFile.existsAsFile(); }, 10s));
    REQUIRE(engine.waitForProcessToFinish(10000));
    CHECK(engine.getExitCode() == 0);
    CHECK_FALSE(discoveryFile.existsAsFile());
    CHECK(storage.locations()
              .logsDirectory()
              .getChildFile("engine.log")
              .loadFileAsString()
              .contains("Engine stopped: idle"));
}

TEST_CASE("POST /v1/shutdown stops the engine gracefully", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    REQUIRE(connection.value().client.shutdown().ok());

    const auto discoveryFile = storage.locations().discoveryFile(sideman::product::engineProtocol);
    CHECK(waitFor([&] { return !discoveryFile.existsAsFile(); }, 10s));
    const auto afterwards = connection.value().client.health();
    REQUIRE_FALSE(afterwards.ok());
    CHECK(afterwards.error().code == "engine_unreachable");
}

TEST_CASE("After an engine crash the next engine logs a crash marker and takes over", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto discoveryFile = storage.locations().discoveryFile(sideman::product::engineProtocol);

    juce::ChildProcess crashing;
    REQUIRE(crashing.start(engineExecutable().getFullPathName(), 0));
    REQUIRE(waitFor([&] { return discoveryFile.existsAsFile(); }, 10s));
    const auto crashed = sideman::readDiscoveryFile(discoveryFile);
    REQUIRE(crashed.ok());
    REQUIRE(crashing.kill());
    REQUIRE(crashing.waitForProcessToFinish(10000));

    // The stale discovery file names a dead engine, so the launcher starts a new one.
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    CHECK(connection.value().discovery.pid != crashed.value().pid);
    CHECK(storage.locations()
              .logsDirectory()
              .getChildFile("engine.log")
              .loadFileAsString()
              .contains("Crash marker: the previous engine (pid " + juce::String(crashed.value().pid)));
}

TEST_CASE("connect() reports a missing engine executable", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::EngineLauncher launcher(storage.locations().appData.getChildFile("no-such-engine"),
                                           storage.locations(), sideman::product::engineProtocol);
    const auto connection = launcher.connect(neverStop);
    REQUIRE_FALSE(connection.ok());
    CHECK(connection.error().code == "engine_missing");
}

TEST_CASE("Unknown command-line arguments are a usage error", "[engine]")
{
    for (const auto& arguments : {juce::StringArray{"--bogus"}, juce::StringArray{"--idle-timeout", "0"},
                                  juce::StringArray{"--idle-timeout", "x"}})
    {
        juce::ChildProcess engine;
        juce::StringArray command{engineExecutable().getFullPathName()};
        command.addArray(arguments);
        REQUIRE(engine.start(command, 0));
        REQUIRE(engine.waitForProcessToFinish(10000));
        CHECK(engine.getExitCode() == 2);
    }
}

TEST_CASE("Waiting for an engine that cannot start can be abandoned", "[engine]")
{
    sideman::test::ScopedTestStorage storage;
    // The engine refuses a relative models folder and exits, so it never becomes healthy.
    storage.setVariable("SIDEMAN_MODELS_DIR", "relative/models");
    int polls = 0;
    const auto connection = makeLauncher(storage.locations()).connect([&] { return ++polls > 5; });
    REQUIRE_FALSE(connection.ok());
    CHECK(connection.error().code == "cancelled");
    CHECK_FALSE(storage.locations().discoveryFile(sideman::product::engineProtocol).existsAsFile());
}

TEST_CASE("discover() rejects a discovery file that does not describe the running engine", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto launcher = makeLauncher(storage.locations());
    const auto connection = launcher.connect(neverStop);
    REQUIRE(connection.ok());
    const auto file = storage.locations().discoveryFile(sideman::product::engineProtocol);
    auto altered = connection.value().discovery;

    SECTION("another protocol")
    {
        altered.protocol = sideman::product::engineProtocol + 1;
    }
    SECTION("another process")
    {
        altered.pid = connection.value().discovery.pid + 1;
    }
    REQUIRE(sideman::writeDiscoveryFile(file, altered).ok());
    const auto found = launcher.discover();
    REQUIRE(sideman::writeDiscoveryFile(file, connection.value().discovery).ok()); // let the guard stop the engine
    REQUIRE_FALSE(found.ok());
    CHECK(found.error().code == "protocol_mismatch");
}

namespace
{
// A request with the session token and an optional JSON body; the response must be JSON valid against `schema`.
httplib::Result jobRequest(int port, const std::string& token, const std::string& method, const std::string& path,
                           const std::string& body = {})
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

void expectSchemaValid(const httplib::Result& result, std::string_view schemaName)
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

void expectJobError(const httplib::Result& result, int status, const std::string& code)
{
    REQUIRE(result);
    CHECK(result->status == status);
    CHECK(errorCode(result) == code);
    expectSchemaValid(result, "error.json");
}
} // namespace

TEST_CASE("Health and error responses match their schemas", "[engine]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const int port = connection.value().discovery.port;
    const auto& token = connection.value().discovery.token;

    const auto health = jobRequest(port, token, "GET", "/v1/health");
    CHECK(health->status == 200);
    expectSchemaValid(health, "health.json");
    expectJobError(jobRequest(port, token, "GET", "/v1/unknown"), 404, "not_found");
    expectJobError(rawRequest(port, "GET", "/v1/health", ""), 401, "unauthorized");
}

TEST_CASE("The job routes validate requests and report unknown jobs", "[engine][jobs]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const int port = connection.value().discovery.port;
    const auto& token = connection.value().discovery.token;

    expectJobError(jobRequest(port, token, "POST", "/v1/jobs", "not json"), 400, "invalid_request");
    expectJobError(jobRequest(port, token, "POST", "/v1/jobs", "[]"), 400, "invalid_request");

    const auto missing = jobRequest(port, token, "POST", "/v1/jobs", R"({"type":"audio.analyze"})");
    expectJobError(missing, 400, "invalid_request");
    const auto details = sideman::json::Document::parse(missing->body);
    REQUIRE(details.ok());
    CHECK(details.value().root()["error"]["details"]["path"].asString() == "/params");
    CHECK(details.value().root()["error"]["details"]["problem"].asString() == "is required");

    expectJobError(jobRequest(port, token, "POST", "/v1/jobs", R"({"type":"Not A Type","params":{}})"), 400,
                   "invalid_request");
    expectJobError(jobRequest(port, token, "POST", "/v1/jobs", R"({"type":"audio.analyze","params":{},"extra":1})"),
                   400, "invalid_request");
    // No job type is registered before its task implements it (models.download in P2.3, audio jobs from P3.3).
    expectJobError(jobRequest(port, token, "POST", "/v1/jobs", R"({"type":"audio.analyze","params":{}})"), 400,
                   "unknown_job_type");

    const std::string unknown = "/v1/jobs/00000000-0000-4000-8000-000000000000";
    expectJobError(jobRequest(port, token, "GET", unknown), 404, "job_not_found");
    expectJobError(jobRequest(port, token, "GET", unknown + "?wait_ms=100&since=3"), 404, "job_not_found");
    expectJobError(jobRequest(port, token, "DELETE", unknown), 404, "job_not_found");
    expectJobError(jobRequest(port, token, "POST", unknown + "/pause"), 404, "job_not_found");
    expectJobError(jobRequest(port, token, "POST", unknown + "/resume"), 404, "job_not_found");
    for (const auto* query : {"?wait_ms=30001", "?wait_ms=-1", "?wait_ms=abc", "?wait_ms=", "?since=1.5"})
        expectJobError(jobRequest(port, token, "GET", unknown + query), 400, "invalid_query");
    expectJobError(rawRequest(port, "POST", "/v1/jobs", ""), 401, "unauthorized");
}

namespace
{
constexpr std::int64_t gib = std::int64_t{1} << 30;

// GET /v1/system once the compute backends have loaded; until then the engine answers 503 backends_loading.
httplib::Result systemOnceBackendsLoaded(int port, const std::string& token)
{
    const auto deadline = std::chrono::steady_clock::now() + 2min;
    auto result = jobRequest(port, token, "GET", "/v1/system");
    while (result && result->status == 503 && std::chrono::steady_clock::now() < deadline)
    {
        CHECK(errorCode(result) == "backends_loading");
        CHECK(result->get_header_value("Retry-After") == "1");
        expectSchemaValid(result, "error.json");
        std::this_thread::sleep_for(50ms);
        result = jobRequest(port, token, "GET", "/v1/system");
    }
    REQUIRE(result);
    REQUIRE(result->status == 200);
    expectSchemaValid(result, "system.json");
    return result;
}

sideman::json::Document parseBody(const httplib::Result& result)
{
    REQUIRE(result);
    auto document = sideman::json::Document::parse(result->body);
    REQUIRE(document.ok());
    return std::move(document).value();
}

constexpr const char* processorSettings =
    R"({"version":1,"device":"cpu","gpu_id":null,"memory_budget_gb":4,"default_quality":"draft",)"
    R"("timeouts":{"idle_shutdown_s":900}})";
} // namespace

TEST_CASE("GET /v1/system reports the computer and the engine's choice for it", "[engine][system]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const int port = connection.value().discovery.port;
    const auto& token = connection.value().discovery.token;

    const auto system = parseBody(systemOnceBackendsLoaded(port, token));
    const auto hardware = system.root()["hardware"];
    CHECK(hardware["memory_total_bytes"].asInt64().value_or(0) > 0);
    CHECK(hardware["cpu"]["logical_cores"].asInt64().value_or(0) > 0);
    const auto selection = system.root()["selection"];
    CHECK(selection["sets"]["core"].asString() == "ace-core");
    CHECK(selection["notice"].isNull());
    expectJobError(rawRequest(port, "GET", "/v1/system", ""), 401, "unauthorized");
}

TEST_CASE("Settings are replaced through the API, followed by the engine and kept across restarts", "[engine][system]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto settingsFile = storage.locations().appData.getChildFile("settings.json");
    const auto logFile = storage.locations().logsDirectory().getChildFile("engine.log");
    {
        const auto connection = makeLauncher(storage.locations()).connect(neverStop);
        REQUIRE(connection.ok());
        const int port = connection.value().discovery.port;
        const auto& token = connection.value().discovery.token;

        const auto defaults = jobRequest(port, token, "GET", "/v1/settings");
        CHECK(defaults->status == 200);
        expectSchemaValid(defaults, "settings.json");
        CHECK(parseBody(defaults).root()["device"].asString() == "auto");
        CHECK_FALSE(settingsFile.existsAsFile()); // defaults are not written until changed

        const auto saved = jobRequest(port, token, "PUT", "/v1/settings", processorSettings);
        CHECK(saved->status == 200);
        CHECK(parseBody(saved).root().equals(sideman::json::Document::parse(processorSettings).value().root()));
        CHECK(settingsFile.existsAsFile());

        // The choice follows the settings: the processor, Draft, and a 4 GiB budget.
        const auto system = parseBody(systemOnceBackendsLoaded(port, token));
        const auto selection = system.root()["selection"];
        CHECK(selection["device"]["kind"].asString() == "cpu");
        CHECK(selection["default_quality"].asString() == "draft");
        CHECK(selection["memory_budget_bytes"].asInt64() == 4 * gib);

        expectJobError(jobRequest(port, token, "PUT", "/v1/settings", "not json"), 400, "invalid_request");
        const auto incomplete = jobRequest(port, token, "PUT", "/v1/settings", R"({"version":1,"device":"gpu"})");
        expectJobError(incomplete, 400, "invalid_request");
        expectJobError(jobRequest(port, token, "PUT", "/v1/settings",
                                  R"({"version":1,"device":"gpu","gpu_id":null,"memory_budget_gb":null,)"
                                  R"("default_quality":null,"timeouts":{"idle_shutdown_s":600}})"),
                       400, "invalid_request");
        CHECK(parseBody(jobRequest(port, token, "GET", "/v1/settings")).root()["device"].asString() == "cpu");
        REQUIRE(connection.value().client.shutdown().ok());
        REQUIRE(waitFor(
            [&] { return !storage.locations().discoveryFile(sideman::product::engineProtocol).existsAsFile(); }, 10s));
    }

    const auto restarted = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(restarted.ok());
    const auto reread =
        jobRequest(restarted.value().discovery.port, restarted.value().discovery.token, "GET", "/v1/settings");
    CHECK(parseBody(reread).root().equals(sideman::json::Document::parse(processorSettings).value().root()));
    CHECK(logFile.loadFileAsString().contains("idle shutdown after 900 s")); // the idle time comes from the settings
}

TEST_CASE("An invalid settings file is set aside and the defaults apply", "[engine][system]")
{
    const sideman::test::ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto settingsFile = storage.locations().appData.getChildFile("settings.json");
    REQUIRE(settingsFile.getParentDirectory().createDirectory());
    REQUIRE(settingsFile.replaceWithText(R"({"version":1,"device":"quantum"})"));

    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const auto settings =
        jobRequest(connection.value().discovery.port, connection.value().discovery.token, "GET", "/v1/settings");
    CHECK(parseBody(settings).root()["device"].asString() == "auto");
    CHECK_FALSE(settingsFile.existsAsFile());
    CHECK(settingsFile.getSiblingFile("settings.json.invalid").existsAsFile());
    CHECK(storage.locations().logsDirectory().getChildFile("engine.log").loadFileAsString().contains("settings.json"));
}

TEST_CASE("The probe option prints the computer's hardware as JSON", "[engine][system]")
{
    juce::ChildProcess engine;
    REQUIRE(engine.start(juce::StringArray{engineExecutable().getFullPathName(), "--probe"},
                         juce::ChildProcess::wantStdOut));
    const auto output = engine.readAllProcessOutput().toStdString();
    REQUIRE(engine.waitForProcessToFinish(60000));
    CHECK(engine.getExitCode() == 0);
    const auto document = sideman::json::Document::parse(output);
    INFO(output);
    REQUIRE(document.ok());
    const auto schema = sideman::engine::embeddedSchema("hardware.json");
    REQUIRE(schema.ok());
    CHECK_FALSE(schema.value()->validate(document.value().root()).has_value());
    CHECK(document.value().root()["memory_total_bytes"].asInt64().value_or(0) > 0);
}
