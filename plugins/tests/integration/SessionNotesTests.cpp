// T2 test of a take's notes in the plugin (task P8.7, plan §8.10, UX_SPEC §6.12): the plugin's own Session and
// SidemanCore with the real engine (no model files needed): a restored take's notes are written out automatically,
// read back, exported as a MIDI file and a MusicXML score, saved with the project; a take that cannot be transcribed
// reports the failure once and keeps its audio.

#include "Session.h"
#include "SidemanCore.h"
#include "TakePlayer.h"
#include "common/DiscoveryFile.h"
#include "common/EngineLauncher.h"
#include "common/HostContext.h"
#include "common/StorageLocations.h"
#include "reaper/ReaperBridge.h"

#include "TestStorage.h"

#include <sideman/Product.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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

struct Instance
{
    explicit Instance(const sideman::StorageLocations& locations)
        : core(juce::File(SIDEMAN_TEST_ENGINE_PATH), locations)
        , session(
              core, reaper, host, player, recorder, locations, [] { return 48'000.0; }, [] { return true; },
              [this](const sideman::SessionState& state) { saved = state; })
    {
        sideman::HostPosition position;
        position.bpm = 144.0;
        position.signature = sideman::TimeSignature{.numerator = 4, .denominator = 4};
        host.publish(position);
    }

    sideman::SidemanCore core;
    sideman::ReaperBridge reaper{[] { return juce::MessageManager::getInstance()->isThisTheMessageThread(); }};
    sideman::HostContext host;
    sideman::TakePlayer player;
    sideman::SongRecorder recorder;
    sideman::SessionState saved;
    sideman::Session session;
};

sideman::TakeInfo takeAt(const juce::File& file, const std::string& id, const std::string& instrument)
{
    return {.id = id,
            .file = file.getFullPathName().toStdString(),
            .sha256 = {},
            .startSeconds = 0.0,
            .startQuarterNotes = 0.0,
            .lengthSeconds = 20.0,
            .instrument = instrument,
            .captionUsed = "warm upright bass, walking",
            .seed = 7,
            .quality = "draft",
            .bpm = 144.0,
            .timeSignature = "4/4",
            .keyscale = "A major",
            .created = "2026-12-23T22:00:00Z",
            .notes = {}};
}

void stopEngine(const sideman::StorageLocations& locations)
{
    const sideman::EngineLauncher launcher(juce::File(SIDEMAN_TEST_ENGINE_PATH), locations,
                                           sideman::product::engineProtocol);
    if (const auto connection = launcher.discover(); connection.ok())
        CHECK(connection.value().client.shutdown().ok());
}
} // namespace

