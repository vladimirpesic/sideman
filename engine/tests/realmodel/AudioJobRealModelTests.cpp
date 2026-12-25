// T3 test of the audio jobs (task P3.3, plan §10.2): the real engine with the real model files analyses a fixture
// song and plays a bass part over it, reusing the analysis, and a drum part over the song without its drums, through
// its HTTP API; an engine started for the settings study (P5.6) applies the study's settings and measures dominance.
// The models come from SIDEMAN_TEST_MODELS_DIR or Sideman's models folder and must hold the sets the engine chooses for
// this computer.

#include "audio/Onsets.h"
#include "audio/PostProcess.h"
#include "audio/WavFile.h"
#include "common/Json.h"
#include "common/StorageLocations.h"
#include "http/Schemas.h"

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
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

// The blues fixture's stems without its drums, mixed.
sideman::engine::AudioBuffer songWithoutDrums()
{
    const auto stems = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/stems");
    auto mix = sideman::engine::readWav(stems.getChildFile("bass.wav"));
    REQUIRE(mix.ok());
    for (const auto* name : {"guitar.wav", "keyboard.wav"})
    {
        const auto stem = sideman::engine::readWav(stems.getChildFile(name));
        REQUIRE(stem.ok());
        REQUIRE(stem.value().channels == mix.value().channels);
        REQUIRE(stem.value().sampleRate == mix.value().sampleRate);
        auto& samples = mix.value().samples;
        samples.resize(std::min(samples.size(), stem.value().samples.size()));
        std::ranges::transform(samples, stem.value().samples, samples.begin(), std::plus<>());
    }
    return std::move(mix).value();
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

    // Locked to the song (plan §8.5): measured tempo, at the target loudness or with its peak at the ceiling.
    const auto locked = result["takes"].at(0);
    INFO("take report: " << locked.toJson());
    CHECK(locked["stretch_ratio"].asNumber().value_or(0) > 0.9);
    const auto loudness = locked["loudness_lufs"].asNumber().value_or(0);
    const auto peak = locked["true_peak_dbtp"].asNumber().value_or(0);
    CHECK(peak <= -0.99);
    CHECK((std::abs(loudness - -18.0) <= 0.3 || std::abs(peak - -1.0) <= 0.01));

    const auto take = juce::File(juce::String(result["takes"].at(0)["path"].asString().value_or("")));
    CHECK(take.isAChildOf(locations.value().cache.getChildFile("results")));
    const auto audio = sideman::engine::readWav(take);
    REQUIRE(audio.ok());
    CHECK(audio.value().sampleRate == 48'000);
    CHECK(audio.value().channels == 2);
    CHECK(std::abs(audio.value().seconds() - 20.0) < 0.001); // cut to the song's length
    // The offset is removed only when it was measured clearly (ADR-047): at least 20 ms, with a normalised correlation
    // of at least 0.2. A bass part against a whole mix often correlates less; its alignment is checked with drums.
    const auto measured = locked["measured_offset_s"].asNumber();
    const auto strength = locked["alignment_strength"].asNumber();
    REQUIRE(measured.has_value());
    REQUIRE(strength.has_value());
    const bool clear = std::abs(measured.value_or(0)) >= 0.020 && strength.value_or(0) >= 0.2;
    CHECK(std::abs(locked["offset_s"].asNumber().value_or(-1) - (clear ? measured.value_or(0) : 0.0)) < 1e-9);
}

TEST_CASE("A drum part over a song without its drums lands on its onsets", "[realmodel][jobs]")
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

    const auto withoutDrums = songWithoutDrums();
    const auto song = locations.value().cache.getChildFile("inputs/0d8e6f4a-2c1b-4a3e-9f5d-7b6c8e9a0f1d/song.wav");
    REQUIRE(song.getParentDirectory().createDirectory());
    REQUIRE(sideman::engine::writeWavFloat(song, withoutDrums).ok());
    const auto songPath = "\"" + song.getFullPathName().replace("\\", "\\\\").toStdString() + "\"";

    std::set<std::string> generating;
    const auto generation =
        finish(engine,
               submit(engine, R"({"type":"audio.generate","params":{"mode":"lego","track":"drums",)"
                              R"("caption":"tight acoustic drum kit, shuffle groove, steady backbeat, blues",)"
                              R"("song_path":)"
                                  + songPath
                                  + R"(,"duration_s":20,"bpm":144,"time_signature":"4/4","keyscale":"A major",)"
                                    R"("quality":"draft","steps":8,"seed":7,"takes":1}})"),
               generating);
    expectResult(generation, "audio-generate-result.json");
    CHECK(generating.contains("reading")); // without an analysis the song is encoded for the job
    const auto locked = generation.root()["result"]["takes"].at(0);
    INFO("take report: " << locked.toJson());
    const auto take = sideman::engine::readWav(juce::File(juce::String(locked["path"].asString().value_or(""))));
    REQUIRE(take.ok());

    // After locking, the take's onsets sit on the song's within 20 ms (plan §10.2 T3), measured as the post-processing
    // does (within half a sixteenth note) and clearly: a drum part correlates with a song's onsets (ADR-047).
    const auto residual =
        sideman::engine::alignTake(withoutDrums, take.value(), sideman::engine::alignmentWindowSeconds(144));
    REQUIRE(residual.has_value());
    const auto measured = residual.value_or(sideman::engine::Alignment{});
    INFO("residual " << measured.delaySeconds << " s, strength " << measured.strength);
    CHECK(measured.strength >= 0.2);
    CHECK(std::abs(measured.delaySeconds) < 0.020);
}

