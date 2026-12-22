// T2 tests of the audio jobs (task P3.3, plan §8.6, §10.2): the real engine checks paths and params when a job is
// submitted, analyses a song without the model files (no listening), and refuses to generate without them.

#include "common/Json.h"
#include "common/StorageLocations.h"

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>

using namespace sideman::test;

namespace
{
struct Engine
{
    int port = 0;
    std::string token;
};

Engine connected(const sideman::StorageLocations& locations)
{
    const auto connection = makeLauncher(locations).connect(neverStop);
    REQUIRE(connection.ok());
    return {.port = connection.value().discovery.port, .token = connection.value().discovery.token};
}

// A fixture song (20 s) copied into the cache, as the plugin writes a capture (plan §8.5).
juce::File songInCache(const sideman::StorageLocations& locations)
{
    const auto source = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/mix.wav");
    const auto target = locations.cache.getChildFile("inputs/0b6c3a52-7f0e-4b8c-9a51-2d3c4e5f6a7b/song.wav");
    REQUIRE(target.getParentDirectory().createDirectory());
    REQUIRE(source.copyFileTo(target));
    return target;
}

std::string quoted(const juce::File& file)
{
    // JSON string of a path: backslashes (Windows) escaped.
    return "\"" + file.getFullPathName().replace("\\", "\\\\").toStdString() + "\"";
}

std::string generateParams(const std::string& song, const std::string& extra = "")
{
    return R"({"type":"audio.generate","params":{"mode":"lego","track":"bass","caption":"warm bass",)"
           R"("song_path":)"
           + song + R"(,"duration_s":20,"bpm":144,"time_signature":"4/4","quality":"draft","takes":1)" + extra + "}}";
}

sideman::json::Document finished(const Engine& engine, const std::string& job)
{
    for (int attempt = 0; attempt < 60; ++attempt)
    {
        const auto result = jobRequest(engine.port, engine.token, "GET", "/v1/jobs/" + job + "?wait_ms=5000");
        REQUIRE(result);
        expectSchemaValid(result, "job-status.json");
        auto status = parseBody(result);
        const auto state = status.root()["state"].asString().value_or("");
        if (state == "succeeded" || state == "failed" || state == "cancelled")
            return status;
    }
    FAIL("the job did not end");
    return parseBody(jobRequest(engine.port, engine.token, "GET", "/v1/jobs/" + job));
}

std::string submitted(const Engine& engine, const std::string& body)
{
    const auto created = jobRequest(engine.port, engine.token, "POST", "/v1/jobs", body);
    REQUIRE(created);
    INFO(created->body);
    REQUIRE(created->status == 202);
    return parseBody(created).root()["job_id"].asString().value_or("");
}
} // namespace

TEST_CASE("Audio jobs refuse paths outside the allowed folders and invalid params when submitted",
          "[engine][jobs][audio]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());
    const auto song = songInCache(storage.locations());

    const auto outside = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/mix.wav");
    const auto post = [&](const std::string& body)
    {
        return jobRequest(engine.port, engine.token, "POST", "/v1/jobs", body);
    };
    expectJobError(post(generateParams(quoted(outside))), 400, "path_outside_allowed");
    expectJobError(post(R"({"type":"audio.analyze","params":{"song_path":)" + quoted(outside) + "}}"), 400,
                   "path_outside_allowed");
    const auto traversal =
        storage.locations().cache.getChildFile("inputs").getFullPathName().toStdString() + "/../../../outside.wav";
    expectJobError(post(generateParams("\"" + juce::String(traversal).replace("\\", "\\\\").toStdString() + "\"")), 400,
                   "path_outside_allowed");
    expectJobError(post(generateParams(quoted(song.getSiblingFile("missing.wav")))), 400, "file_not_found");
    expectJobError(post(generateParams(quoted(song), R"(,"takes":4)")), 400, "invalid_params");
    expectJobError(post(generateParams(quoted(song), R"(,"track":"vocals")")), 400, "invalid_params");
}

TEST_CASE("Without the model files a song is analysed without listening, and nothing is generated",
          "[engine][jobs][audio]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());
    const auto song = songInCache(storage.locations());

    const auto analysis =
        finished(engine, submitted(engine, R"({"type":"audio.analyze","params":{"song_path":)" + quoted(song) + "}}"));
    REQUIRE(analysis.root()["state"].asString() == "succeeded");
    const auto result = analysis.root()["result"];
    const auto schema = sideman::engine::embeddedSchema("audio-analyze-result.json");
    REQUIRE(schema.ok());
    CHECK_FALSE(schema.value()->validate(result).has_value());
    CHECK(result["caption"].isNull());
    CHECK(std::abs(result["duration_s"].asNumber().value_or(0) - 20.0) < 0.01);

    const auto generation = finished(engine, submitted(engine, generateParams(quoted(song))));
    CHECK(generation.root()["state"].asString() == "failed");
    CHECK(generation.root()["error"]["code"].asString() == "model_missing");
}
