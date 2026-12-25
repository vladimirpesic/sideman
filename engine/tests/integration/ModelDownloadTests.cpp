// T2 tests of the model routes and the downloader (task P2.3, plan §8.6, §10.2): the real engine downloads the real
// vae-BF16.gguf from the pinned repository, is killed in the middle (a real interruption), resumes, pauses and
// resumes again, verifies the file, and repairs it after it is truncated on disk. The free-space check runs against a
// real, small RAM disk (Linux; see run_on_small_volume.sh).

#include "audio/WavFile.h"
#include "common/EngineLauncher.h"
#include "common/Json.h"
#include "common/StorageLocations.h"
#include "models/Manifest.h"

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>
#include <sideman/Product.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

using namespace sideman::test;

namespace
{
using namespace std::chrono_literals;

const sideman::engine::ModelFile& manifestFile(const std::string& setId, std::size_t index)
{
    const auto& manifest = sideman::engine::Manifest::embedded();
    REQUIRE(manifest.ok());
    const auto* set = manifest.value().find(setId);
    REQUIRE(set != nullptr);
    REQUIRE(index < set->files.size());
    return set->files[index];
}

struct Connection
{
    int port = 0;
    std::string token;
};

Connection connected(const sideman::StorageLocations& locations)
{
    const auto connection = makeLauncher(locations).connect(neverStop);
    REQUIRE(connection.ok());
    return {.port = connection.value().discovery.port, .token = connection.value().discovery.token};
}

sideman::json::Document modelsReport(const Connection& engine)
{
    const auto result = jobRequest(engine.port, engine.token, "GET", "/v1/models");
    REQUIRE(result);
    REQUIRE(result->status == 200);
    expectSchemaValid(result, "models.json");
    return parseBody(result);
}

sideman::json::Value setEntry(const sideman::json::Document& report, std::string_view id)
{
    const auto sets = report.root()["sets"];
    for (std::size_t i = 0; i < sets.size(); ++i)
    {
        if (sets.at(i)["id"].asString() == id)
            return sets.at(i);
    }
    FAIL("no set " << id);
    return {};
}

std::string statusOf(const Connection& engine, std::string_view setId)
{
    const auto report = modelsReport(engine);
    return setEntry(report, setId)["status"].asString().value_or("");
}

std::string startDownload(const Connection& engine, const std::string& sets)
{
    const auto created =
        jobRequest(engine.port, engine.token, "POST", "/v1/models/download", R"({"sets":)" + sets + "}");
    REQUIRE(created);
    REQUIRE(created->status == 202);
    expectSchemaValid(created, "job-created.json");
    return parseBody(created).root()["job_id"].asString().value_or("");
}

// Long-polls the job until it has ended or `timeout` has passed; returns its last status body.
sideman::json::Document finishedJob(const Connection& engine, const std::string& job, std::chrono::minutes timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;)
    {
        const auto result = jobRequest(engine.port, engine.token, "GET", "/v1/jobs/" + job + "?wait_ms=20000");
        REQUIRE(result);
        REQUIRE(result->status == 200);
        expectSchemaValid(result, "job-status.json");
        auto status = parseBody(result);
        const auto state = status.root()["state"].asString().value_or("");
        if (state == "succeeded" || state == "failed" || state == "cancelled"
            || std::chrono::steady_clock::now() > deadline)
            return status;
    }
}

std::int64_t sizeOf(const juce::File& file)
{
    return file.existsAsFile() ? file.getSize() : 0;
}

// The developer's (or CI's) models folder: SIDEMAN_TEST_MODELS_DIR, else the default one of plan §8.9.
juce::File developerModelsFolder()
{
    if (const auto configured = sideman::processEnvironment()("SIDEMAN_TEST_MODELS_DIR"))
        return {juce::String(*configured)};
    const auto locations = sideman::StorageLocations::resolve(sideman::processEnvironment());
    return locations.ok() ? locations.value().models : juce::File();
}

// The text encoder of the core set comes from the developer's models folder when it is there, so that the download
// test fetches only the VAE; it is verified like any present file before the download starts. Returns whether it
// was provided (otherwise it is downloaded too).
bool provideTextEncoder(const juce::File& models, const sideman::engine::ModelFile& encoder)
{
    const auto source = developerModelsFolder().getChildFile(juce::String(encoder.name));
    if (!source.existsAsFile() || source.getSize() != encoder.size)
        return false;
    const auto link = models.getChildFile(juce::String(encoder.name));
    if (!source.createSymbolicLink(link, true))
        REQUIRE(source.copyFileTo(link));
    return true;
}

