// T1 tests of the hardware probe's data, the tier choice of plan §8.7, the settings and the timings store (task
// P2.2). Recorded snapshots of real machines live in engine/tests/data/probes/ (sideman-engine --probe on the owner's
// machine and on every CI runner); each has its expected choice below.

#include "common/Json.h"
#include "http/Schemas.h"
#include "jobs/AudioJobs.h"
#include "system/Hardware.h"
#include "system/Settings.h"
#include "system/Tiers.h"
#include "system/Timings.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <juce_core/juce_core.h>

#include <algorithm>
#include <map>
#include <optional>
#include <string>

using namespace sideman;
using namespace sideman::engine;

namespace
{
constexpr std::uint64_t gib = std::uint64_t{1} << 30U;

struct Expected
{
    TierChoice::DeviceKind device;
    std::string arranger;
    std::string performer;
    std::string quality;
    bool lowMemory;
};

// The choice each recorded machine must get with default settings.
const std::map<std::string, Expected>& expectedChoices()
{
    static const Expected processorBetween12And24{.device = TierChoice::DeviceKind::cpu,
                                                  .arranger = "ace-lm-0.6B",
                                                  .performer = "ace-dit-base-Q4_K_M",
                                                  .quality = "draft",
                                                  .lowMemory = false};
    static const std::map<std::string, Expected> expected{
        // 31 GiB, a GTX 1050 with 2 GiB (too small) and an integrated UHD 630 (never chosen automatically).
        {"owner-ubuntu-26.04-i7-8700.json",
         {.device = TierChoice::DeviceKind::cpu,
          .arranger = "ace-lm-0.6B",
          .performer = "ace-dit-base-Q8_0",
          .quality = "good",
          .lowMemory = false}},
        // CI runners: 14 to 16 GiB and no graphics card, so the processor row for 12 to 24 GB.
        {"ci-macos-15-intel.json", processorBetween12And24},
        {"ci-ubuntu-24.04.json", processorBetween12And24},
        {"ci-ubuntu-26.04.json", processorBetween12And24},
        {"ci-windows-2025.json", processorBetween12And24},
        // A virtual M1 with 7 GiB shared with Metal (4.7 GiB usable): below the 6 GB graphics row and below
        // the processor row for 12 GB, so the smallest sets with the song limit.
        {"ci-macos-26.json",
         {.device = TierChoice::DeviceKind::cpu,
          .arranger = "ace-lm-0.6B",
          .performer = "ace-dit-base-Q4_K_M",
          .quality = "draft",
          .lowMemory = true}},
    };
    return expected;
}

json::Document parse(std::string_view text)
{
    auto document = json::Document::parse(text);
    REQUIRE(document.ok());
    return std::move(document).value();
}

bool validAgainst(std::string_view schemaName, std::string_view text)
{
    const auto schema = embeddedSchema(schemaName);
    REQUIRE(schema.ok());
    const auto document = parse(text);
    const auto problem = schema.value()->validate(document.root());
    INFO(text);
    INFO((problem ? problem->path + ": " + problem->problem : std::string()));
    return !problem.has_value();
}

HardwareSnapshot computer(std::uint64_t memory, std::vector<GpuInfo> gpus = {})
{
    return HardwareSnapshot{.os = "Linux",
                            .architecture = "x86_64",
                            .cpuName = "Test CPU",
                            .logicalCores = 8,
                            .physicalCores = 4,
                            .cpuFeatures = {"AVX2"},
                            .memoryTotalBytes = memory,
                            .gpus = std::move(gpus)};
}

GpuInfo gpu(const std::string& id, GpuInfo::Kind kind, std::uint64_t total, std::uint64_t free, bool unified = false)
{
    return GpuInfo{.id = id,
                   .name = "Vulkan0",
                   .description = "Card " + id,
                   .backend = unified ? "MTL" : "Vulkan",
                   .kind = kind,
                   .unifiedMemory = unified,
                   .memoryTotalBytes = total,
                   .memoryFreeBytes = free};
}

EngineSettings settingsFrom(std::string_view text)
{
    const auto document = parse(text);
    auto settings = EngineSettings::fromJson(document.root());
    REQUIRE(settings.ok());
    return std::move(settings).value();
}

// Within a millionth of the expected value; stored times go through JSON as decimal text.
bool near(std::optional<double> actual, double expected)
{
    return actual.has_value() && std::abs(*actual - expected) <= 1e-6 * std::max(1.0, std::abs(expected));
}

void checkInvalidSettings(const char* text)
{
    INFO(text);
    const auto document = parse(text);
    CHECK(EngineSettings::fromJson(document.root()).error().code == "invalid_settings");
}

constexpr const char* gpuSettings =
    R"({"version":1,"device":"gpu","gpu_id":"igpu","memory_budget_gb":null,"default_quality":null,)"
    R"("cache_limit_gb":8,"timeouts":{"idle_shutdown_s":600}})";

// Reads a recorded snapshot: valid against hardware.json, and nothing is lost when it is written again.
HardwareSnapshot recordedSnapshot(const std::string& text)
{
    CHECK(validAgainst("hardware.json", text));
    const auto snapshot = hardwareFromJson(text);
    REQUIRE(snapshot.ok());
    CHECK(parse(toJson(snapshot.value())).root().equals(parse(text).root()));
    for (const auto& gpu : snapshot.value().gpus)
    {
        if (gpu.backend == "MTL") // Metal: unified memory exactly on Apple Silicon
            CHECK(gpu.unifiedMemory == (snapshot.value().architecture == "arm64"));
    }
    return snapshot.value();
}

void checkChoice(const TierChoice& choice, const Expected& expected)
{
    CHECK(choice.device == expected.device);
    CHECK(choice.arranger == expected.arranger);
    CHECK(choice.performer == expected.performer);
    CHECK(choice.defaultQuality == expected.quality);
    CHECK(choice.lowMemory == expected.lowMemory);
}
} // namespace