TEST_CASE("A take's notes are written out, exported as MIDI and a score, and kept with the project", "[session][notes]")
{
    const sideman::test::ScopedTestStorage storage;
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto results = storage.locations().cache.getChildFile("results/earlier-job");
    REQUIRE(results.createDirectory());
    const auto take = results.getChildFile("take1.wav");
    REQUIRE(juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/stems/bass.wav").copyFileTo(take));
    const auto broken = results.getChildFile("take2.wav");
    REQUIRE(broken.replaceWithText("not audio"));
    const auto drums = results.getChildFile("take3.wav");
    REQUIRE(
        juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/stems/drums.wav").copyFileTo(drums));
    {
        Instance instance(storage.locations());
        auto& session = instance.session;
        // A project saved before notes existed: its pitched takes are written out when it opens.
        session.restore({.projectId = "notes-project",
                         .songJson = std::nullopt,
                         .takes = {takeAt(take, "bass-take", "bass"), takeAt(broken, "broken-take", "guitar"),
                                   takeAt(drums, "drums-take", "drums")},
                         .activeTakeId = std::string("bass-take"),
                         .embedTakes = false,
                         .embedded = {}});
        CHECK(session.notesState("drums-take") == sideman::Session::NotesState::unavailable);
        REQUIRE(runUntil(
            [&]
            {
                return session.notesState("bass-take") != sideman::Session::NotesState::writing
                       && session.notesState("broken-take") != sideman::Session::NotesState::writing;
            },
            3min));
        REQUIRE(session.notesState("bass-take") == sideman::Session::NotesState::ready);
        CHECK(take.withFileExtension("notes.json").existsAsFile());

        const auto notes = session.notes("bass-take");
        REQUIRE(notes.ok());
        CHECK(notes.value().header.partName == "Upright bass");
        CHECK(notes.value().header.keySource == "request");
        CHECK(notes.value().stats.noteCount > 50);

        // The drag's MIDI file, in the exports folder under the take's name.
        const auto midi = session.exportMidi("bass-take");
        REQUIRE(midi.ok());
        CHECK(midi.value().getParentDirectory() == session.exportsFolder());
        CHECK(midi.value().getFileName() == "Sideman Bass 144bpm A major take1.mid");
        juce::FileInputStream stream(midi.value());
        juce::MidiFile file;
        REQUIRE(file.readFrom(stream));
        CHECK(file.getNumTracks() == 2);
        CHECK(file.getTrack(1)->getNumEvents() > 100);

        REQUIRE(session.exportsFolder().createDirectory());
        const auto scoreFile = session.exportsFolder().getChildFile("score.musicxml");
        REQUIRE(session.exportScore("bass-take", scoreFile).ok());
        const auto score = scoreFile.loadFileAsString();
        CHECK(score.contains("<score-partwise version=\"4.0\">"));
        CHECK(score.contains("<part-name>Upright bass</part-name>"));

        // The take that cannot be transcribed: failed, reported once, its file left alone.
        CHECK(session.notesState("broken-take") == sideman::Session::NotesState::failed);
        const auto failure = session.takeNotesFailure();
        CHECK(failure == std::optional<std::string>("broken-take"));
        CHECK_FALSE(session.takeNotesFailure().has_value());
        CHECK(broken.loadFileAsString() == "not audio");

        // The project keeps each take's notes state.
        REQUIRE(instance.saved.takes.size() == 3);
        CHECK(instance.saved.takes[0].notes == "ready");
        CHECK(instance.saved.takes[1].notes == "failed");
        CHECK(instance.saved.takes[2].notes.empty());
    }
    stopEngine(storage.locations());
}

TEST_CASE("Sixteen instances share one engine and every take's notes are written out", "[session][notes]")
{
    // Plan P10.2: sixteen plugin instances, one engine; the light worker takes their transcriptions in turn.
    constexpr int instances = 16;
    const sideman::test::ScopedTestStorage storage;
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto source = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/funk_01/stems/bass.wav");
    std::vector<std::unique_ptr<Instance>> all;
    for (int i = 0; i < instances; ++i)
    {
        const auto take = storage.locations().cache.getChildFile("results/job-" + juce::String(i) + "/take1.wav");
        REQUIRE(take.getParentDirectory().createDirectory());
        REQUIRE(source.copyFileTo(take));
        auto& instance = *all.emplace_back(std::make_unique<Instance>(storage.locations()));
        instance.session.restore({.projectId = "project-" + std::to_string(i),
                                  .songJson = std::nullopt,
                                  .takes = {takeAt(take, "take-" + std::to_string(i), "bass")},
                                  .activeTakeId = std::nullopt,
                                  .embedTakes = false,
                                  .embedded = {}});
    }
    const auto allWritten = [&all]
    {
        return std::ranges::all_of(all,
                                   [](const std::unique_ptr<Instance>& instance)
                                   {
                                       const auto& takes = instance->session.takes();
                                       return !takes.empty()
                                              && instance->session.notesState(takes.front().id)
                                                     != sideman::Session::NotesState::writing;
                                   });
    };
    REQUIRE(runUntil(allWritten, 10min));
    for (const auto& instance : all)
        CHECK(instance->session.notesState(instance->session.takes().front().id)
              == sideman::Session::NotesState::ready);
    all.clear();
    stopEngine(storage.locations());
}

#if !defined(_WIN32)
namespace
{
// Three minutes of a sine at 22 050 Hz, long enough to be stopped while its notes are written out.
void writeLongTake(const juce::File& take)
{
    REQUIRE(take.getParentDirectory().createDirectory());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(take);
    auto writer = wav.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(22'050).withNumChannels(1).withBitsPerSample(16));
    REQUIRE(writer != nullptr);
    juce::AudioBuffer<float> line(1, 22'050 * 180);
    for (int i = 0; i < line.getNumSamples(); ++i)
        line.setSample(0, i, 0.3f * std::sin(static_cast<float>(i) * 0.05f));
    REQUIRE(writer->writeFromAudioSampleBuffer(line, 0, line.getNumSamples()));
}

// Waits until the engine runs the instance's transcription, then kills the engine.
void killEngineWhileTranscribing(Instance& instance, const sideman::StorageLocations& locations)
{
    const auto transcribing = [&instance]
    {
        const auto jobs = instance.core.jobs().jobs();
        return std::ranges::any_of(jobs,
                                   [](const sideman::TrackedJob& job)
                                   {
                                       return job.type == "audio.transcribe" && job.engineJobId
                                              && job.status.state == sideman::JobStatus::State::running;
                                   });
    };
    REQUIRE(runUntil(transcribing, 1min));
    const auto engine = sideman::readDiscoveryFile(locations.discoveryFile(sideman::product::engineProtocol));
    REQUIRE(engine.ok());
    REQUIRE(::kill(static_cast<pid_t>(engine.value().pid), SIGKILL) == 0);
}

// The engine id of the instance's running transcription, once it runs.
std::string runningTranscription(Instance& instance)
{
    std::string engineJob;
    const auto running = [&instance, &engineJob]
    {
        for (const auto& job : instance.core.jobs().jobs())
        {
            if (job.type == "audio.transcribe" && job.engineJobId
                && job.status.state == sideman::JobStatus::State::running)
                engineJob = *job.engineJobId;
        }
        return !engineJob.empty();
    };
    REQUIRE(runUntil(running, 1min));
    return engineJob;
}
} // namespace

TEST_CASE("When the plugin is removed while notes are written out, the engine stops that work", "[session][notes]")
{
    // Plan P10.2: a plugin removed during a job. The engine, shared with other instances, does not go on working for
    // an instance that is gone.
    const sideman::test::ScopedTestStorage storage;
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto take = storage.locations().cache.getChildFile("results/removed/take1.wav");
    writeLongTake(take);
    std::string engineJob;
    {
        auto instance = std::make_unique<Instance>(storage.locations());
        instance->session.restore({.projectId = "removed",
                                   .songJson = std::nullopt,
                                   .takes = {takeAt(take, "long-take", "bass")},
                                   .activeTakeId = std::nullopt,
                                   .embedTakes = false,
                                   .embedded = {}});
        engineJob = runningTranscription(*instance);
        instance.reset(); // the host removes the plugin
    }
    const sideman::EngineLauncher launcher(juce::File(SIDEMAN_TEST_ENGINE_PATH), storage.locations(),
                                           sideman::product::engineProtocol);
    const auto connection = launcher.discover();
    REQUIRE(connection.ok());
    const auto cancelled = [&connection, &engineJob]
    {
        const auto status = connection.value().client.jobStatus(engineJob);
        return status.ok() && status.value().state == sideman::JobStatus::State::cancelled;
    };
    CHECK(runUntil(cancelled, 30s));
    stopEngine(storage.locations());
}

TEST_CASE("When the engine stops while notes are written out, the take reports it and writes them out again",

          "[session][notes]")
{
    // Plan P10.2: the engine killed during a transcription. The take's audio is untouched, the failure shows once,
    // and Write out notes again starts a new engine.
    const sideman::test::ScopedTestStorage storage;
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto take = storage.locations().cache.getChildFile("results/long-job/take1.wav");
    writeLongTake(take);
    const auto before = take.getSize();
    {
        Instance instance(storage.locations());
        auto& session = instance.session;
        // Not the active take, so its audio is not loaded for playback first.
        session.restore({.projectId = "engine-stops",
                         .songJson = std::nullopt,
                         .takes = {takeAt(take, "long-take", "bass")},
                         .activeTakeId = std::nullopt,
                         .embedTakes = false,
                         .embedded = {}});
        REQUIRE(session.notesState("long-take") == sideman::Session::NotesState::writing);
        killEngineWhileTranscribing(instance, storage.locations());
        const auto written = [&session]
        {
            return session.notesState("long-take") != sideman::Session::NotesState::writing;
        };
        REQUIRE(runUntil(written, 2min));
        CHECK(session.notesState("long-take") == sideman::Session::NotesState::failed);
        CHECK(session.takeNotesFailure() == std::optional<std::string>("long-take"));
        CHECK(take.getSize() == before);

        // The whole 180 s take is transcribed again: minutes under the thread sanitizer on a shared runner.
        session.writeNotes("long-take");
        REQUIRE(runUntil(written, 10min));
        CHECK(session.notesState("long-take") == sideman::Session::NotesState::ready);
    }
    stopEngine(storage.locations());
}
#endif
