#include "app/InstanceLock.h"
#include "app/Log.h"
#include "app/SessionToken.h"
#include "common/DiscoveryFile.h"
#include "http/Auth.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

using namespace sideman::engine;

TEST_CASE("Bearer tokens are taken only from the Bearer scheme", "[auth]")
{
    CHECK(bearerToken("Bearer abc") == "abc");
    CHECK_FALSE(bearerToken("bearer abc").has_value());
    CHECK_FALSE(bearerToken("Basic abc").has_value());
    CHECK_FALSE(bearerToken("Bearer ").has_value());
    CHECK_FALSE(bearerToken("Bearer a b").has_value());
    CHECK_FALSE(bearerToken("").has_value());
}

TEST_CASE("Token comparison needs equal length and content", "[auth]")
{
    CHECK(tokensEqual("abcdef", "abcdef"));
    CHECK_FALSE(tokensEqual("abcdef", "abcdeg"));
    CHECK_FALSE(tokensEqual("abcdef", "abcde"));
    CHECK_FALSE(tokensEqual("abcdef", ""));
}

TEST_CASE("Session tokens are 256-bit, well formed and unique", "[token]")
{
    std::set<std::string> seen;
    for (int index = 0; index < 200; ++index)
    {
        const auto token = generateSessionToken();
        REQUIRE(token.ok());
        CHECK(sideman::isWellFormedToken(token.value()));
        seen.insert(token.value());
    }
    CHECK(seen.size() == 200);
}

TEST_CASE("The log rotates by size and keeps a fixed number of files", "[log]")
{
    const sideman::test::TemporaryFolder folder;
    const auto logs = folder.path().getChildFile("logs");
    constexpr std::int64_t limit = 300;
    constexpr int kept = 3;

    Log log(logs, limit, kept);
    REQUIRE(log.open().ok());
    for (int index = 0; index < 100; ++index)
        log.info("line " + std::to_string(index));

    CHECK(logs.getChildFile("engine.log").existsAsFile());
    CHECK(logs.getChildFile("engine.1.log").existsAsFile());
    CHECK(logs.getChildFile("engine.2.log").existsAsFile());
    CHECK(logs.getNumberOfChildFiles(juce::File::findFiles) == kept);
    for (const auto& file : logs.findChildFiles(juce::File::findFiles, false))
        CHECK(file.getSize() <= limit);
    CHECK(logs.getChildFile("engine.log").loadFileAsString().contains("INFO line 99"));
}

TEST_CASE("Reopening the log appends, and an oversized log is rotated first", "[log]")
{
    const sideman::test::TemporaryFolder folder;
    const auto logs = folder.path().getChildFile("logs");
    {
        Log log(logs, 1000, 2);
        REQUIRE(log.open().ok());
        log.warning("first run");
    }
    {
        Log log(logs, 1000, 2);
        REQUIRE(log.open().ok());
        log.error("second run");
    }
    const auto content = logs.getChildFile("engine.log").loadFileAsString();
    CHECK(content.contains("WARN first run"));
    CHECK(content.contains("ERROR second run"));

    {
        Log log(logs, 10, 2);
        REQUIRE(log.open().ok());
    }
    CHECK(logs.getChildFile("engine.1.log").loadFileAsString() == content);
}

TEST_CASE("Only one holder of the instance lock at a time", "[lock]")
{
    const sideman::test::TemporaryFolder folder;
    const auto file = folder.path().getChildFile("engine").getChildFile("engine-p1.lock");
    {
        const auto first = InstanceLock::acquire(file);
        REQUIRE(first.ok());
        const auto second = InstanceLock::acquire(file);
        REQUIRE_FALSE(second.ok());
        CHECK(second.error().code == "already_running");
    }
    CHECK(InstanceLock::acquire(file).ok());
}