TEST_CASE("Recorded probes of real machines are valid and get their expected choice", "[system]")
{
    const juce::File folder(SIDEMAN_TEST_DATA_DIRECTORY "/probes");
    const auto files = folder.findChildFiles(juce::File::findFiles, false, "*.json");
    REQUIRE_FALSE(files.isEmpty());
    for (const auto& file : files)
    {
        const std::string name = file.getFileName().toStdString();
        INFO(name);
        const auto text = file.loadFileAsString().toStdString();
        const auto expected = expectedChoices().find(name);
        REQUIRE(expected != expectedChoices().end()); // every recorded machine needs its expected choice
        const auto choice = chooseTier(recordedSnapshot(text), EngineSettings{});
        checkChoice(choice, expected->second);
        CHECK(validAgainst("system.json", R"({"hardware":)" + text + R"(,"selection":)" + choice.toJson() + "}"));
    }
}

TEST_CASE("Without a usable graphics card the processor's memory decides", "[system]")
{
    const auto large = chooseTier(computer(32 * gib), EngineSettings{});
    CHECK(large.device == TierChoice::DeviceKind::cpu);
    CHECK(large.arranger == "ace-lm-0.6B");
    CHECK(large.performer == "ace-dit-base-Q8_0");
    CHECK(large.sketchPerformer == "ace-dit-turbo-Q8_0");
    CHECK(large.defaultQuality == "good");
    CHECK_FALSE(large.lowMemory);
    CHECK(large.maxSongSeconds == 240);
    CHECK(large.memoryBudgetBytes == 24 * gib); // three quarters of 32 GiB, below 32 − 4
    CHECK(large.timingsKey() == "cpu:Test CPU");

    const auto medium = chooseTier(computer(16 * gib), EngineSettings{});
    CHECK(medium.performer == "ace-dit-base-Q4_K_M");
    CHECK(medium.sketchPerformer == "ace-dit-turbo-Q4_K_M");
    CHECK(medium.defaultQuality == "draft");
    CHECK_FALSE(medium.lowMemory);
    CHECK(medium.memoryBudgetBytes == 12 * gib);

    const auto small = chooseTier(computer(8 * gib), EngineSettings{});
    CHECK(small.performer == "ace-dit-base-Q4_K_M");
    CHECK(small.defaultQuality == "draft");
    CHECK(small.lowMemory);
    CHECK(small.maxSongSeconds == 60);
    CHECK(small.memoryBudgetBytes == 4 * gib);                                           // 8 − 4 GiB
    CHECK(chooseTier(computer(4 * gib), EngineSettings{}).memoryBudgetBytes == 2 * gib); // never below 2 GiB
}

