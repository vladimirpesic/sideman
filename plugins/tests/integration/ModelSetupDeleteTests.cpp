// T2 test of deleting a sound engine component from Settings (task P7.7, UX_SPEC §6.13): the plugin's ModelSetup and
// SidemanCore with the real engine remove a component's files and report the space freed.

#include "ModelSetup.h"
#include "SidemanCore.h"
#include "common/EngineLauncher.h"
#include "common/StorageLocations.h"

#include "TestStorage.h"

#include <sideman/Product.h>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <string>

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
    const sideman::EngineLauncher launcher(juce::File(SIDEMAN_TEST_ENGINE_PATH), storage.locations(),
                                           sideman::product::engineProtocol);
    if (const auto connection = launcher.discover(); connection.ok())
        CHECK(connection.value().client.shutdown().ok());
}
