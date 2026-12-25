// T3 test of the plugin's session (tasks P7.2–P7.8, plan §10.2): the plugin's own Session, SidemanCore and TakePlayer
// with the real engine and the real model files, as a user goes through the window with the editor closed: a song file
// is analysed, a description becomes a take, the take plays with the song at the host's position, its notes are
// written out, it is exported, and a project saved with it opens again with the song and the take. The models come from
// SIDEMAN_TEST_MODELS_DIR or Sideman's models folder and must hold the sets the engine chooses for this computer.

#include "Session.h"
#include "SidemanCore.h"
#include "TakePlayer.h"
#include "common/DiscoveryFile.h"
#include "common/EngineLauncher.h"
#include "common/HostContext.h"
#include "common/Json.h"
#include "common/StorageLocations.h"
#include "reaper/ReaperBridge.h"

#include "TestStorage.h"

#include <sideman/Product.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#if !defined(_WIN32)
#include <csignal>
#endif

namespace
{
using namespace std::chrono_literals;

constexpr auto analysisTimeout = 5min;
constexpr auto generationTimeout = 15min;
constexpr double hostRate = 44'100.0; // not the takes' 48 kHz, so playback resamples
constexpr int blockFrames = 512;

// The developer's models and the engine's record of their checks (model-checks.json), read before the storage
// folders move. A test engine starts from the checks the developer's engine made of the same files instead of hashing
// several gigabytes before its first job; each entry names its file's path, size and date, so a changed file is
// checked again.
struct DeveloperModels
{
    juce::File folder;
    juce::File checks;
};

DeveloperModels developerModels()
{
    const auto locations = sideman::StorageLocations::resolve(sideman::processEnvironment());
    REQUIRE(locations.ok());
    const auto checks = locations.value().appData.getChildFile("model-checks.json");
    if (const auto configured = sideman::processEnvironment()("SIDEMAN_TEST_MODELS_DIR"))
        return {.folder = juce::File(juce::String(*configured)), .checks = checks};
    return {.folder = locations.value().models, .checks = checks};
}

void useDeveloperModels(sideman::test::ScopedTestStorage& storage, const DeveloperModels& models)
{
    storage.setVariable("SIDEMAN_MODELS_DIR", models.folder.getFullPathName().toStdString());
    if (!models.checks.existsAsFile())
        return;
    const auto target = storage.locations().appData.getChildFile("model-checks.json");
    REQUIRE(target.getParentDirectory().createDirectory());
    REQUIRE(models.checks.copyFileTo(target));
}

// Runs the message loop until `done` holds or `timeout` passes; true when it holds.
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

// The peak the player adds to one silent block starting at `seconds` while the host plays.
float playedPeak(sideman::TakePlayer& player, double seconds)
{
    juce::AudioBuffer<float> block(2, blockFrames);
    block.clear();
    player.render(block, 2, true, seconds, 1.0f);
    return block.getMagnitude(0, blockFrames);
}

// The plugin's objects for one instance, as SidemanProcessor wires them.
struct Instance
{
    explicit Instance(const sideman::StorageLocations& locations)
        : core(juce::File(SIDEMAN_TEST_ENGINE_PATH), locations)
        , session(
              core, reaper, host, player, recorder, locations, [] { return hostRate; }, [] { return true; },
              [this](const sideman::SessionState& state) { saved = state; })
    {
        // The host plays at the fixture's tempo and metre.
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

// Ends the test's engine however the test ends: after a failed REQUIRE it would otherwise go on working for minutes
// and slow every test after it. Only an engine that answers with its token is ended, never a process whose id a gone
// engine left behind.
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
        {
#if defined(_WIN32)
            static_cast<void>(connection.value().client.shutdown());
#else
            ::kill(static_cast<pid_t>(connection.value().discovery.pid), SIGKILL);
#endif
        }
    }

    EngineGuard(const EngineGuard&) = delete;
    EngineGuard& operator=(const EngineGuard&) = delete;
    EngineGuard(EngineGuard&&) = delete;
    EngineGuard& operator=(EngineGuard&&) = delete;

private:
    sideman::StorageLocations locations;
};

void stopEngine(const sideman::StorageLocations& locations)
{
    const sideman::EngineLauncher launcher(juce::File(SIDEMAN_TEST_ENGINE_PATH), locations,
                                           sideman::product::engineProtocol);
    if (const auto connection = launcher.discover(); connection.ok())
        CHECK(connection.value().client.shutdown().ok());
}
} // namespace