TEST_CASE("Rows count memory as sold: reported sizes a little below the row still belong to it", "[system]")
{
    constexpr std::uint64_t mib = std::uint64_t{1} << 20U;
    // A 24 GB computer reports about 23.4 GiB, a 12 GB laptop about 11.6 GiB.
    CHECK(chooseTier(computer((23 * gib) + (400 * mib)), EngineSettings{}).performer == "ace-dit-base-Q8_0");
    CHECK(chooseTier(computer(21 * gib), EngineSettings{}).performer == "ace-dit-base-Q8_0");
    CHECK(chooseTier(computer(20 * gib), EngineSettings{}).performer == "ace-dit-base-Q4_K_M");
    CHECK_FALSE(chooseTier(computer((11 * gib) + (600 * mib)), EngineSettings{}).lowMemory);
    CHECK_FALSE(chooseTier(computer((10 * gib) + (512 * mib)), EngineSettings{}).lowMemory);
    CHECK(chooseTier(computer(10 * gib), EngineSettings{}).lowMemory);

    // A 12 GB card reporting a little less still gets the large sets; an 11 GB card does not.
    const auto twelve = gpu("c12", GpuInfo::Kind::discrete, (12 * gib) - (300 * mib), 10 * gib);
    CHECK(chooseTier(computer(16 * gib, {twelve}), EngineSettings{}).arranger == "ace-lm-1.7B");
    const auto eleven = gpu("c11", GpuInfo::Kind::discrete, 11 * gib, 10 * gib);
    const auto onEleven = chooseTier(computer(16 * gib, {eleven}), EngineSettings{});
    CHECK(onEleven.device == TierChoice::DeviceKind::gpu);
    CHECK(onEleven.arranger == "ace-lm-0.6B");
    // A 6 GB card reporting 5.8 GiB is still a 6 GB card.
    const auto six = gpu("c6", GpuInfo::Kind::discrete, (5 * gib) + (800 * mib), 5 * gib);
    CHECK(chooseTier(computer(16 * gib, {six}), EngineSettings{}).device == TierChoice::DeviceKind::gpu);
    const auto five = gpu("c5", GpuInfo::Kind::discrete, 5 * gib, 5 * gib);
    CHECK(chooseTier(computer(16 * gib, {five}), EngineSettings{}).device == TierChoice::DeviceKind::cpu);
}

