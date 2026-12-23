// T2 tests of the audio jobs (task P3.3, plan §8.6, §10.2): the real engine checks paths and params when a job is
// submitted (and refuses the settings study's settings), analyses a song without the model files (no listening), and
// refuses to generate without them; fits takes to a new tempo and writes out a take's notes (P8.6).

#include "NotesJson.h"
#include "audio/WavFile.h"
#include "common/Json.h"
#include "common/StorageLocations.h"
#include "http/Schemas.h"

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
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
    // The settings study's settings, only for an engine started with --study (plan §6.11).
    expectJobError(post(generateParams(quoted(song), R"(,"study":{"guidance_scale":3})")), 400, "invalid_params");
    expectJobError(post(R"({"type":"prompt.polish","params":{"caption":"warm bass","instrument":"vocals"}})"), 400,
                   "invalid_params");
    expectJobError(post(R"({"type":"prompt.polish","params":{"caption":"","instrument":"bass"}})"), 400,
                   "invalid_params");
    expectJobError(post(R"({"type":"audio.analyze","params":{"song_path":)" + quoted(song) + R"(,"notes_path":)"
                        + quoted(outside) + "}}"),
                   400, "path_outside_allowed");
}

TEST_CASE("Without the model files a song is analysed without listening, and nothing is generated",
          "[engine][jobs][audio]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());
    const auto song = songInCache(storage.locations());

    // MIDI notes of the grabbed tracks beside the capture (plan §8.5), and the host's tempo and metre.
    const auto notes = song.getSiblingFile("notes.json");
    REQUIRE(notes.replaceWithText(R"({"notes":[{"pitch":45,"start_s":0,"end_s":4,"velocity":90},)"
                                  R"({"pitch":61,"start_s":0,"end_s":4,"velocity":80}]})"));
    const auto analysis = finished(engine, submitted(engine, R"({"type":"audio.analyze","params":{"song_path":)"
                                                                 + quoted(song) + R"(,"notes_path":)" + quoted(notes)
                                                                 + R"(,"bpm":144,"time_signature":"4/4"}})"));
    REQUIRE(analysis.root()["state"].asString() == "succeeded");
    const auto result = analysis.root()["result"];
    const auto schema = sideman::engine::embeddedSchema("audio-analyze-result.json");
    REQUIRE(schema.ok());
    CHECK_FALSE(schema.value()->validate(result).has_value());
    CHECK(result["caption"].isNull());
    CHECK(result["tags"]["genres"].size() == 0); // nothing heard, nothing read
    // The key phase needs no model files (plan §8.11), and its result was published before the job ended.
    CHECK(result["key"]["keyscale"].asString() == "A major");
    CHECK(result["key"]["source"].asString() == "audio+notes");
    CHECK(analysis.root()["partial_result"]["key"]["keyscale"].asString() == "A major");
    CHECK(std::abs(result["duration_s"].asNumber().value_or(0) - 20.0) < 0.01);

    const auto generation = finished(engine, submitted(engine, generateParams(quoted(song))));
    CHECK(generation.root()["state"].asString() == "failed");
    CHECK(generation.root()["error"]["code"].asString() == "model_missing");
    const auto polish = finished(
        engine, submitted(engine, R"({"type":"prompt.polish","params":{"caption":"funky bass","instrument":"bass"}})"));
    CHECK(polish.root()["state"].asString() == "failed");
    CHECK(polish.root()["error"]["code"].asString() == "model_missing");
}

namespace
{
// Runs audio.fit_tempo on `take` from 100 BPM to `toBpm` and returns the fitted take.
juce::File fittedTake(const Engine& engine, const juce::File& take, const char* toBpm)
{
    const auto status =
        finished(engine, submitted(engine, R"({"type":"audio.fit_tempo","params":{"take_path":)" + quoted(take)
                                               + R"(,"from_bpm":100,"to_bpm":)" + toBpm + "}}"));
    INFO(status.root().toJson());
    REQUIRE(status.root()["state"].asString() == "succeeded");
    const auto schema = sideman::engine::embeddedSchema("audio-fit-tempo-result.json");
    REQUIRE(schema.ok());
    CHECK_FALSE(schema.value()->validate(status.root()["result"]).has_value());
    return {juce::String(status.root()["result"]["take_path"].asString().value_or(""))};
}
} // namespace