TEST_CASE("A song file becomes an analysed song, a description becomes a take that plays with the song, and the "
          "project keeps both",
          "[session][realmodel]")
{
    const auto models = developerModels(); // before the storage folders move
    sideman::test::ScopedTestStorage storage;
    useDeveloperModels(storage, models);
    const juce::ScopedJuceInitialiser_GUI juce;
    const EngineGuard engineGuard(storage.locations());
    const auto song = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/mix.wav");

    sideman::SessionState kept;
    {
        Instance instance(storage.locations());
        auto& session = instance.session;

        // Listen: the dropped file is analysed; the song card fills in.
        REQUIRE(session.useFile(song).ok());
        CHECK(session.song().state == sideman::Session::SongState::analysing);
        CHECK(session.song().bpm == 144.0);
        CHECK_FALSE(session.song().overview.empty());
        CHECK(session.generateBlocker() == "no_instrument"); // a new Sideman on an unnamed track
        REQUIRE(
            runUntil([&] { return session.song().state != sideman::Session::SongState::analysing; }, analysisTimeout));
        INFO(session.song().error);
        REQUIRE(session.song().state == sideman::Session::SongState::ready);
        CHECK_FALSE(session.song().analysisId.empty());
        CHECK_FALSE(session.song().caption.empty());
        CHECK(session.song().durationSeconds > 19.9);

        // Describe and Generate: one draft bass take.
        session.setInstrument("bass");
        CHECK(session.generateBlocker() == "no_description");
        session.setDescription("fingerstyle electric bass, warm round tone, simple root notes");
        session.setQuality("draft");
        session.setTakeCount(1);
        REQUIRE(session.generateBlocker().empty());
        REQUIRE(session.generate().ok());
        CHECK(session.generateBlocker() == "generating");
        REQUIRE(runUntil([&] { return session.generation().jobId.empty(); }, generationTimeout));
        INFO(session.generation().error);
        REQUIRE(session.generation().error.empty());

        // Takes: the new take is active and plays with the song, but not while the host is stopped.
        REQUIRE(session.takes().size() == 1);
        const auto& take = session.takes().front();
        CHECK(session.activeTake() == take.id);
        CHECK(take.instrument == "bass");
        CHECK(take.quality == "draft");
        CHECK(take.lengthSeconds > 19.0);
        CHECK(juce::File(juce::String(take.file)).existsAsFile());
        // The take is loaded for playback in the background.
        CHECK(runUntil([&] { return playedPeak(instance.player, 5.0) > 0.001f; }, 30s));
        juce::AudioBuffer<float> stopped(2, blockFrames);
        stopped.clear();
        instance.player.render(stopped, 2, false, 5.0, 1.0f);
        CHECK(stopped.getMagnitude(0, blockFrames) == 0.0f);
        CHECK(playedPeak(instance.player, 30.0) == 0.0f); // after the take

        // Notes (plan §10.2 T3): written out automatically, inside the bass's range at a playable rate.
        REQUIRE(runUntil([&] { return session.notesState(take.id) != sideman::Session::NotesState::writing; }, 2min));
        REQUIRE(session.notesState(take.id) == sideman::Session::NotesState::ready);
        const auto notes = session.notes(take.id);
        REQUIRE(notes.ok());
        CHECK(notes.value().stats.noteCount > 0);
        CHECK(notes.value().stats.pitchMin >= 23);
        CHECK(notes.value().stats.pitchMax <= 72);
        CHECK(notes.value().stats.notesPerSecond >= 0.2);
        CHECK(notes.value().stats.notesPerSecond <= 16.0);
        CHECK(session.exportMidi(take.id).ok());

        // Export audio…: a copy in the exports folder.
        const auto exported = session.exportTake(take.id);
        REQUIRE(exported.ok());
        CHECK(exported.value().existsAsFile());
        CHECK(exported.value().isAChildOf(storage.locations().exportsDirectory()));

        // Embed takes in this project: the take's audio travels inside the project.
        session.setEmbedTakes(true);
        // The project holds the song, the description and the take.
        kept = instance.saved;
        CHECK(kept.embedTakes);
        REQUIRE(kept.embedded.size() == 1);
        CHECK(kept.embedded.front().takeId == take.id);
        CHECK(kept.songJson.has_value());
        CHECK(kept.takes.size() == 1);
        CHECK(kept.activeTakeId == take.id);
    }

    // The project opens again in a new instance, on a computer without the take's file: the song is ready, the take
    // comes back from the project and plays.
    REQUIRE(juce::File(juce::String(kept.takes.front().file)).deleteFile());
    {
        Instance reopened(storage.locations());
        reopened.session.restore(kept);
        CHECK(reopened.session.song().state == sideman::Session::SongState::ready);
        CHECK(reopened.session.description() == "fingerstyle electric bass, warm round tone, simple root notes");
        CHECK(reopened.session.instrument() == "bass");
        REQUIRE(reopened.session.takes().size() == 1);
        CHECK(reopened.session.activeTake() == kept.activeTakeId);
        CHECK(reopened.session.takeAudioPresent(reopened.session.takes().front().id));
        CHECK(runUntil([&] { return playedPeak(reopened.player, 5.0) > 0.001f; }, 30s));

        // Fit to new tempo: the project slows to 120 BPM; the take is stretched to it and plays on.
        const auto fittedId = reopened.session.takes().front().id;
        CHECK_FALSE(reopened.session.tempoChanged(fittedId));
        sideman::HostPosition slower;
        slower.bpm = 120.0;
        slower.signature = sideman::TimeSignature{.numerator = 4, .denominator = 4};
        reopened.host.publish(slower);
        CHECK(reopened.session.tempoChanged(fittedId));
        reopened.session.fitTake(fittedId);
        CHECK(reopened.session.fitting(fittedId));
        REQUIRE(runUntil([&] { return !reopened.session.fitting(fittedId); }, generationTimeout));
        CHECK_FALSE(reopened.session.takeFitFailure().has_value());
        const auto& fitted = reopened.session.takes().front();
        CHECK(std::abs(fitted.bpm - 120.0) < 0.01);
        CHECK(std::abs(fitted.lengthSeconds - (20.0 * 144.0 / 120.0)) < 0.5);
        CHECK_FALSE(reopened.session.tempoChanged(fittedId));
        CHECK(runUntil([&] { return playedPeak(reopened.player, 22.0) > 0.001f; }, 30s)); // longer than the song

        // Deleting the only take stops playback, after the 5 ms fade that keeps it from clicking (one block).
        reopened.session.deleteTake(reopened.session.takes().front().id);
        CHECK(reopened.session.takes().empty());
        static_cast<void>(playedPeak(reopened.player, 5.0));
        CHECK(playedPeak(reopened.player, 5.0) == 0.0f);
    }
    stopEngine(storage.locations());
}

