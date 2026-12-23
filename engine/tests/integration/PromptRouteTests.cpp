// T2 tests of the prompt routes (task P5.3, plan §6.4, §8.6): the real engine answers POST /v1/prompts/suggest for an
// instrument alone and for an analysed song, refuses invalid bodies and analyses the cache no longer holds, and
// answers within the budget of plan §10.4.

#include "common/Json.h"
#include "common/StorageLocations.h"
#include "http/Schemas.h"

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>

using namespace sideman::test;

namespace
{
struct Engine
{
    int port = 0;
    std::string token;
};

httplib::Result suggest(const Engine& engine, const std::string& body)
{
    return jobRequest(engine.port, engine.token, "POST", "/v1/prompts/suggest", body);
}

// The status of a job once it has ended.
sideman::json::Document endedJob(const Engine& engine, const std::string& job)
{
    for (int attempt = 0; attempt < 60; ++attempt)
    {
        auto status = parseBody(jobRequest(engine.port, engine.token, "GET", "/v1/jobs/" + job + "?wait_ms=5000"));
        const auto state = status.root()["state"].asString().value_or("");
        if (state == "succeeded" || state == "failed" || state == "cancelled")
            return status;
    }
    FAIL("the job did not end");
    return parseBody(jobRequest(engine.port, engine.token, "GET", "/v1/jobs/" + job));
}

// Analyses a fixture song without the model files (no listening) and returns its analysis id.
std::string analysedSong(const Engine& engine, const sideman::StorageLocations& locations)
{
    const auto song = locations.cache.getChildFile("inputs/3c1d2e4f-5a6b-4c7d-8e9f-0a1b2c3d4e5f/song.wav");
    REQUIRE(song.getParentDirectory().createDirectory());
    REQUIRE(juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/funk_01/mix.wav").copyFileTo(song));
    const auto created = jobRequest(engine.port, engine.token, "POST", "/v1/jobs",
                                    R"({"type":"audio.analyze","params":{"song_path":")"
                                        + song.getFullPathName().replace("\\", "\\\\").toStdString() + R"("}})");
    REQUIRE(created);
    REQUIRE(created->status == 202);
    const auto status = endedJob(engine, parseBody(created).root()["job_id"].asString().value_or(""));
    REQUIRE(status.root()["state"].asString() == "succeeded");
    // Without listening there is no caption, and so no tags.
    const auto result = status.root()["result"];
    CHECK(result["caption"].isNull());
    CHECK(result["tags"]["instruments_heard"].size() == 0);
    CHECK(result["tags"]["energy"].isNull());
    return result["analysis_id"].asString().value_or("");
}
} // namespace

TEST_CASE("Suggestions come for an instrument alone and for an analysed song", "[engine][prompts]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const Engine engine{.port = connection.value().discovery.port, .token = connection.value().discovery.token};

    const auto started = std::chrono::steady_clock::now(); // the engine read its prompt library when it started
    const auto alone = suggest(engine, R"({"instrument":"bass","host_bpm":104,"time_signature":"4/4","count":4})");
    const auto elapsed = std::chrono::steady_clock::now() - started;
    REQUIRE(alone);
    REQUIRE(alone->status == 200);
    expectSchemaValid(alone, "prompts-suggest-result.json");
    const auto suggestions = parseBody(alone);
    REQUIRE(suggestions.root().size() == 4);
    CHECK(suggestions.root().at(0)["template_id"].asString() == "bass.pop.locked_pop_groove");
    CHECK(suggestions.root().at(0)["caption"].asString()
          == "fingerstyle electric bass, locked to the kick, steady eighths, pop, warm");
    CHECK(elapsed < std::chrono::milliseconds(250)); // the request itself, budget 50 ms (plan §10.4) plus HTTP
    // The default count is six.
    const auto six = suggest(engine, R"({"instrument":"fx","host_bpm":120,"time_signature":"6/8"})");
    REQUIRE(six);
    CHECK(parseBody(six).root().size() == 6);

    const auto analysisId = analysedSong(engine, storage.locations());
    const auto forSong = suggest(engine, R"({"instrument":"drums","analysis_id":")" + analysisId
                                             + R"(","host_bpm":100,"time_signature":"4/4","count":3})");
    REQUIRE(forSong);
    REQUIRE(forSong->status == 200);
    expectSchemaValid(forSong, "prompts-suggest-result.json");
    CHECK(parseBody(forSong).root().size() == 3);
}

TEST_CASE("Suggestions refuse invalid requests and analyses that are gone", "[engine][prompts]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const Engine engine{.port = connection.value().discovery.port, .token = connection.value().discovery.token};

    expectJobError(suggest(engine, "not json"), 400, "invalid_request");
    expectJobError(suggest(engine, R"({"instrument":"vocals","host_bpm":100,"time_signature":"4/4"})"), 400,
                   "invalid_request");
    expectJobError(suggest(engine, R"({"instrument":"bass","host_bpm":100,"time_signature":"four"})"), 400,
                   "invalid_request");
    expectJobError(suggest(engine, R"({"instrument":"bass","analysis_id":"0d8e6f4a-2c1b-4a3e-9f5d-7b6c8e9a0f1d",)"
                                   R"("host_bpm":100,"time_signature":"4/4"})"),
                   400, "analysis_not_found");
    const auto unauthorised = rawRequest(engine.port, "POST", "/v1/prompts/suggest", "");
    REQUIRE(unauthorised);
    CHECK(unauthorised->status == 401);
}

TEST_CASE("Descriptions are checked and the guide is served", "[engine][prompts]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto connection = makeLauncher(storage.locations()).connect(neverStop);
    REQUIRE(connection.ok());
    const Engine engine{.port = connection.value().discovery.port, .token = connection.value().discovery.token};

    const auto started = std::chrono::steady_clock::now();
    const auto check = jobRequest(engine.port, engine.token, "POST", "/v1/prompts/check",
                                  R"({"instrument":"bass","caption":"warm bass with drums, 120 bpm",)"
                                  R"("host_bpm":120,"time_signature":"4/4"})");
    const auto elapsed = std::chrono::steady_clock::now() - started;
    REQUIRE(check);
    REQUIRE(check->status == 200);
    expectSchemaValid(check, "prompts-check-result.json");
    const auto result = parseBody(check);
    CHECK(result.root()["coverage"]["sound"].asBool() == true);
    REQUIRE(result.root()["hints"].size() >= 2);
    CHECK(result.root()["hints"].at(0)["rule"].asString() == "G1");
    CHECK(result.root()["hints"].at(1)["rule"].asString() == "G3");
    CHECK(elapsed < std::chrono::milliseconds(200)); // budget 20 ms (plan §10.4) plus HTTP
    expectJobError(
        jobRequest(engine.port, engine.token, "POST", "/v1/prompts/check", R"({"instrument":"bass","caption":"warm"})"),
        400, "invalid_request");

    const auto guide = jobRequest(engine.port, engine.token, "GET", "/v1/prompts/guide?instrument=keyboard");
    REQUIRE(guide);
    REQUIRE(guide->status == 200);
    expectSchemaValid(guide, "prompts-guide-result.json");
    CHECK(parseBody(guide).root()["label"].asString() == "Keys");
    expectJobError(jobRequest(engine.port, engine.token, "GET", "/v1/prompts/guide?instrument=vocals"), 400,
                   "invalid_request");
    expectJobError(jobRequest(engine.port, engine.token, "GET", "/v1/prompts/guide"), 400, "invalid_request");
}
