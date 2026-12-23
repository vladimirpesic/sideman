// T2 test of a take's notes in the plugin (task P8.7, plan §8.10, UX_SPEC §6.12): the plugin's own Session and
// SidemanCore with the real engine (no model files needed): a restored take's notes are written out automatically,
// read back, exported as a MIDI file and a MusicXML score, saved with the project; a take that cannot be transcribed
// reports the failure once and keeps its audio.

#include "Session.h"
#include "SidemanCore.h"
#include "TakePlayer.h"
#include "common/EngineLauncher.h"
#include "common/HostContext.h"
#include "common/StorageLocations.h"
#include "reaper/ReaperBridge.h"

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
