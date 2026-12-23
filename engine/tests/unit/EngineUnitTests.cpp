#include "app/Backends.h"
#include "app/InstanceLock.h"
#include "app/Log.h"
#include "app/SessionToken.h"
#include "app/StandardErrorCapture.h"
#include "common/DiscoveryFile.h"
#include "http/Auth.h"
#include "system/Hardware.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <ggml-backend.h>

#include <algorithm>
#include <chrono>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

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

TEST_CASE("Compute library messages reach the engine log only while routed", "[log]")
{
    const sideman::test::TemporaryFolder folder;
    const auto logs = folder.path().getChildFile("logs");
    Log log(logs);
    REQUIRE(log.open().ok());
    const auto missing = folder.path().getChildFile("no-such-backend.so").getFullPathName();
    {
        const ComputeLibraryLogRoute route(log);
        CHECK(ggml_backend_load(missing.toRawUTF8()) == nullptr);
    }
    const auto logFile = logs.getChildFile("engine.log");
    const auto routed = logFile.loadFileAsString();
    CHECK(routed.contains("ERROR compute: "));
    CHECK(routed.contains("no-such-backend.so"));

    CHECK(ggml_backend_load(missing.toRawUTF8()) == nullptr); // ggml's default logger again
    CHECK(logFile.loadFileAsString() == routed);
}

namespace
{
// The folder the engine is built in, where ggml's backend modules are when they are loaded at run time.
juce::File engineDirectory()
{
    return {SIDEMAN_TEST_ENGINE_DIRECTORY};
}
} // namespace

TEST_CASE("Compute backends load in the background and are logged", "[backends]")
{
    const sideman::test::TemporaryFolder folder;
    const auto logs = folder.path().getChildFile("logs");
    Log log(logs);
    REQUIRE(log.open().ok());
    std::optional<std::vector<std::string>> names;
    {
        const ComputeLibraryLogRoute route(log);
        const ComputeBackendLoader loader(engineDirectory(), log);
        // Loading can take many seconds: ggml's Metal backend compiles its shaders when it registers.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(2);
        names = loader.names();
        while (!names.has_value() && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            names = loader.names();
        }
    }
    REQUIRE(names.has_value());
    const auto loaded = names.value_or(std::vector<std::string>{});
    CHECK(std::ranges::find(loaded, "CPU") != loaded.end());
#if defined(SIDEMAN_TEST_EXPECT_METAL)
    CHECK(std::ranges::find(loaded, "MTL") != loaded.end()); // ggml's name for Metal, always present on Apple Silicon
#endif
#if defined(SIDEMAN_TEST_VULKAN_MODULE)
    CHECK(engineDirectory().getChildFile(SIDEMAN_TEST_VULKAN_MODULE).existsAsFile());
#endif
    CHECK(logs.getChildFile("engine.log").loadFileAsString().contains("Compute backends: "));
}

TEST_CASE("A choice's compute device is found by the name models are loaded onto", "[backends]")
{
    const auto loaded = loadComputeBackends(engineDirectory());
    REQUIRE(std::ranges::find(loaded, "CPU") != loaded.end());
    CHECK(computeDeviceName("").value() == "CPU");
    // Every graphics device the probe reports is found by its id (none on most CI runners).
    for (const auto& gpu : probeHardware().gpus)
    {
        INFO(gpu.id);
        const auto name = computeDeviceName(gpu.id);
        REQUIRE(name.ok());
        CHECK(name.value() == gpu.name);
    }
    CHECK(computeDeviceName("no-such-graphics-device").error().code == "device_missing");
}

TEST_CASE("Standard error goes to the log while it is captured, without descriptions", "[backends]")
{
    const sideman::test::TemporaryFolder folder;
    const auto logs = folder.path().getChildFile("logs");
    Log log(logs);
    REQUIRE(log.open().ok());
    {
        const StandardErrorCapture capture(log);
        REQUIRE(capture.active());
        CHECK(std::fputs("[DiT] Step 1/8 t=1.000\r\n", stderr) >= 0);
        CHECK(std::fputs("[Understand-Result] caption: a secret description\n", stderr) >= 0);
        CHECK(std::fputs("partial line without an end", stderr) >= 0);
    }
    const auto written = logs.getChildFile("engine.log").loadFileAsString();
    CHECK(written.contains("compute: [DiT] Step 1/8 t=1.000\n"));
    CHECK(written.contains("compute: [Understand-Result] caption: (not logged)"));
    CHECK_FALSE(written.contains("secret"));
    CHECK(written.contains("compute: partial line without an end"));
    CHECK(StandardErrorCapture::redacted("no description here") == "no description here");
}

TEST_CASE("The compute backend loader finishes loading before it is destroyed", "[backends]")
{
    const sideman::test::TemporaryFolder folder;
    const auto logs = folder.path().getChildFile("logs");
    Log log(logs);
    REQUIRE(log.open().ok());
    {
        const ComputeLibraryLogRoute route(log);
        const ComputeBackendLoader loader(engineDirectory(), log);
    }
    CHECK(logs.getChildFile("engine.log").loadFileAsString().contains("Compute backends: "));
}

#if !defined(_WIN32)
TEST_CASE("The instance lock reports an error for a folder it cannot write", "[lock]")
{
    if (::geteuid() == 0)
        SKIP("folder permissions do not apply to the root user");
    const sideman::test::TemporaryFolder folder;
    const auto engineFolder = folder.path().getChildFile("engine");
    REQUIRE(engineFolder.createDirectory().wasOk());
    REQUIRE(::chmod(engineFolder.getFullPathName().toRawUTF8(), S_IRUSR | S_IXUSR) == 0);
    const auto lock = InstanceLock::acquire(engineFolder.getChildFile("engine-p1.lock"));
    const bool restored = ::chmod(engineFolder.getFullPathName().toRawUTF8(), S_IRWXU) == 0;
    REQUIRE(restored);
    REQUIRE_FALSE(lock.ok());
    CHECK(lock.error().code == "io_error");
}
#endif
