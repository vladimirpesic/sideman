// T2 test of the cache's size limit (task P2.4, plan §8.9): the real engine cleans the cache when it starts, removing
// the least recently used entries down to the limit set in settings.json, and never touches kept takes or exports.

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>

using namespace sideman::test;

namespace
{
constexpr std::int64_t mib = std::int64_t{1} << 20;

// An entry holding one file of `bytes` (sparse where the file system allows it), last used `hours` ago.
void entry(const juce::File& folder, std::int64_t bytes, int hours)
{
    REQUIRE(folder.createDirectory());
    const auto file = folder.getChildFile("data.wav");
    REQUIRE(file.create().wasOk());
    std::filesystem::resize_file(file.getFullPathName().toStdString(), static_cast<std::uintmax_t>(bytes));
    const auto when = juce::Time::getCurrentTime() - juce::RelativeTime::hours(hours);
    REQUIRE(file.setLastModificationTime(when));
    REQUIRE(folder.setLastModificationTime(when));
}
} // namespace

TEST_CASE("The engine keeps the cache within its limit and never touches kept takes or exports", "[engine][storage]")
{
    const ScopedTestStorage storage;
    const auto& locations = storage.locations();
    const auto settings = locations.appData.getChildFile("settings.json");
    REQUIRE(settings.getParentDirectory().createDirectory());
    REQUIRE(
        settings.replaceWithText(R"({"version":1,"device":"auto","gpu_id":null,"memory_budget_gb":null,)"
                                 R"("default_quality":null,"cache_limit_gb":1,"timeouts":{"idle_shutdown_s":600}})"));

    const auto oldest = locations.cache.getChildFile("inputs/oldest");
    const auto older = locations.cache.getChildFile("results/older");
    const auto recent = locations.cache.getChildFile("analysis/recent");
    entry(oldest, 600 * mib, 72);
    entry(older, 600 * mib, 48);
    entry(recent, 100 * mib, 1);
    const auto keptTake = locations.keptTakesDirectory().getChildFile("project");
    const auto exported = locations.exportsDirectory().getChildFile("song");
    entry(keptTake, 600 * mib, 500);
    entry(exported, 600 * mib, 500);

    const EngineGuard guard{locations};
    const auto connection = makeLauncher(locations).connect(neverStop);
    REQUIRE(connection.ok());

    CHECK_FALSE(oldest.exists()); // 1.3 GB in the cache: the least recently used entry goes
    CHECK(older.exists());        // 0.7 GB remain, within the 1 GB limit
    CHECK(recent.exists());
    CHECK(keptTake.getChildFile("data.wav").existsAsFile());
    CHECK(exported.getChildFile("data.wav").existsAsFile());
    CHECK(locations.logsDirectory()
              .getChildFile("engine.log")
              .loadFileAsString()
              .contains("Cache cleanup: removed 1 entry (" + juce::String(600 * mib) + " bytes)"));
}
