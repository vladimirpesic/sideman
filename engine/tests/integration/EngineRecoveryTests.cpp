// T2 test of crash recovery (task P6.3, plan §8.3 item 6): a plugin's job tracker follows a job on the real engine; the
// engine is killed in the middle of the job; the job fails with "engine_stopped", the tracker starts the engine again
// once, and retrying the job succeeds on the new engine.

#include "audio/WavFile.h"
#include "common/EngineLauncher.h"
#include "common/JobTracker.h"
#include "common/StorageLocations.h"

#include "EngineTestSupport.h"
#include "TestStorage.h"

#include <sideman/Product.h>

#include <catch2/catch_test_macros.hpp>

#include <chrono>

using namespace sideman::test;
using namespace std::chrono_literals;

namespace
{
// A kept take three minutes long (a fixture stem repeated), so that fitting it to a new tempo takes long enough to be
// interrupted.
juce::File longKeptTake(const sideman::StorageLocations& locations)
{
    auto stem = sideman::engine::readWav(
        juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/stems/drums.wav"));
    REQUIRE(stem.ok());
    auto take = stem.value();
    while (take.seconds() < 180.0)
        take.samples.insert(take.samples.end(), stem.value().samples.begin(), stem.value().samples.end());
    const auto file = locations.keptTakesDirectory().getChildFile("project-1/long-take.wav");
    REQUIRE(file.getParentDirectory().createDirectory());
    REQUIRE(sideman::engine::writeWavFloat(file, take).ok());
    return file;
}

bool pollUntil(sideman::JobTracker& tracker, const std::string& id, sideman::JobStatus::State state,
               std::chrono::seconds timeout)
{
    return waitFor(
        [&]
        {
            static_cast<void>(tracker.poll(200ms));
            const auto job = tracker.job(id);
            return job.has_value() && job->status.state == state;
        },
        timeout);
}
} // namespace

TEST_CASE("A job whose engine stops fails, the engine starts again, and the retry succeeds", "[engine][recovery]")
{
    const ScopedTestStorage storage;
    const EngineGuard guard{storage.locations()};
    const auto discoveryFile = storage.locations().discoveryFile(sideman::product::engineProtocol);
    juce::ChildProcess engineProcess; // started here, so that the test can kill it
    REQUIRE(engineProcess.start(engineExecutable().getFullPathName(), 0));
    REQUIRE(waitFor([&] { return discoveryFile.existsAsFile(); }, 20s));

    const auto take = longKeptTake(storage.locations());
    const auto launcher = makeLauncher(storage.locations());
    int connections = 0;
    sideman::JobTracker tracker(
        [&]() -> sideman::Result<sideman::EngineClient>
        {
            ++connections;
            auto connection = launcher.connect(neverStop);
            if (!connection.ok())
                return connection.error();
            return connection.value().client;
        });
    const auto params = R"({"take_path":")" + take.getFullPathName().replace("\\", "\\\\").toStdString()
                        + R"(","from_bpm":100,"to_bpm":104})";
    const auto id = tracker.submit("audio.fit_tempo", params);
    REQUIRE(pollUntil(tracker, id, sideman::JobStatus::State::running, 60s));
    const auto first = launcher.discover();
    REQUIRE(first.ok());
    const auto firstPid = first.value().health.pid;

    REQUIRE(engineProcess.kill());
    REQUIRE(engineProcess.waitForProcessToFinish(10000));
    REQUIRE(pollUntil(tracker, id, sideman::JobStatus::State::failed, 60s));
    const auto failed = tracker.job(id).value_or(sideman::TrackedJob{});
    CHECK(failed.status.error.value_or(sideman::Error{}).code == "engine_stopped");
    CHECK(failed.attempts == 1);
    // Started again once, by the tracker.
    CHECK(connections == 2);
    const auto second = launcher.discover();
    REQUIRE(second.ok());
    CHECK(second.value().health.pid != firstPid);

    tracker.retry(id);
    REQUIRE(pollUntil(tracker, id, sideman::JobStatus::State::succeeded, 10min));
    const auto done = tracker.job(id).value_or(sideman::TrackedJob{});
    CHECK(done.attempts == 2);
    REQUIRE(done.status.result.has_value());
    CHECK(done.status.result.value_or("").find("long-take") != std::string::npos);
}
