// T3 test of the audio jobs (task P3.3, plan §10.2): the real engine with the real model files analyses a fixture
// song and plays a bass part over it, reusing the analysis, through its HTTP API. The models come from
// SIDEMAN_TEST_MODELS_DIR or Sideman's models folder and must hold the sets the engine chooses for this computer.

#include "audio/WavFile.h"
#include "common/Json.h"
#include "common/StorageLocations.h"
#include "http/Schemas.h"

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>
#include <string>

using namespace sideman::test;

namespace
{
juce::File developerModels()
{
    if (const auto configured = sideman::processEnvironment()("SIDEMAN_TEST_MODELS_DIR"))
        return {juce::String(*configured)};
    const auto locations = sideman::StorageLocations::resolve(sideman::processEnvironment());
    REQUIRE(locations.ok());
    return locations.value().models;
}

struct Engine
{
    int port = 0;
    std::string token;
};

std::string submit(const Engine& engine, const std::string& body)
{
    const auto created = jobRequest(engine.port, engine.token, "POST", "/v1/jobs", body);
    REQUIRE(created);
    INFO(created->body);
    REQUIRE(created->status == 202);
    return parseBody(created).root()["job_id"].asString().value_or("");
}

// Long-polls the job to its end, collecting the phases it reports.
sideman::json::Document finish(const Engine& engine, const std::string& job, std::set<std::string>& phases)
{
    for (;;)
    {
        const auto result = jobRequest(engine.port, engine.token, "GET", "/v1/jobs/" + job + "?wait_ms=20000");
        REQUIRE(result);
        expectSchemaValid(result, "job-status.json");
        auto status = parseBody(result);
        if (const auto phase = status.root()["progress"]["phase"].asString())
            phases.insert(*phase);
        const auto state = status.root()["state"].asString().value_or("");
        if (state == "succeeded" || state == "failed" || state == "cancelled")
            return status;
    }
}

void expectResult(const sideman::json::Document& status, const char* schemaName)
{
    INFO(status.root().toJson());
    REQUIRE(status.root()["state"].asString() == "succeeded");
    const auto schema = sideman::engine::embeddedSchema(schemaName);
    REQUIRE(schema.ok());
    CHECK_FALSE(schema.value()->validate(status.root()["result"]).has_value());
}
} // namespace

TEST_CASE("The engine listens to a song and plays a part over it", "[realmodel][jobs]")
{
    const auto models = developerModels(); // before the storage folders point at the test's temporary folder
    ScopedTestStorage storage;
    storage.setVariable("SIDEMAN_MODELS_DIR", models.getFullPathName().toStdString());
    const auto locations = sideman::StorageLocations::resolve(sideman::processEnvironment());
    REQUIRE(locations.ok());
    const EngineGuard guard{locations.value()};
    const auto connection = makeLauncher(locations.value()).connect(neverStop);
    REQUIRE(connection.ok());
    const Engine engine{.port = connection.value().discovery.port, .token = connection.value().discovery.token};

    const auto song = locations.value().cache.getChildFile("inputs/5a1f0c2e-3b4d-4e6f-8a9b-0c1d2e3f4a5b/song.wav");
    REQUIRE(song.getParentDirectory().createDirectory());
    REQUIRE(juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/mix.wav").copyFileTo(song));
    const auto songPath = "\"" + song.getFullPathName().replace("\\", "\\\\").toStdString() + "\"";

    std::set<std::string> listening;
    const auto analysis = finish(
        engine, submit(engine, R"({"type":"audio.analyze","params":{"song_path":)" + songPath + "}}"), listening);
    expectResult(analysis, "audio-analyze-result.json");
    const auto analysisId = analysis.root()["result"]["analysis_id"].asString().value_or("");
    CHECK_FALSE(analysis.root()["result"]["caption"].asString().value_or("").empty());
    CHECK(listening.contains("listening"));

    std::set<std::string> generating;
    const auto generation =
        finish(engine,
               submit(engine, R"({"type":"audio.generate","params":{"mode":"lego","track":"bass",)"
                              R"("caption":"fingerstyle electric bass, blues, warm round tone","analysis_id":")"
                                  + analysisId + R"(","song_path":)" + songPath
                                  + R"(,"duration_s":20,"bpm":144,"time_signature":"4/4","keyscale":"A major",)"
                                    R"("quality":"draft","steps":8,"seed":99,"takes":1}})"),
               generating);
    expectResult(generation, "audio-generate-result.json");
    const auto result = generation.root()["result"];
    CHECK(result["caption_used"].asString() == "fingerstyle electric bass, blues, warm round tone, instrumental");
    CHECK(result["bpm"].asInt64() == 144);
    CHECK(result["time_signature"].asString() == "4");
    CHECK(result["takes"].at(0)["seed"].asInt64() == 99);
    CHECK(generating.contains("writing"));
    CHECK(generating.contains("rendering"));
    CHECK_FALSE(generating.contains("reading")); // the analysis' encoding of the song was reused

    const auto take = juce::File(juce::String(result["takes"].at(0)["path"].asString().value_or("")));
    CHECK(take.isAChildOf(locations.value().cache.getChildFile("results")));
    const auto audio = sideman::engine::readWav(take);
    REQUIRE(audio.ok());
    CHECK(audio.value().sampleRate == 48'000);
    CHECK(audio.value().channels == 2);
    CHECK(std::abs(audio.value().seconds() - 20.0) < 0.1);
}