TEST_CASE("Without a song, a description becomes a take of the chosen length from the bar at the playhead",
          "[session][realmodel]")
{
    const auto models = developerModels(); // before the storage folders move
    sideman::test::ScopedTestStorage storage;
    useDeveloperModels(storage, models);
    const juce::ScopedJuceInitialiser_GUI juce;
    const EngineGuard engineGuard(storage.locations());
    {
        Instance instance(storage.locations());
        auto& session = instance.session;
        // The playhead is two beats into bar 3 at 144 BPM in 4/4: bar 3 starts at 8 quarter notes, 3.33 s.
        sideman::HostPosition position;
        position.bpm = 144.0;
        position.signature = sideman::TimeSignature{.numerator = 4, .denominator = 4};
        position.quarterNotes = 10.0;
        position.seconds = 10.0 * 60.0 / 144.0;
        instance.host.publish(position);

        session.setInstrument("bass");
        session.setDescription("fingerstyle electric bass, warm round tone, simple root notes, blues");
        session.setQuality("draft");
        session.setTakeCount(1);
        session.setPartLength(15.0);
        const auto span = session.songlessSpan();
        CHECK(span.source == sideman::Session::Span::Source::length);
        CHECK(std::abs(span.startSeconds - (8.0 * 60.0 / 144.0)) < 1e-6);
        CHECK(span.lengthSeconds == 15.0);

        REQUIRE(session.generateBlocker().empty());
        REQUIRE(session.generate().ok());
        CHECK_FALSE(session.generation().withSong);
        REQUIRE(runUntil([&] { return session.generation().jobId.empty(); }, generationTimeout));
        INFO(session.generation().error);
        REQUIRE(session.generation().error.empty());

        REQUIRE(session.takes().size() == 1);
        const auto& take = session.takes().front();
        CHECK(std::abs(take.startSeconds - span.startSeconds) < 1e-6);
        CHECK(take.lengthSeconds > 14.0);
        CHECK(take.lengthSeconds < 16.0);
        CHECK(take.bpm == 144.0);
        CHECK(runUntil([&] { return playedPeak(instance.player, span.startSeconds + 5.0) > 0.001f; }, 30s));
        CHECK(playedPeak(instance.player, 1.0) == 0.0f); // before the take's bar
    }
    stopEngine(storage.locations());
}