TEST_CASE("Graphics cards are chosen by size, and integrated ones only when asked for", "[system]")
{
    const auto large =
        chooseTier(computer(16 * gib, {gpu("big", GpuInfo::Kind::discrete, 16 * gib, 15 * gib)}), EngineSettings{});
    CHECK(large.device == TierChoice::DeviceKind::gpu);
    CHECK(large.gpuId == "big");
    CHECK(large.deviceName == "Card big");
    CHECK(large.arranger == "ace-lm-1.7B");
    CHECK(large.performer == "ace-dit-base-Q8_0");
    CHECK(large.defaultQuality == "best");
    CHECK_FALSE(large.lowMemory);
    CHECK(large.memoryBudgetBytes == 16 * gib / 10 * 9);
    CHECK(large.timingsKey() == "gpu:big");

    // A 12 GiB card with the display's share in use still runs the large sets.
    CHECK(chooseTier(computer(16 * gib, {gpu("c12", GpuInfo::Kind::discrete, 12 * gib, 11 * gib)}), EngineSettings{})
              .arranger
          == "ace-lm-1.7B");
    // Too little free memory for the large sets: the medium row.
    const auto busy =
        chooseTier(computer(16 * gib, {gpu("busy", GpuInfo::Kind::discrete, 12 * gib, 7 * gib)}), EngineSettings{});
    CHECK(busy.arranger == "ace-lm-0.6B");
    CHECK(busy.performer == "ace-dit-base-Q4_K_M");
    CHECK(busy.defaultQuality == "good");

    const auto medium =
        chooseTier(computer(16 * gib, {gpu("c8", GpuInfo::Kind::discrete, 8 * gib, 7 * gib)}), EngineSettings{});
    CHECK(medium.device == TierChoice::DeviceKind::gpu);
    CHECK(medium.performer == "ace-dit-base-Q4_K_M");

    // Below 6 GiB, or integrated: the processor.
    CHECK(
        chooseTier(computer(16 * gib, {gpu("c4", GpuInfo::Kind::discrete, 4 * gib, 4 * gib)}), EngineSettings{}).device
        == TierChoice::DeviceKind::cpu);
    CHECK(chooseTier(computer(32 * gib, {gpu("igpu", GpuInfo::Kind::integrated, 25 * gib, 13 * gib)}), EngineSettings{})
              .device
          == TierChoice::DeviceKind::cpu);

    // Several cards: the larger row first, then the most free memory.
    const auto best = chooseTier(computer(32 * gib, {gpu("a", GpuInfo::Kind::discrete, 8 * gib, 8 * gib),
                                                     gpu("b", GpuInfo::Kind::discrete, 16 * gib, 9 * gib),
                                                     gpu("c", GpuInfo::Kind::discrete, 16 * gib, 14 * gib)}),
                                 EngineSettings{});
    CHECK(best.gpuId == "c");
}

TEST_CASE("Apple Silicon counts its unified memory as graphics memory", "[system]")
{
    auto mac = computer(32 * gib, {gpu("mtl", GpuInfo::Kind::integrated, 21 * gib, 21 * gib, true)});
    mac.os = "macOS";
    mac.architecture = "arm64";
    const auto large = chooseTier(mac, EngineSettings{});
    CHECK(large.device == TierChoice::DeviceKind::gpu);
    CHECK(large.arranger == "ace-lm-1.7B");

    auto small = computer(8 * gib, {gpu("mtl", GpuInfo::Kind::integrated, 5 * gib, 5 * gib, true)});
    small.os = "macOS";
    small.architecture = "arm64";
    const auto onCpu = chooseTier(small, EngineSettings{});
    CHECK(onCpu.device == TierChoice::DeviceKind::cpu);
    CHECK(onCpu.lowMemory);
}

TEST_CASE("Settings choose the device, the default quality and the memory budget", "[system]")
{
    const auto hardware = computer(32 * gib, {gpu("big", GpuInfo::Kind::discrete, 16 * gib, 15 * gib),
                                              gpu("igpu", GpuInfo::Kind::integrated, 25 * gib, 13 * gib)});

    EngineSettings cpu;
    cpu.device = EngineSettings::Device::cpu;
    const auto onCpu = chooseTier(hardware, cpu);
    CHECK(onCpu.device == TierChoice::DeviceKind::cpu);
    CHECK(onCpu.reason.ends_with("(chosen in Settings)"));

    // An integrated card is used when chosen; with too little memory for the medium row it gets the small sets
    // and Draft.
    const auto integrated = chooseTier(computer(32 * gib, {gpu("igpu", GpuInfo::Kind::integrated, 4 * gib, 3 * gib)}),
                                       settingsFrom(gpuSettings));
    CHECK(integrated.device == TierChoice::DeviceKind::gpu);
    CHECK(integrated.gpuId == "igpu");
    CHECK(integrated.performer == "ace-dit-base-Q4_K_M");
    CHECK(integrated.defaultQuality == "draft");

    // A chosen card that is gone: the automatic choice, with a notice.
    const auto missing = chooseTier(computer(16 * gib), settingsFrom(gpuSettings));
    CHECK(missing.device == TierChoice::DeviceKind::cpu);
    REQUIRE(missing.notice.has_value());
    CHECK(missing.notice.value_or("").find("not present") != std::string::npos);

    EngineSettings tuned;
    tuned.defaultQuality = "draft";
    tuned.memoryBudgetGb = 6.0;
    const auto withBudget = chooseTier(hardware, tuned);
    CHECK(withBudget.defaultQuality == "draft");
    CHECK(withBudget.memoryBudgetBytes == 6 * gib);
    tuned.memoryBudgetGb = 64.0;
    CHECK(chooseTier(hardware, tuned).memoryBudgetBytes == 16 * gib); // at most the device's memory
}

