// T2 tests of the sound engine's components as the plugin's ModelSetup and SidemanCore see them with the real engine:
// deleting a component from Settings removes its files and reports the space freed (task P7.7, UX_SPEC §6.13); an
// engine stopped during the download leaves it paused where it stopped, and Resume continues it (plan P10.2).

#include "ModelSetup.h"
#include "SidemanCore.h"
#include "common/DiscoveryFile.h"
#include "common/EngineLauncher.h"
#include "common/StorageLocations.h"

#include "TestStorage.h"

#include <sideman/Product.h>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

#if !defined(_WIN32)
#include <csignal>
#endif

namespace
{
using namespace std::chrono_literals;

bool runUntil(const std::function<bool()>& done, std::chrono::steady_clock::duration timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!done())
    {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
    }
    return true;
}

// Deletes a component through ModelSetup and waits for the answer.
sideman::Result<std::int64_t> deleted(sideman::ModelSetup& setup, const std::string& id)
{
    sideman::Result<std::int64_t> answer = sideman::makeError("pending", "no answer yet");
    bool answered = false;
    setup.deleteComponent(id,
                          [&](const sideman::Result<std::int64_t>& result)
                          {
                              answer = result;
                              answered = true;
                          });
    REQUIRE(runUntil([&] { return answered; }, 1min));
    return answer;
}

void stopEngine(const sideman::StorageLocations& locations)
{
    const sideman::EngineLauncher launcher(juce::File(SIDEMAN_TEST_ENGINE_PATH), locations,
                                           sideman::product::engineProtocol);
    if (const auto connection = launcher.discover(); connection.ok())
        CHECK(connection.value().client.shutdown().ok());
}
} // namespace

TEST_CASE("Deleting a component removes its files and reports the space freed", "[setup][models]")
{
    const sideman::test::ScopedTestStorage storage;
    const juce::ScopedJuceInitialiser_GUI juce;
    // A partial download of the arranger's file.
    REQUIRE(storage.locations().models.createDirectory());
    const auto part = storage.locations().models.getChildFile("acestep-5Hz-lm-0.6B-Q8_0.gguf.part");
    REQUIRE(part.replaceWithData(std::string(2048, 'x').data(), 2048));
    {
        sideman::SidemanCore core(juce::File(SIDEMAN_TEST_ENGINE_PATH), storage.locations());
        sideman::ModelSetup setup(core);
        // The engine routes answer once the engine is connected, as when the window is open.
        core.setEngineWatched(true);
        REQUIRE(runUntil([&] { return core.engineStatus().state == sideman::SidemanCore::EngineState::ready; }, 1min));
        const auto freed = deleted(setup, "ace-lm-0.6B");
        INFO((freed.ok() ? std::string() : freed.error().code));
        REQUIRE(freed.ok());
        CHECK(freed.value() == 2048);
        CHECK_FALSE(part.exists());
        const auto unknown = deleted(setup, "no-such-set");
        REQUIRE_FALSE(unknown.ok());
        CHECK(unknown.error().code == "unknown_set");
    }
    stopEngine(storage.locations());
}

#if !defined(_WIN32)
namespace
{
// Ends the test's engine however the test ends, so a failure leaves no engine downloading. Only an engine that
// answers with its token is ended.
class EngineGuard
{
public:
    explicit EngineGuard(sideman::StorageLocations storage)
        : locations(std::move(storage))
    {
    }

    ~EngineGuard()
    {
        const sideman::EngineLauncher launcher(juce::File(SIDEMAN_TEST_ENGINE_PATH), locations,
                                               sideman::product::engineProtocol);
        if (const auto connection = launcher.discover(); connection.ok())
            ::kill(static_cast<pid_t>(connection.value().discovery.pid), SIGKILL);
    }

    EngineGuard(const EngineGuard&) = delete;
    EngineGuard& operator=(const EngineGuard&) = delete;
    EngineGuard(EngineGuard&&) = delete;
    EngineGuard& operator=(EngineGuard&&) = delete;

private:
    sideman::StorageLocations locations;
};

// Whether the setup shows the download running with more than `bytes` received.
bool downloadingPast(const sideman::ModelSetup& setup, std::int64_t bytes)
{
    return setup.state() == sideman::ModelSetup::State::downloading && setup.progress().done > bytes;
}

void killEngine(const sideman::StorageLocations& locations)
{
    const auto engine = sideman::readDiscoveryFile(locations.discoveryFile(sideman::product::engineProtocol));
    REQUIRE(engine.ok());
    REQUIRE(::kill(static_cast<pid_t>(engine.value().pid), SIGKILL) == 0);
}
} // namespace

TEST_CASE("When the engine stops during a download, the download waits where it stopped and Resume continues it",
          "[setup][models]")
{
    // Plan P10.2: the engine killed during a download, as the window sees it (UX_SPEC §5.2 Paused). The partial file
    // stays, a new engine reports the download paused at that point, and Resume continues it instead of starting
    // again.
    const sideman::test::ScopedTestStorage storage;
    const juce::ScopedJuceInitialiser_GUI juce;
    const EngineGuard guard(storage.locations());
    {
        sideman::SidemanCore core(juce::File(SIDEMAN_TEST_ENGINE_PATH), storage.locations());
        sideman::ModelSetup setup(core);
        core.setEngineWatched(true);
        const bool missing = runUntil([&] { return setup.state() == sideman::ModelSetup::State::missing; }, 2min);
        INFO("setup state " << static_cast<int>(setup.state()) << ", engine state "
                            << static_cast<int>(core.engineStatus().state));
        REQUIRE(missing);
        setup.downloadComponent("ace-core");
        constexpr std::int64_t enough = std::int64_t{8} << 20;
        REQUIRE(runUntil([&] { return downloadingPast(setup, enough); }, 10min));

        killEngine(storage.locations());
        REQUIRE(runUntil([&] { return setup.state() == sideman::ModelSetup::State::paused; }, 2min));
        const auto stoppedAt = setup.progress().done;
        CHECK(stoppedAt >= enough);
        CHECK(setup.progress().total > stoppedAt);
        CHECK(setup.error().empty()); // nothing to fix: the download only waits

        setup.resume();
        CHECK(runUntil([&] { return downloadingPast(setup, stoppedAt + (std::int64_t{1} << 20)); }, 5min));
    }
    stopEngine(storage.locations());
}
#endif
