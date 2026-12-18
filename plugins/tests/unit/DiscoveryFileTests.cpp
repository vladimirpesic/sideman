#include "common/DiscoveryFile.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace
{
sideman::EngineDiscovery sampleDiscovery()
{
    return {.pid = 4242,
            .port = 51234,
            .token = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
            .version = "1.2.3-rc.1",
            .protocol = 1,
            .startedAt = "2026-12-18T10:00:00.000Z"};
}

void requireSame(const sideman::EngineDiscovery& a, const sideman::EngineDiscovery& b)
{
    CHECK(a.pid == b.pid);
    CHECK(a.port == b.port);
    CHECK(a.token == b.token);
    CHECK(a.version == b.version);
    CHECK(a.protocol == b.protocol);
    CHECK(a.startedAt == b.startedAt);
}
} // namespace

TEST_CASE("Discovery JSON round-trips", "[discovery]")
{
    const auto parsed = sideman::discoveryFromJson(sideman::toJson(sampleDiscovery()));
    REQUIRE(parsed.ok());
    requireSame(parsed.value(), sampleDiscovery());
}

TEST_CASE("Discovery files are written atomically for the owner only", "[discovery]")
{
    const sideman::test::TemporaryFolder folder;
    const auto file = folder.path().getChildFile("engine").getChildFile("engine-p1.json");

    REQUIRE(sideman::writeDiscoveryFile(file, sampleDiscovery()).ok());
    auto second = sampleDiscovery();
    second.port = 40000;
    second.token = std::string(64, 'a');
    REQUIRE(sideman::writeDiscoveryFile(file, second).ok());

    const auto read = sideman::readDiscoveryFile(file);
    REQUIRE(read.ok());
    requireSame(read.value(), second);
    CHECK(file.getParentDirectory().getNumberOfChildFiles(juce::File::findFilesAndDirectories) == 1);

#if !defined(_WIN32)
    struct stat status{};
    REQUIRE(::stat(file.getFullPathName().toRawUTF8(), &status) == 0);
    CHECK((status.st_mode & 0777U) == 0600U);
#endif
}

TEST_CASE("A missing discovery file means no engine is running", "[discovery]")
{
    const sideman::test::TemporaryFolder folder;
    const auto read = sideman::readDiscoveryFile(folder.path().getChildFile("engine-p1.json"));
    REQUIRE_FALSE(read.ok());
    CHECK(read.error().code == "engine_not_running");
}

TEST_CASE("Invalid discovery content is rejected", "[discovery]")
{
    const auto valid = sideman::toJson(sampleDiscovery());
    for (
        const auto* text : {
            R"({"port":51234,"token":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","version":"1","protocol":1,"started_at":"x"})",
            R"({"pid":0,"port":51234,"token":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","version":"1","protocol":1,"started_at":"x"})",
            R"({"pid":1,"port":70000,"token":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","version":"1","protocol":1,"started_at":"x"})",
            R"({"pid":1,"port":51234,"token":"0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef","version":"1","protocol":1,"started_at":"x"})",
            R"({"pid":1,"port":51234,"token":"abc","version":"1","protocol":1,"started_at":"x"})",
            R"({"pid":1,"port":51234,"token":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","version":"","protocol":1,"started_at":"x"})",
            R"({"pid":1,"port":51234,"token":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","version":"1","protocol":0,"started_at":"x"})",
            R"({"pid":1,"port":51234,"token":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","version":"1","protocol":1})",
            R"([1,2,3])",
            "not json",
        })
    {
        const auto parsed = sideman::discoveryFromJson(text);
        REQUIRE_FALSE(parsed.ok());
        CHECK(parsed.error().code == "invalid_discovery");
    }
    CHECK(sideman::discoveryFromJson(valid).ok());
}

TEST_CASE("Tokens are 64 lower-case hexadecimal digits", "[discovery]")
{
    CHECK(sideman::isWellFormedToken(std::string(64, 'f')));
    CHECK_FALSE(sideman::isWellFormedToken(std::string(63, 'f')));
    CHECK_FALSE(sideman::isWellFormedToken(std::string(65, 'f')));
    CHECK_FALSE(sideman::isWellFormedToken(std::string(64, 'g')));
    CHECK_FALSE(sideman::isWellFormedToken(std::string(64, 'F')));
}