TEST_CASE("A take is fitted to a new tempo beside a kept take, or in the cache", "[engine][jobs][audio]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());
    const auto source = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/funk_01/stems/drums.wav");
    const auto kept = storage.locations().keptTakesDirectory().getChildFile("project-1/take.wav");
    REQUIRE(kept.getParentDirectory().createDirectory());
    REQUIRE(source.copyFileTo(kept));
    const auto cached = storage.locations().cache.getChildFile("results/earlier-job/take1.wav");
    REQUIRE(cached.getParentDirectory().createDirectory());
    REQUIRE(source.copyFileTo(cached));

    const auto fit = [&](const juce::File& take, const char* toBpm)
    {
        return fittedTake(engine, take, toBpm);
    };

    // Beside the kept take, named after the new tempo.
    const auto besideKept = fit(kept, "103");
    CHECK(besideKept == kept.getSiblingFile("take-103bpm.wav"));
    const auto audio = sideman::engine::readWav(besideKept);
    REQUIRE(audio.ok());
    CHECK(std::abs(audio.value().seconds() - (14.4 * 100.0 / 103.0)) < 0.01);

    // A take in the cache: into the job's results folder.
    const auto inCache = fit(cached, "97.5");
    CHECK(inCache.getFileName() == "take1-97.5bpm.wav");
    CHECK(inCache.isAChildOf(storage.locations().cache.getChildFile("results")));
    CHECK(inCache.getParentDirectory() != cached.getParentDirectory());

    const auto outside = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/funk_01/mix.wav");
    expectJobError(jobRequest(engine.port, engine.token, "POST", "/v1/jobs",
                              R"({"type":"audio.fit_tempo","params":{"take_path":)" + quoted(outside)
                                  + R"(,"from_bpm":100,"to_bpm":103}})"),
                   400, "path_outside_allowed");
}

namespace
{
std::string transcribeParams(const juce::File& take, const std::string& extra = "")
{
    return R"({"type":"audio.transcribe","params":{"take_path":)" + quoted(take)
           + R"(,"take_id":"take-3","instrument":"bass","bpm":144,"time_signature":"4/4")" + extra + "}}";
}

// The job's result, checked against its schema, and the notes JSON it wrote.
sideman::notation::Notes transcribed(const Engine& engine, const std::string& job, const juce::File& expectedNotes)
{
    const auto status = finished(engine, job);
    INFO(status.root().toJson());
    REQUIRE(status.root()["state"].asString() == "succeeded");
    const auto result = status.root()["result"];
    const auto schema = sideman::engine::embeddedSchema("audio-transcribe-result.json");
    REQUIRE(schema.ok());
    CHECK_FALSE(schema.value()->validate(result).has_value());
    CHECK(juce::File(juce::String(result["notes_path"].asString().value_or(""))) == expectedNotes);

    const auto text = expectedNotes.loadFileAsString().toStdString();
    const auto document = sideman::json::Document::parse(text);
    REQUIRE(document.ok());
    const auto notesSchema = sideman::engine::embeddedSchema("notes.schema.json");
    REQUIRE(notesSchema.ok());
    CHECK_FALSE(notesSchema.value()->validate(document.value().root()).has_value());
    auto notes = sideman::notation::notesFromJson(text);
    REQUIRE(notes.ok());
    CHECK(result["stats"]["note_count"].asInt64() == notes.value().stats.noteCount);
    return std::move(notes).value();
}
} // namespace

