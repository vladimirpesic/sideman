#include "common/StorageLocations.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>

namespace
{
sideman::EnvironmentLookup environment(std::map<std::string, std::string> variables)
{
    return [variables = std::move(variables)](std::string_view name) -> std::optional<std::string>
    {
        const auto found = variables.find(std::string(name));
        if (found == variables.end())
            return std::nullopt;
        return found->second;
    };
}

juce::String path(const juce::File& file)
{
    return file.getFullPathName();
}
} // namespace

TEST_CASE("Engine files live in the app data folder", "[storage]")
{
#if defined(_WIN32)
    const auto locations =
        sideman::StorageLocations::resolve(environment({{"LOCALAPPDATA", "C:\\Users\\a\\AppData\\Local"}}));
#else
    const auto locations = sideman::StorageLocations::resolve(environment({{"HOME", "/home/a"}}));
#endif
    REQUIRE(locations.ok());
    const auto& storage = locations.value();
    CHECK(storage.discoveryFile(1) == storage.appData.getChildFile("engine").getChildFile("engine-p1.json"));
    CHECK(storage.lockFile(7) == storage.appData.getChildFile("engine").getChildFile("engine-p7.lock"));
    CHECK(storage.logsDirectory() == storage.appData.getChildFile("logs"));
}

#if defined(__linux__)
TEST_CASE("Linux folders follow the XDG base directories", "[storage]")
{
    SECTION("defaults below HOME")
    {
        const auto locations = sideman::StorageLocations::resolve(environment({{"HOME", "/home/a"}}));
        REQUIRE(locations.ok());
        CHECK(path(locations.value().appData) == "/home/a/.local/share/sideman");
        CHECK(path(locations.value().models) == "/home/a/.local/share/sideman/models");
        CHECK(path(locations.value().cache) == "/home/a/.cache/sideman");
    }
    SECTION("absolute XDG variables win")
    {
        const auto locations = sideman::StorageLocations::resolve(
            environment({{"HOME", "/home/a"}, {"XDG_DATA_HOME", "/data"}, {"XDG_CACHE_HOME", "/caches"}}));
        REQUIRE(locations.ok());
        CHECK(path(locations.value().appData) == "/data/sideman");
        CHECK(path(locations.value().models) == "/data/sideman/models");
        CHECK(path(locations.value().cache) == "/caches/sideman");
    }
    SECTION("relative or empty XDG variables are ignored")
    {
        const auto locations = sideman::StorageLocations::resolve(
            environment({{"HOME", "/home/a"}, {"XDG_DATA_HOME", "relative/data"}, {"XDG_CACHE_HOME", ""}}));
        REQUIRE(locations.ok());
        CHECK(path(locations.value().appData) == "/home/a/.local/share/sideman");
        CHECK(path(locations.value().cache) == "/home/a/.cache/sideman");
    }
    SECTION("without HOME both XDG variables are needed")
    {
        CHECK_FALSE(sideman::StorageLocations::resolve(environment({{"XDG_DATA_HOME", "/data"}})).ok());
        const auto locations = sideman::StorageLocations::resolve(
            environment({{"XDG_DATA_HOME", "/data"}, {"XDG_CACHE_HOME", "/caches"}}));
        REQUIRE(locations.ok());
        CHECK(path(locations.value().cache) == "/caches/sideman");
    }
    SECTION("no usable home folder")
    {
        const auto locations = sideman::StorageLocations::resolve(environment({{"HOME", "relative"}}));
        REQUIRE_FALSE(locations.ok());
        CHECK(locations.error().code == "no_home_directory");
    }
}
#elif defined(__APPLE__)
TEST_CASE("macOS folders are below the user's Library", "[storage]")
{
    const auto locations = sideman::StorageLocations::resolve(environment({{"HOME", "/Users/a"}}));
    REQUIRE(locations.ok());
    CHECK(path(locations.value().appData) == "/Users/a/Library/Application Support/Sideman");
    CHECK(path(locations.value().models) == "/Users/a/Library/Application Support/Sideman/Models");
    CHECK(path(locations.value().cache) == "/Users/a/Library/Caches/Sideman");
    CHECK_FALSE(sideman::StorageLocations::resolve(environment({})).ok());
}
#elif defined(_WIN32)
TEST_CASE("Windows folders are below LOCALAPPDATA", "[storage]")
{
    const auto locations =
        sideman::StorageLocations::resolve(environment({{"LOCALAPPDATA", "C:\\Users\\a\\AppData\\Local"}}));
    REQUIRE(locations.ok());
    CHECK(path(locations.value().appData) == "C:\\Users\\a\\AppData\\Local\\Sideman");
    CHECK(path(locations.value().models) == "C:\\Users\\a\\AppData\\Local\\Sideman\\Models");
    CHECK(path(locations.value().cache) == "C:\\Users\\a\\AppData\\Local\\Sideman\\Cache");
    CHECK_FALSE(sideman::StorageLocations::resolve(environment({})).ok());
}
#endif

TEST_CASE("SIDEMAN_MODELS_DIR overrides the models folder", "[storage]")
{
#if defined(_WIN32)
    const std::map<std::string, std::string> base{{"LOCALAPPDATA", "C:\\Users\\a\\AppData\\Local"}};
    const std::string modelsOverride = "D:\\models";
#else
    const std::map<std::string, std::string> base{{"HOME", "/home/a"}};
    const std::string modelsOverride = "/mnt/models";
#endif
    SECTION("absolute path")
    {
        auto variables = base;
        variables["SIDEMAN_MODELS_DIR"] = modelsOverride;
        const auto locations = sideman::StorageLocations::resolve(environment(variables));
        REQUIRE(locations.ok());
        CHECK(path(locations.value().models) == juce::String(modelsOverride));
    }
    SECTION("relative path is an error")
    {
        auto variables = base;
        variables["SIDEMAN_MODELS_DIR"] = "models";
        const auto locations = sideman::StorageLocations::resolve(environment(variables));
        REQUIRE_FALSE(locations.ok());
        CHECK(locations.error().code == "invalid_models_dir");
    }
    SECTION("empty value is ignored")
    {
        auto variables = base;
        variables["SIDEMAN_MODELS_DIR"] = "";
        const auto locations = sideman::StorageLocations::resolve(environment(variables));
        REQUIRE(locations.ok());
        CHECK(locations.value().models.getParentDirectory() == locations.value().appData);
    }
}