// Starts an engine as a child process, starts the core download and kills the engine once at least 32 MiB of the
// VAE have arrived (a real interruption); returns the size of the partial file left behind.
std::int64_t downloadUntilKilled(const sideman::StorageLocations& locations, const sideman::engine::ModelFile& vae)
{
    const auto part = locations.models.getChildFile(juce::String(vae.name + ".part"));
    const auto discoveryFile = locations.discoveryFile(sideman::product::engineProtocol);
    juce::ChildProcess engineProcess;
    REQUIRE(engineProcess.start(engineExecutable().getFullPathName(), 0));
    REQUIRE(waitFor([&] { return discoveryFile.existsAsFile(); }, 20s));
    const auto discovery = makeLauncher(locations).discover();
    REQUIRE(discovery.ok());
    const Connection engine{.port = discovery.value().discovery.port, .token = discovery.value().discovery.token};
    const auto job = startDownload(engine, R"(["ace-core"])");
    constexpr std::int64_t enough = std::int64_t{32} << 20;
    REQUIRE(waitFor([&] { return sizeOf(part) >= enough; }, 10min));
    const auto report = modelsReport(engine);
    CHECK(setEntry(report, "ace-core")["status"].asString() == "downloading");
    CHECK(setEntry(report, "ace-core")["download_job_id"].asString() == job);
    REQUIRE(engineProcess.kill());
    REQUIRE(engineProcess.waitForProcessToFinish(10000));
    return sizeOf(part);
}

// Pauses the job, checks that nothing arrives while it is paused, and resumes it.
void pauseAndResume(const Connection& engine, const std::string& job, const juce::File& part)
{
    const auto paused = jobRequest(engine.port, engine.token, "POST", "/v1/jobs/" + job + "/pause");
    REQUIRE(paused->status == 200);
    CHECK(parseBody(paused).root()["state"].asString() == "paused");
    REQUIRE(waitFor([&] { return statusOf(engine, "ace-core") == "paused"; }, 2min));
    const auto atPause = sizeOf(part);
    std::this_thread::sleep_for(1500ms);
    CHECK(sizeOf(part) == atPause);
    const auto resumed = jobRequest(engine.port, engine.token, "POST", "/v1/jobs/" + job + "/resume");
    REQUIRE(resumed->status == 200);
}

// Waits for a download job to succeed and returns how many bytes it received.
std::int64_t downloadedBytes(const Connection& engine, const std::string& job)
{
    const auto done = finishedJob(engine, job, 20min);
    INFO(done.root().toJson());
    REQUIRE(done.root()["state"].asString() == "succeeded");
    const auto schema = sideman::engine::embeddedSchema("models-download-result.json");
    REQUIRE(schema.ok());
    CHECK_FALSE(schema.value()->validate(done.root()["result"]).has_value());
    return done.root()["result"]["downloaded_bytes"].asInt64().value_or(-1);
}
} // namespace

namespace
{
// A job that runs for a while: a three-minute take in the cache being transcribed.
std::string longJob(const Connection& engine, const sideman::StorageLocations& locations)
{
    const auto take = locations.cache.getChildFile("results/delete-test/take1.wav");
    REQUIRE(take.getParentDirectory().createDirectory());
    sideman::engine::AudioBuffer audio{.sampleRate = 22'050, .channels = 1, .samples = {}};
    audio.samples.assign(std::size_t{22'050} * 180, 0.1f);
    REQUIRE(sideman::engine::writeWavFloat(take, audio).ok());
    const auto created = jobRequest(engine.port, engine.token, "POST", "/v1/jobs",
                                    R"({"type":"audio.transcribe","params":{"take_path":")"
                                        + take.getFullPathName().replace("\\", "\\\\").toStdString()
                                        + R"(","take_id":"t","instrument":"bass","bpm":120,"time_signature":"4/4"}})");
    REQUIRE(created->status == 202);
    return parseBody(created).root()["job_id"].asString().value_or("");
}
} // namespace