TEST_CASE("A take's notes are written out beside it", "[engine][jobs][audio][notes]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());
    const auto source = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/stems/bass.wav");
    const auto kept = storage.locations().keptTakesDirectory().getChildFile("project-1/take3.wav");
    REQUIRE(kept.getParentDirectory().createDirectory());
    REQUIRE(source.copyFileTo(kept));
    const auto cached = storage.locations().cache.getChildFile("results/earlier-job/take1.wav");
    REQUIRE(cached.getParentDirectory().createDirectory());
    REQUIRE(source.copyFileTo(cached));
    const auto before = kept.loadFileAsString();

    // Both submitted together: a kept take with its key and caption, a cached one without a key.
    const auto keptJob = submitted(engine, transcribeParams(kept, R"(,"keyscale":"A major",)"
                                                                  R"("caption_used":"upright walking bass",)"
                                                                  R"("start_bar":17,"start_beat_offset":0.5)"));
    const auto cachedJob = submitted(engine, transcribeParams(cached));

    const auto notes = transcribed(engine, keptJob, kept.getSiblingFile("take3.notes.json"));
    CHECK(notes.header.takeId == "take-3");
    CHECK(notes.header.gmProgram == 32);
    CHECK(notes.header.partName == "Upright bass");
    CHECK(notes.header.keySource == "request");
    CHECK(notes.header.startBar == 17);
    CHECK(notes.header.singleLine);
    CHECK(notes.stats.noteCount > 50);
    CHECK(notes.stats.pitchMin >= 23);
    CHECK(notes.stats.pitchMax <= 72);
    CHECK(notes.stats.polyphonyMax == 1);
    CHECK_FALSE(notes.notation.measures.empty());
    CHECK(kept.loadFileAsString() == before); // the take itself is never changed

    const auto heard = transcribed(engine, cachedJob, cached.getSiblingFile("take1.notes.json"));
    CHECK(heard.header.gmProgram == 33);
    CHECK(heard.header.partName == "Bass");
    CHECK(heard.header.keySource != "request");
}

TEST_CASE("audio.transcribe refuses invalid params and paths, and stops when cancelled", "[engine][jobs][audio][notes]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());
    const auto post = [&](const std::string& body)
    {
        return jobRequest(engine.port, engine.token, "POST", "/v1/jobs", body);
    };
    const auto outside = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/stems/bass.wav");
    expectJobError(post(transcribeParams(outside)), 400, "path_outside_allowed");

    // Three minutes of a line at 22 050 Hz, long enough to be cancelled while it is transcribed.
    const auto take = storage.locations().keptTakesDirectory().getChildFile("project-1/long.wav");
    REQUIRE(take.getParentDirectory().createDirectory());
    sideman::engine::AudioBuffer line{.sampleRate = 22'050, .channels = 1, .samples = {}};
    line.samples.resize(std::size_t{22'050} * 180);
    for (std::size_t i = 0; i < line.samples.size(); ++i)
    {
        const double seconds = static_cast<double>(i) / 22'050.0;
        const double frequency =
            110.0 * std::pow(2.0, static_cast<double>(static_cast<int>(seconds * 2.0) % 12) / 12.0);
        line.samples[i] = static_cast<float>(0.3 * std::sin(2.0 * std::numbers::pi * frequency * seconds));
    }
    REQUIRE(sideman::engine::writeWavFloat(take, line).ok());

    expectJobError(post(transcribeParams(take.getSiblingFile("missing.wav"))), 400, "file_not_found");
    expectJobError(post(transcribeParams(take, R"(,"instrument":"drums")")), 400, "invalid_params");
    expectJobError(post(R"({"type":"audio.transcribe","params":{"take_path":)" + quoted(take) + "}}"), 400,
                   "invalid_params");
    expectJobError(post(transcribeParams(take, R"(,"time_signature":"4/5")")), 400, "invalid_params");

    const auto job = submitted(engine, transcribeParams(take));
    for (int attempt = 0; attempt < 400; ++attempt)
    {
        const auto status = parseBody(jobRequest(engine.port, engine.token, "GET", "/v1/jobs/" + job));
        if (status.root()["progress"]["phase"].asString() == "transcribing"
            || status.root()["state"].asString() != "queued")
            break;
        juce::Thread::sleep(5);
    }
    REQUIRE(jobRequest(engine.port, engine.token, "DELETE", "/v1/jobs/" + job));
    const auto status = finished(engine, job);
    CHECK(status.root()["state"].asString() == "cancelled");
    CHECK_FALSE(take.getSiblingFile("long.notes.json").exists());
    CHECK(take.existsAsFile());
}