namespace
{
// The fixture mix as the Song input, block by block from 2 s at 144 BPM, then a stopped block, as the audio thread
// delivers it while the host plays and stops.
void playIntoSongInput(sideman::SongRecorder& recorder, const juce::AudioBuffer<float>& mix, double rate)
{
    constexpr int block = 512;
    const auto at = [](double seconds, bool playing)
    {
        sideman::HostPosition position;
        position.playing = playing;
        position.bpm = 144.0;
        position.signature = sideman::TimeSignature{.numerator = 4, .denominator = 4};
        position.seconds = seconds;
        position.quarterNotes = seconds * 144.0 / 60.0;
        return position;
    };
    juce::AudioBuffer<float> chunk(2, block);
    for (int start = 0; start + block <= mix.getNumSamples(); start += block)
    {
        for (int channel = 0; channel < 2; ++channel)
            chunk.copyFrom(channel, 0, mix, channel, start, block);
        recorder.process(chunk, at(2.0 + (start / rate), true));
    }
    chunk.clear();
    recorder.process(chunk, at(22.0, false));
}

juce::AudioBuffer<float> fixtureMix(double& rate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(
        formats.createReaderFor(juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/mix.wav")));
    REQUIRE(reader != nullptr);
    juce::AudioBuffer<float> mix(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&mix, 0, mix.getNumSamples(), 0, true, true);
    rate = reader->sampleRate;
    return mix;
}
} // namespace

TEST_CASE("Listen while playing records the Song input from Play until the host stops, and the song is analysed",
          "[session][realmodel]")
{
    const auto models = developerModels(); // before the storage folders move
    sideman::test::ScopedTestStorage storage;
    useDeveloperModels(storage, models);
    const juce::ScopedJuceInitialiser_GUI juce;
    const EngineGuard engineGuard(storage.locations());
    double rate = 0.0;
    const auto mix = fixtureMix(rate);
    {
        Instance instance(storage.locations());
        auto& session = instance.session;
        session.startListening();
        CHECK(session.listenState() == sideman::Session::ListenState::waiting);
        playIntoSongInput(instance.recorder, mix, rate);
        CHECK(session.listenedSeconds() > 19.9);

        // The session takes the recording and analyses it like a dropped song.
        REQUIRE(runUntil([&] { return session.song().state == sideman::Session::SongState::analysing; }, 10s));
        CHECK(session.listenState() == sideman::Session::ListenState::idle);
        CHECK(session.song().source == "listen");
        CHECK(std::abs(session.song().startSeconds - 2.0) < 1e-6);
        CHECK(session.song().bpm == 144.0);
        CHECK(session.song().durationSeconds > 19.9);
        REQUIRE(
            runUntil([&] { return session.song().state != sideman::Session::SongState::analysing; }, analysisTimeout));
        CHECK(session.song().state == sideman::Session::SongState::ready);
        CHECK_FALSE(session.song().analysisId.empty());
    }
    stopEngine(storage.locations());
}

namespace
{
// Whether the instance's generation runs in the engine.
bool generating(Instance& instance)
{
    return std::ranges::any_of(instance.core.jobs().jobs(),
                               [](const sideman::TrackedJob& job)
                               {
                                   return job.type == "audio.generate" && job.engineJobId
                                          && job.status.state == sideman::JobStatus::State::running;
                               });
}
} // namespace

#if !defined(_WIN32)
namespace
{

// Kills the engine named by the discovery file, as a crash would end it.
void killEngine(const sideman::StorageLocations& locations)
{
    const auto engine = sideman::readDiscoveryFile(locations.discoveryFile(sideman::product::engineProtocol));
    REQUIRE(engine.ok());
    REQUIRE(::kill(static_cast<pid_t>(engine.value().pid), SIGKILL) == 0);
}
} // namespace

TEST_CASE("When the engine stops while a take is written, the session says so and the next Generate works",
          "[session][realmodel]")
{
    // Plan P10.2: the engine killed during a generation. The failure is the engine's, nothing is half-kept, and
    // Generate starts a new engine.
    const auto models = developerModels(); // before the storage folders move
    sideman::test::ScopedTestStorage storage;
    useDeveloperModels(storage, models);
    const juce::ScopedJuceInitialiser_GUI juce;
    const EngineGuard engineGuard(storage.locations());
    {
        Instance instance(storage.locations());
        auto& session = instance.session;
        session.setInstrument("bass");
        session.setDescription("fingerstyle electric bass, warm round tone, simple root notes, blues");
        session.setQuality("draft");
        session.setTakeCount(1);
        session.setPartLength(15.0);
        REQUIRE(session.generate().ok());
        REQUIRE(runUntil([&instance] { return generating(instance); }, 5min));
        killEngine(storage.locations());

        REQUIRE(runUntil([&] { return session.generation().jobId.empty(); }, 2min));
        CHECK(session.generation().error == "engine_stopped");
        CHECK(session.takes().empty());

        REQUIRE(runUntil([&] { return session.generateBlocker().empty(); }, 2min));
        REQUIRE(session.generate().ok());
        REQUIRE(runUntil([&] { return session.generation().jobId.empty(); }, generationTimeout));
        INFO(session.generation().error);
        CHECK(session.generation().error.empty());
        CHECK(session.takes().size() == 1);
    }
    stopEngine(storage.locations());
}
#endif

namespace
{
// Sets a short draft bass part on `session`.
void describeDraftBass(sideman::Session& session)
{
    session.setInstrument("bass");
    session.setDescription("fingerstyle electric bass, warm round tone, simple root notes, blues");
    session.setQuality("draft");
    session.setTakeCount(1);
    session.setPartLength(15.0);
}
} // namespace

TEST_CASE("A second Sideman's take waits for the first one's, saying so, then is written", "[session][realmodel]")
{
    // UX_SPEC §6.15: generations from different instances run one after another; the waiting one says so first.
    const auto models = developerModels(); // before the storage folders move
    sideman::test::ScopedTestStorage storage;
    useDeveloperModels(storage, models);
    const juce::ScopedJuceInitialiser_GUI juce;
    const EngineGuard engineGuard(storage.locations());
    {
        Instance first(storage.locations());
        Instance second(storage.locations());
        describeDraftBass(first.session);
        describeDraftBass(second.session);
        REQUIRE(first.session.generate().ok());
        REQUIRE(runUntil([&first] { return generating(first); }, 5min));
        CHECK_FALSE(first.session.generationWaiting());
        REQUIRE(second.session.generate().ok());
        CHECK(runUntil([&second] { return second.session.generationWaiting(); }, 30s));

        const auto done = [&first, &second]
        {
            return first.session.generation().jobId.empty() && second.session.generation().jobId.empty();
        };
        REQUIRE(runUntil(done, 2 * generationTimeout));
        CHECK_FALSE(second.session.generationWaiting());
        CHECK(first.session.takes().size() == 1);
        CHECK(second.session.takes().size() == 1);
    }
    stopEngine(storage.locations());
}

TEST_CASE("Polish offers the description rewritten for the part alone", "[session][realmodel]")
{
    // UX_SPEC §6.7, ADR-052: the rewrite comes back with its check and names no other part (rules G2 and G3).
    const auto models = developerModels(); // before the storage folders move
    sideman::test::ScopedTestStorage storage;
    useDeveloperModels(storage, models);
    const juce::ScopedJuceInitialiser_GUI juce;
    const EngineGuard engineGuard(storage.locations());
    {
        Instance instance(storage.locations());
        auto& session = instance.session;
        session.setInstrument("bass");
        session.setDescription("funky bass, slap, tight");
        REQUIRE(session.polish().ok());
        CHECK_FALSE(session.polishing().jobId.empty());
        REQUIRE(runUntil([&session] { return session.polishing().jobId.empty(); }, 5min));
        const auto& polished = session.polishing();
        INFO("polished: " << polished.result << " error: " << polished.error);
        REQUIRE(polished.error.empty());
        CHECK_FALSE(polished.result.empty());
        CHECK(polished.source == "funky bass, slap, tight");
        const auto check = sideman::json::Document::parse(polished.checkJson);
        REQUIRE(check.ok());
        const auto hints = check.value().root()["hints"];
        for (std::size_t i = 0; i < hints.size(); ++i)
        {
            CHECK(hints.at(i)["rule"].asString() != "G2");
            CHECK(hints.at(i)["rule"].asString() != "G3");
        }
        CHECK(session.description() == "funky bass, slap, tight"); // offered, not applied
        session.clearPolish();
        CHECK(session.polishing().result.empty());
    }
    stopEngine(storage.locations());
}