TEST_CASE("GET /v1/models lists every set and POST /v1/models/download checks its request", "[engine][models]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());

    const auto report = modelsReport(engine);
    CHECK(report.root()["folder"].asString() == storage.locations().models.getFullPathName().toStdString());
    CHECK(report.root()["total_on_disk_bytes"].asInt64() == 0);
    CHECK(report.root()["sets"].size() == sideman::engine::Manifest::embedded().value().sets.size());
    CHECK(setEntry(report, "ace-core")["status"].asString() == "missing");
    CHECK(setEntry(report, "ace-core")["display_name"].asString() == "Core");
    CHECK(setEntry(report, "ace-lm-0.6B")["display_name"].asString() == "Arranger");

    const auto post = [&](const std::string& body)
    {
        return jobRequest(engine.port, engine.token, "POST", "/v1/models/download", body);
    };
    expectJobError(post("not json"), 400, "invalid_request");
    const auto empty = post(R"({"sets":[]})");
    expectJobError(empty, 400, "invalid_request");
    CHECK(parseBody(empty).root()["error"]["details"]["path"].asString() == "/sets");
    expectJobError(post(R"({"sets":["ace-core"],"extra":true})"), 400, "invalid_request");
    expectJobError(post(R"({"sets":["ace-core","no-such-set"]})"), 400, "unknown_model_set");
    expectJobError(rawRequest(engine.port, "GET", "/v1/models", ""), 401, "unauthorized");

    // Through the generic job route an unknown set is a failed job.
    const auto created = jobRequest(engine.port, engine.token, "POST", "/v1/jobs",
                                    R"({"type":"models.download","params":{"sets":["no-such-set"]}})");
    REQUIRE(created->status == 202);
    const auto job = parseBody(created).root()["job_id"].asString().value_or("");
    const auto ended = finishedJob(engine, job, 1min);
    CHECK(ended.root()["state"].asString() == "failed");
    CHECK(ended.root()["error"]["code"].asString() == "unknown_model_set");
}

TEST_CASE("POST /v1/models/delete removes a set's files, but not while a job runs", "[engine][models]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto engine = connected(storage.locations());
    const auto remove = [&](const std::string& body)
    {
        return jobRequest(engine.port, engine.token, "POST", "/v1/models/delete", body);
    };
    expectJobError(remove("not json"), 400, "invalid_request");
    expectJobError(remove(R"({"set":"no-such-set"})"), 400, "unknown_set");

    // A partial download of the arranger set.
    const auto arranger = manifestFile("ace-lm-0.6B", 0); // a copy: the set id is a temporary
    REQUIRE(storage.locations().models.createDirectory());
    const auto part = storage.locations().models.getChildFile(juce::String(arranger.name + ".part"));
    REQUIRE(part.replaceWithData(std::string(1000, 'x').data(), 1000));

    // While a job runs (a three-minute take being transcribed), nothing is deleted.
    const auto job = longJob(engine, storage.locations());
    expectJobError(remove(R"({"set":"ace-lm-0.6B"})"), 409, "jobs_running");
    CHECK(part.existsAsFile());
    REQUIRE(jobRequest(engine.port, engine.token, "DELETE", "/v1/jobs/" + job));
    static_cast<void>(finishedJob(engine, job, 1min));

    const auto deleted = remove(R"({"set":"ace-lm-0.6B"})");
    REQUIRE(deleted);
    INFO(deleted->body);
    REQUIRE(deleted->status == 200);
    expectSchemaValid(deleted, "models-delete-result.json");
    CHECK(parseBody(deleted).root()["freed_bytes"].asInt64() == 1000);
    CHECK_FALSE(part.exists());
    CHECK(setEntry(modelsReport(engine), "ace-lm-0.6B")["on_disk_bytes"].asInt64() == 0);
}

TEST_CASE("A real download is interrupted, resumed, paused, verified and repaired after truncation",
          "[engine][models][network]")
{
    const auto vae = manifestFile("ace-core", 0);
    const auto encoder = manifestFile("ace-core", 1);
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto& models = storage.locations().models;
    REQUIRE(models.createDirectory());
    const bool encoderProvided = provideTextEncoder(models, encoder);
    const auto vaeFile = models.getChildFile(juce::String(vae.name));
    const auto vaePart = models.getChildFile(juce::String(vae.name + ".part"));

    const auto interruptedAt = downloadUntilKilled(storage.locations(), vae);
    REQUIRE(interruptedAt > 0);
    REQUIRE(interruptedAt < vae.size);
    REQUIRE_FALSE(vaeFile.existsAsFile());

    // A new engine continues the partial file; only the rest of the VAE travels.
    const auto engine = connected(storage.locations());
    CHECK(statusOf(engine, "ace-core") == "missing");
    const auto job = startDownload(engine, R"(["ace-core"])");
    pauseAndResume(engine, job, vaePart);
    CHECK(downloadedBytes(engine, job) == vae.size - interruptedAt + (encoderProvided ? 0 : encoder.size));
    CHECK(sizeOf(vaeFile) == vae.size);
    CHECK_FALSE(vaePart.existsAsFile());
    CHECK(statusOf(engine, "ace-core") == "ready");
    const auto report = modelsReport(engine);
    CHECK(setEntry(report, "ace-core")["on_disk_bytes"].asInt64() == vae.size + encoder.size);

    // A truncated file is reported as damaged, and the download continues it instead of starting again.
    std::filesystem::resize_file(vaeFile.getFullPathName().toStdString(), static_cast<std::uintmax_t>(vae.size / 2));
    CHECK(statusOf(engine, "ace-core") == "corrupt");
    CHECK(downloadedBytes(engine, startDownload(engine, R"(["ace-core"])")) == vae.size - (vae.size / 2));
    CHECK(statusOf(engine, "ace-core") == "ready");

    // Nothing is downloaded when everything is present.
    CHECK(downloadedBytes(engine, startDownload(engine, R"(["ace-core"])")) == 0);
}

