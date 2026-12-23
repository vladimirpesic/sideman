// T1 tests of the sound engine's files as the plugin reads them (task P7.1, plan §8.6–§8.7): GET /v1/system and
// GET /v1/models in the engine's shapes (engine/src/http/schemas/system.json, models.json).

#include "ModelSetup.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

namespace
{
constexpr const char* systemReport = R"({
  "hardware": {"os": "linux", "architecture": "x86_64", "cpu": {"name": "Ryzen"}, "memory_total_bytes": 8589934592,
               "gpus": []},
  "selection": {
    "device": {"kind": "gpu", "id": "vk0", "name": "Radeon RX 7600", "memory_total_bytes": 8589934592},
    "sets": {"core": "ace-core", "arranger": "ace-lm-0.6B", "performer": "ace-dit-base-Q4_K_M",
             "sketch_performer": "ace-dit-turbo-Q4_K_M"},
    "default_quality": "draft", "low_memory": true, "max_song_s": 60, "memory_budget_bytes": 4000000000,
    "reason": "8 GB of memory", "notice": null
  }
})";

std::string models(const std::string& coreStatus, const std::string& job)
{
    const auto set = [&](const std::string& id, const std::string& name, const std::string& status, long long size,
                         long long onDisk, const std::string& jobId)
    {
        return R"({"id": ")" + id + R"(", "display_name": ")" + name + R"(", "status": ")" + status
               + R"(", "size_bytes": )" + std::to_string(size) + R"(, "on_disk_bytes": )" + std::to_string(onDisk)
               + R"(, "licence": "MIT", "used_by": ["audio.generate"], "download_job_id": )"
               + (jobId.empty() ? std::string("null") : "\"" + jobId + "\"") + "}";
    };
    return R"({"folder": "/home/user/.local/share/Sideman/models", "total_on_disk_bytes": 0, "free_bytes": 50000000000,
               "sets": [)"
           + set("ace-core", "Core", coreStatus, 1'000'000'000, coreStatus == "ready" ? 1'000'000'000 : 400'000'000,
                 job)
           + "," + set("ace-lm-0.6B", "Arranger", "ready", 700'000'000, 700'000'000, "") + ","
           + set("ace-lm-1.7B", "Arranger", "missing", 1'900'000'000, 0, "") + ","
           + set("ace-dit-base-Q4_K_M", "Performer", "missing", 1'500'000'000, 0, job) + ","
           + set("ace-dit-turbo-Q4_K_M", "Sketch performer", "missing", 1'500'000'000, 0, "") + "]}";
}
} // namespace

TEST_CASE("The plugin reads which of this computer's components are missing and how much is left to download",
          "[modelsetup]")
{
    const auto report =
        sideman::ModelSetup::parse(systemReport, models("downloading", "0b7c0a4e-2f5b-4d55-9d3e-6f1e3c2a9b10"));
    REQUIRE(report.ok());
    const auto& value = report.value();
    CHECK(value.onGraphicsCard);
    CHECK(value.deviceName == "Radeon RX 7600");
    CHECK(value.defaultQuality == "draft");
    CHECK(value.lowMemory);
    CHECK(value.memoryBytes == 8589934592);
    CHECK(value.folder == "/home/user/.local/share/Sideman/models");
    CHECK(value.freeBytes == 50'000'000'000);
    REQUIRE(value.needed.size() == 3);
    CHECK(value.needed[0].name == "Core");
    CHECK(value.needed[1].id == "ace-lm-0.6B"); // the chosen arranger, not the other one
    CHECK(value.needed[2].name == "Performer");
    REQUIRE(value.sketch.has_value());
    CHECK(value.sketch.value_or(sideman::ModelSetup::Component{}).name == "Sketch performer");
    CHECK_FALSE(value.ready());
    CHECK(value.neededBytes() == 3'200'000'000);
    CHECK(value.missingBytes() == 600'000'000 + 1'500'000'000); // the rest of Core, and the Performer
    CHECK(value.downloadJob() == "0b7c0a4e-2f5b-4d55-9d3e-6f1e3c2a9b10");
    CHECK(value.partlyDownloaded()); // Core has 400 MB on disk
}

TEST_CASE("The components are ready when Core, Arranger and Performer are; the sketch performer comes later",
          "[modelsetup]")
{
    auto ready = models("ready", "");
    // Only the chosen performer needs to be ready.
    const std::string missingPerformer =
        R"("id": "ace-dit-base-Q4_K_M", "display_name": "Performer", "status": "missing")";
    const std::string readyPerformer = R"("id": "ace-dit-base-Q4_K_M", "display_name": "Performer", "status": "ready")";
    ready.replace(ready.find(missingPerformer), missingPerformer.size(), readyPerformer);
    const auto report = sideman::ModelSetup::parse(systemReport, ready);
    REQUIRE(report.ok());
    CHECK(report.value().ready());
    CHECK_FALSE(report.value().partlyDownloaded());
    REQUIRE(report.value().sketch.has_value());
    sideman::ModelSetup::Component absent; // fails the check below if the sketch performer were not reported
    absent.status = "ready";
    CHECK_FALSE(report.value().sketch.value_or(absent).ready());
    CHECK_FALSE(report.value().downloadJob().has_value());
}

TEST_CASE("A report without the chosen components, or that is not JSON, is refused", "[modelsetup]")
{
    CHECK_FALSE(sideman::ModelSetup::parse(systemReport, R"({"folder": "x", "free_bytes": 1, "sets": []})").ok());
    CHECK_FALSE(sideman::ModelSetup::parse("not json", models("ready", "")).ok());
}