TEST_CASE("Settings are checked against their schema and written as JSON", "[system]")
{
    const auto defaults = EngineSettings{}.toJson();
    CHECK(validAgainst("settings.json", defaults));
    const auto again = settingsFrom(defaults);
    CHECK(again.device == EngineSettings::Device::automatic);
    CHECK(again.idleShutdownSeconds == 600);
    CHECK(again.cacheLimitGb == 8.0);
    CHECK(again.cacheLimitBytes() == static_cast<std::int64_t>(8 * gib));
    CHECK(settingsFrom(gpuSettings).gpuId == "igpu");
    CHECK(settingsFrom(settingsFrom(gpuSettings).toJson()).toJson() == settingsFrom(gpuSettings).toJson());
    // Numbers count by value, whatever their notation.
    const auto decimal =
        settingsFrom(R"({"version":1.0,"device":"auto","gpu_id":null,"memory_budget_gb":4,)"
                     R"("default_quality":null,"cache_limit_gb":8,"timeouts":{"idle_shutdown_s":900.0}})");
    CHECK(decimal.idleShutdownSeconds == 900);
    CHECK(decimal.memoryBudgetGb == 4.0);

    for (
        const auto* invalid :
        {R"({"version":1,"device":"gpu","gpu_id":null,"memory_budget_gb":null,"default_quality":null,"cache_limit_gb":8,"timeouts":{"idle_shutdown_s":600}})",
         R"({"version":1,"device":"cpu","gpu_id":"x","memory_budget_gb":null,"default_quality":null,"cache_limit_gb":8,"timeouts":{"idle_shutdown_s":600}})",
         R"({"version":1,"device":"auto","gpu_id":null,"memory_budget_gb":1,"default_quality":null,"cache_limit_gb":8,"timeouts":{"idle_shutdown_s":600}})",
         R"({"version":1,"device":"auto","gpu_id":null,"memory_budget_gb":null,"default_quality":"great","cache_limit_gb":8,"timeouts":{"idle_shutdown_s":600}})",
         R"({"version":1,"device":"auto","gpu_id":null,"memory_budget_gb":null,"default_quality":null,"cache_limit_gb":8,"timeouts":{"idle_shutdown_s":10}})",
         R"({"version":2,"device":"auto","gpu_id":null,"memory_budget_gb":null,"default_quality":null,"cache_limit_gb":8,"timeouts":{"idle_shutdown_s":600}})",
         R"({"version":1,"device":"auto","gpu_id":null,"memory_budget_gb":null,"default_quality":null,"cache_limit_gb":0.5,"timeouts":{"idle_shutdown_s":600}})",
         R"({"version":1,"device":"auto","gpu_id":null,"memory_budget_gb":null,"default_quality":null,"timeouts":{"idle_shutdown_s":600}})"})
        checkInvalidSettings(invalid);
}

