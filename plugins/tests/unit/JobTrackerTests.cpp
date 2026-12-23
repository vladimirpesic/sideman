// T1 tests of the job tracker and the job calls of the engine client (task P6.3, plan §8.3): back-off between
// connection attempts, job status parsing, jobs that wait while the engine cannot be started, and cancelling a job
// that never reached the engine. The engine-stopped path runs against the real engine in the T2 recovery test.

#include "common/EngineClient.h"
#include "common/EngineLauncher.h"
#include "common/JobTracker.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>

using namespace sideman;
using namespace std::chrono_literals;

TEST_CASE("Connecting backs off from half a second, doubling up to eight", "[jobs]")
{
    CHECK(JobTracker::backOff(0) == 0ms);
    CHECK(JobTracker::backOff(1) == 500ms);
    CHECK(JobTracker::backOff(2) == 1000ms);
    CHECK(JobTracker::backOff(3) == 2000ms);
    CHECK(JobTracker::backOff(5) == 8000ms);
    CHECK(JobTracker::backOff(40) == 8000ms);
}

TEST_CASE("A job status is read with its progress, results and error", "[jobs]")
{
    const auto running = jobStatusFromJson(
        R"({"job_id":"5a1f0c2e-3b4d-4e6f-8a9b-0c1d2e3f4a5b","type":"audio.analyze","state":"running","version":4,)"
        R"("progress":{"phase":"key","step":1,"total":2},"eta_s":3.5,"partial_result":{"key":{"keyscale":"A major"}},)"
        R"("result":null,"error":null})");
    REQUIRE(running.ok());
    CHECK(running.value().state == JobStatus::State::running);
    CHECK_FALSE(running.value().ended());
    CHECK(running.value().version == 4);
    CHECK(running.value().phase == "key");
    CHECK(running.value().total == 2);
    CHECK(running.value().etaSeconds == 3.5);
    CHECK(running.value().partialResult == R"({"key":{"keyscale":"A major"}})");
    CHECK_FALSE(running.value().result.has_value());
    const auto failed = jobStatusFromJson(
        R"({"job_id":"5a1f0c2e-3b4d-4e6f-8a9b-0c1d2e3f4a5b","type":"audio.generate","state":"failed","version":9,)"
        R"("progress":{"phase":null,"step":0,"total":0},"eta_s":null,"partial_result":null,"result":null,)"
        R"("error":{"code":"model_missing","message":"The model files are not downloaded."}})");
    REQUIRE(failed.ok());
    CHECK(failed.value().ended());
    CHECK(failed.value().error.value_or(Error{}).code == "model_missing");
    CHECK(jobStatusFromJson(R"({"job_id":"x","state":"sleeping","version":1})").error().code == "invalid_response");
    CHECK(jobStatusFromJson("[]").error().code == "invalid_response");
}

TEST_CASE("Jobs wait while the engine cannot be started, and connecting backs off", "[jobs]")
{
    const test::ScopedTestStorage storage;
    // A real launcher whose engine is missing: connecting fails as it does when the package is broken.
    const EngineLauncher launcher(storage.locations().appData.getChildFile("missing/sideman-engine"),
                                  storage.locations(), 1);
    int attempts = 0;
    JobTracker tracker(
        [&]() -> Result<EngineClient>
        {
            ++attempts;
            auto connection = launcher.connect([] { return false; });
            if (!connection.ok())
                return connection.error();
            return connection.value().client;
        });
    const bool idle = !tracker.busy() && !tracker.poll(0ms);
    CHECK(idle);
    CHECK(attempts == 0); // nothing to do: no connection attempt
    const auto id = tracker.submit("audio.analyze", R"({"song_path":"song.wav"})");
    CHECK(tracker.busy());
    const bool firstPoll = tracker.poll(0ms);
    const bool secondPoll = tracker.poll(0ms); // within the back-off: no new attempt
    CHECK_FALSE((firstPoll || secondPoll));
    CHECK(attempts == 1);
    const auto waiting = tracker.job(id).value_or(TrackedJob{});
    CHECK(waiting.status.state == JobStatus::State::queued);
    CHECK(waiting.attempts == 0);
}

TEST_CASE("A job cancelled before the engine had it ends at once, and can be retried or forgotten", "[jobs]")
{
    JobTracker tracker([]() -> Result<EngineClient> { return makeError("engine_missing", "No engine here."); });
    const auto id = tracker.submit("audio.analyze", R"({"song_path":"song.wav"})");
    tracker.cancel(id);
    CHECK(tracker.job(id).value_or(TrackedJob{}).status.state == JobStatus::State::cancelled);
    CHECK_FALSE(tracker.busy());
    tracker.retry(id); // submitted anew
    CHECK(tracker.busy());
    tracker.cancel(id);
    tracker.forget(id);
    CHECK_FALSE(tracker.job(id).has_value());
    CHECK(tracker.jobs().empty());
}