namespace
{
// Whether a description check found other instruments or vocals in its text (rules G2 and G3).
bool namesOtherParts(const sideman::json::Value& check)
{
    const auto hints = check["hints"];
    for (std::size_t i = 0; i < hints.size(); ++i)
    {
        const auto rule = hints.at(i)["rule"].asString().value_or("");
        if (rule == "G2" || rule == "G3")
            return true;
    }
    return false;
}
} // namespace

TEST_CASE("The engine polishes a description into the model's phrasing", "[realmodel][jobs]")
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

    // The format pass writes text only (no audio codes, ADR-052): no writing or rendering phase.
    std::set<std::string> phases;
    const auto polished = finish(
        engine,
        submit(
            engine,
            R"({"type":"prompt.polish","params":{"caption":"funky bass, slap, tight","instrument":"bass","host_bpm":104}})"),
        phases);
    expectResult(polished, "prompt-polish-result.json");
    const auto caption = polished.root()["result"]["caption"].asString().value_or("");
    INFO("polished: " << caption);
    CHECK_FALSE(caption.empty());
    CHECK(caption != "funky bass, slap, tight");
    CHECK(phases.contains("polishing"));
    CHECK_FALSE(phases.contains("writing"));
    CHECK_FALSE(phases.contains("rendering"));
    // Re-checked before it is offered (plan §6.3): the check of prompts-check-result.json, with the coverage of the
    // rewritten text.
    const auto schema = sideman::engine::embeddedSchema("prompts-check-result.json");
    REQUIRE(schema.ok());
    INFO("check: " << polished.root()["result"]["check"].toJson());
    CHECK_FALSE(schema.value()->validate(polished.root()["result"]["check"]).has_value());
    // Filtered to the part (ADR-052): the offered text names no other instrument and no vocals (rules G2 and G3).
    CHECK_FALSE(namesOtherParts(polished.root()["result"]["check"]));
}

TEST_CASE("An engine started for the settings study applies its settings and measures dominance", "[realmodel][jobs]")
{
    const auto models = developerModels(); // before the storage folders point at the test's temporary folder
    ScopedTestStorage storage;
    storage.setVariable("SIDEMAN_MODELS_DIR", models.getFullPathName().toStdString());
    const auto locations = sideman::StorageLocations::resolve(sideman::processEnvironment());
    REQUIRE(locations.ok());
    const EngineGuard guard{locations.value()};
    // tools/prompts/evaluate.py starts the engine this way (plan §6.11); the plugin never does.
    juce::ChildProcess process;
    REQUIRE(process.start(juce::StringArray{engineExecutable().getFullPathName(), "--study"}, 0));
    sideman::Result<sideman::EngineConnection> connection = sideman::makeError("engine_not_running", "");
    REQUIRE(waitFor(
        [&]
        {
            connection = makeLauncher(locations.value()).discover();
            return connection.ok();
        },
        std::chrono::seconds(20)));
    const Engine engine{.port = connection.value().discovery.port, .token = connection.value().discovery.token};

    const auto song = locations.value().cache.getChildFile("inputs/6c1e2d3f-4a5b-4c6d-8e7f-9a0b1c2d3e4f/song.wav");
    REQUIRE(song.getParentDirectory().createDirectory());
    REQUIRE(sideman::engine::writeWavFloat(song, songWithoutDrums()).ok());
    const auto songPath = "\"" + song.getFullPathName().replace("\\", "\\\\").toStdString() + "\"";

    std::set<std::string> phases;
    const auto generation = finish(
        engine,
        submit(engine, R"({"type":"audio.generate","params":{"mode":"lego","track":"drums",)"
                       R"("caption":"tight acoustic kit, shuffle, blues","song_path":)"
                           + songPath
                           + R"(,"duration_s":10,"bpm":144,"time_signature":"4/4","keyscale":"A major",)"
                             R"("quality":"draft","steps":8,"seed":11,"takes":1,)"
                             R"("study":{"guidance_scale":3,"instrumental_suffix":false,"dominance_steps":8}}})"),
        phases);
    expectResult(generation, "audio-generate-result.json");
    const auto result = generation.root()["result"];
    CHECK(result["caption_used"].asString() == "tight acoustic kit, shuffle, blues"); // no ", instrumental"
    CHECK(result["study"]["guidance_scale"].asNumber() == 3.0);
    CHECK(result["study"]["instrumental_suffix"].asBool() == false);
    REQUIRE(result["study"]["dominance"].size() == 1);
    const auto dominance = result["study"]["dominance"].at(0).asNumber();
    REQUIRE(dominance.has_value());
    CHECK(dominance.value_or(0.0) > 0.0);
    CHECK(dominance.value_or(2.0) <= 1.0);
    CHECK(phases.contains("measuring"));
}