// Hidden from the default run: engine/tests/CMakeLists.txt runs it on Linux through run_on_small_volume.sh, which
// provides SIDEMAN_TEST_SMALL_VOLUME, a real RAM disk of a few megabytes.
TEST_CASE("A download that does not fit on the volume fails before it starts", "[engine][models][.small-volume]")
{
    const auto volume = sideman::processEnvironment()("SIDEMAN_TEST_SMALL_VOLUME").value_or("");
    REQUIRE_FALSE(volume.empty());
    ScopedTestStorage storage;
    const auto models = juce::File(juce::String(volume)).getChildFile("models-" + juce::Uuid().toString());
    storage.setVariable("SIDEMAN_MODELS_DIR", models.getFullPathName().toStdString());
    const auto locations = sideman::StorageLocations::resolve(sideman::processEnvironment());
    REQUIRE(locations.ok());
    const EngineGuard guard{locations.value()};
    const auto engine = connected(locations.value());

    const auto report = modelsReport(engine);
    CHECK(report.root()["free_bytes"].asInt64() < (std::int64_t{64} << 20));
    const auto job = startDownload(engine, R"(["ace-core"])");
    const auto ended = finishedJob(engine, job, 2min);
    CHECK(ended.root()["state"].asString() == "failed");
    CHECK(ended.root()["error"]["code"].asString() == "insufficient_space");
    CHECK(ended.root()["error"]["message"].asString().value_or("").find("free") != std::string::npos);
    CHECK(models.findChildFiles(juce::File::findFiles, false, "*.part").isEmpty()); // nothing was written
    CHECK(statusOf(engine, "ace-core") == "missing");
    models.deleteRecursively();
}

#if !defined(_WIN32)
namespace
{
// Downloads ace-core and expects the job to fail with `code`, leaving the set missing.
void expectDownloadFails(const Connection& engine, std::string_view code)
{
    const auto ended = finishedJob(engine, startDownload(engine, R"(["ace-core"])"), 2min);
    INFO(ended.root().toJson());
    CHECK(ended.root()["state"].asString() == "failed");
    CHECK(ended.root()["error"]["code"].asString() == code);
    CHECK(statusOf(engine, "ace-core") == "missing");
}
} // namespace

TEST_CASE("A models folder that cannot be written fails the download with an error the plugin explains",
          "[engine][models]")
{
    // Plan P10.2: a read-only models folder. POSIX permissions; they do not hold for root, where there is nothing to
    // test.
    ScopedTestStorage storage;
    const TemporaryFolder place;
    const auto locked = place.path().getChildFile("locked");
    REQUIRE(locked.createDirectory());
    const auto models = locked.getChildFile("models");
    storage.setVariable("SIDEMAN_MODELS_DIR", models.getFullPathName().toStdString());
    namespace fs = std::filesystem;
    const fs::path lockedPath(locked.getFullPathName().toStdString());
    fs::permissions(lockedPath, fs::perms::owner_read | fs::perms::owner_exec, fs::perm_options::replace);
    if (models.createDirectory())
    {
        fs::permissions(lockedPath, fs::perms::owner_all, fs::perm_options::replace);
        SKIP("folder permissions do not apply to this user");
    }
    const auto locations = sideman::StorageLocations::resolve(sideman::processEnvironment());
    REQUIRE(locations.ok());
    const EngineGuard guard{locations.value()};
    const auto engine = connected(locations.value());

    // The folder cannot be made.
    expectDownloadFails(engine, "models_folder_unwritable");

    // The folder is there but read-only: nothing can be written into it.
    fs::permissions(lockedPath, fs::perms::owner_all, fs::perm_options::replace);
    REQUIRE(models.createDirectory());
    const fs::path modelsPath(models.getFullPathName().toStdString());
    fs::permissions(modelsPath, fs::perms::owner_read | fs::perms::owner_exec, fs::perm_options::replace);
    expectDownloadFails(engine, "write_failed");
    fs::permissions(modelsPath, fs::perms::owner_all, fs::perm_options::replace);
}
#endif