TEST_CASE("The settings file is created, replaced and read back; an invalid one is set aside", "[system]")
{
    const test::ScopedTestStorage storage;
    const auto file = storage.locations().appData.getChildFile("settings.json");
    SettingsStore store(file);
    CHECK(store.load().ok());
    CHECK(store.get().device == EngineSettings::Device::automatic);

    const auto saved = store.replace(parse(gpuSettings).root());
    REQUIRE(saved.ok());
    CHECK(file.existsAsFile());
    SettingsStore reread(file);
    CHECK(reread.load().ok());
    CHECK(reread.get().gpuId == "igpu");

    CHECK(store.replace(parse(R"({"device":"cpu"})").root()).error().code == "invalid_settings");
    CHECK(store.get().gpuId == "igpu"); // an invalid replacement changes nothing

    REQUIRE(file.replaceWithText("{not json"));
    SettingsStore broken(file);
    CHECK(broken.load().error().code == "invalid_settings");
    CHECK(broken.get().device == EngineSettings::Device::automatic);
    CHECK_FALSE(file.existsAsFile());
    CHECK(file.getSiblingFile("settings.json.invalid").existsAsFile());
}

TEST_CASE("Timings follow new measurements a third of the way and survive a restart", "[system]")
{
    const test::ScopedTestStorage storage;
    const auto file = storage.locations().appData.getChildFile("timings.json");
    TimingsStore store(file);
    CHECK(store.load().ok());
    CHECK_FALSE(store.estimate("cpu:Test CPU", "dit_step").has_value());

    REQUIRE(store.record("cpu:Test CPU", "dit_step", 3.0).ok());
    CHECK(near(store.estimate("cpu:Test CPU", "dit_step"), 3.0));
    REQUIRE(store.record("cpu:Test CPU", "dit_step", 6.0).ok());
    CHECK(near(store.estimate("cpu:Test CPU", "dit_step"), 4.0));
    REQUIRE(store.record("gpu:big", "lm_token", 0.02).ok());
    CHECK(store.record("gpu:big", "lm_token", -1.0).error().code == "invalid_measurement");
    CHECK_FALSE(store.estimate("gpu:big", "dit_step").has_value());

    CHECK(validAgainst("timings.json", file.loadFileAsString().toStdString()));
    TimingsStore reread(file);
    CHECK(reread.load().ok());
    CHECK(near(reread.estimate("cpu:Test CPU", "dit_step"), 4.0));
    CHECK(near(reread.estimate("gpu:big", "lm_token"), 0.02));

    REQUIRE(file.replaceWithText(R"({"version":1,"devices":{"cpu:x":{"dit_step":{"seconds":-2,"samples":1}}}})"));
    TimingsStore broken(file);
    CHECK(broken.load().error().code == "invalid_timings");
    CHECK_FALSE(broken.estimate("cpu:x", "dit_step").has_value());
    CHECK(file.getSiblingFile("timings.json.invalid").existsAsFile());
}

TEST_CASE("A take's expected time comes from the performer's and the decoder's measured timings", "[system]")
{
    const test::ScopedTestStorage storage;
    TimingsStore store(storage.locations().appData.getChildFile("timings.json"));
    REQUIRE(store.load().ok());
    TierChoice choice;
    choice.performer = "ace-dit-base-Q8_0";
    CHECK_FALSE(expectedTakeSeconds(store, choice, 30.0, 32).has_value()); // nothing measured yet
    // Seconds per step per second of take, and per decoder tile.
    REQUIRE(store.record(choice.timingsKey(), "performer_step:ace-dit-base-Q8_0", 0.01).ok());
    CHECK(near(expectedTakeSeconds(store, choice, 30.0, 32), 0.01 * 30.0 * 32));
    REQUIRE(store.record(choice.timingsKey(), "decoder_tile", 4.0).ok());
    CHECK(near(expectedTakeSeconds(store, choice, 30.0, 32), (0.01 * 30.0 * 32) + 4.0));
    // A 60 s take needs two decoder tiles (1500 latent frames).
    CHECK(near(expectedTakeSeconds(store, choice, 60.0, 20), (0.01 * 60.0 * 20) + 8.0));
}
