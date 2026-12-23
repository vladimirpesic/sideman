// T1 tests of the take store, the state codec and take embedding (task P6.4, plan §8.9): takes keep their metadata and
// SHA-256, move from the cache to the kept takes with their notes, are exported as copies, are found missing or
// changed; the session state round-trips, refuses newer versions and saves what it can from unreadable state; embedded
// takes come back sample for sample within 24-bit precision.

#include "common/StateCodec.h"
#include "common/TakeStore.h"

#include "TakeEmbedding.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <memory>

using namespace sideman;

namespace
{
juce::File stemFile()
{
    return juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs/blues_01/stems/bass.wav");
}

// The largest difference between two WAV files' samples, after checking that their formats and lengths agree.
float largestDifference(const juce::File& first, const juce::File& second)
{
    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> a(wav.createReaderFor(first.createInputStream().release(), true));
    const std::unique_ptr<juce::AudioFormatReader> b(wav.createReaderFor(second.createInputStream().release(), true));
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    REQUIRE(a->sampleRate == b->sampleRate);
    REQUIRE(a->numChannels == b->numChannels);
    REQUIRE(a->lengthInSamples == b->lengthInSamples);
    const auto frames = static_cast<int>(a->lengthInSamples);
    juce::AudioBuffer<float> left(static_cast<int>(a->numChannels), frames);
    juce::AudioBuffer<float> right(static_cast<int>(b->numChannels), frames);
    REQUIRE(a->read(&left, 0, frames, 0, true, true));
    REQUIRE(b->read(&right, 0, frames, 0, true, true));
    float largest = 0.0F;
    for (int channel = 0; channel < left.getNumChannels(); ++channel)
    {
        for (int i = 0; i < frames; ++i)
            largest = std::max(largest, std::abs(left.getSample(channel, i) - right.getSample(channel, i)));
    }
    return largest;
}

// A take as a generation leaves it: a WAV (and its notes) in the cache's results.
TakeInfo takeInCache(const StorageLocations& locations, const std::string& job)
{
    const auto file = locations.cache.getChildFile("results/" + job + "/take1.wav");
    REQUIRE(file.getParentDirectory().createDirectory());
    REQUIRE(stemFile().copyFileTo(file));
    REQUIRE(file.withFileExtension("notes.json").replaceWithText(R"({"version":1,"notes":[]})"));
    return TakeInfo{.id = {},
                    .file = file.getFullPathName().toStdString(),
                    .sha256 = {},
                    .startSeconds = 12.5,
                    .startQuarterNotes = 30.0,
                    .lengthSeconds = 20.0,
                    .instrument = "bass",
                    .captionUsed = "warm fingerstyle electric bass, locked to the kick",
                    .seed = 99,
                    .quality = "draft",
                    .bpm = 144.0,
                    .timeSignature = "4/4",
                    .keyscale = "A major",
                    .created = "2026-12-23T14:00:00Z",
                    .notes = "ready"};
}

SessionState sampleSession(const TakeInfo& take)
{
    return SessionState{.projectId = "1d0a7b6c-3e2f-4a5b-8c9d-0e1f2a3b4c5d",
                        .songJson = R"({"start_s":12.5,"bpm":144})",
                        .takes = {take},
                        .activeTakeId = take.id,
                        .embedTakes = true,
                        .embedded = {EmbeddedTake{.takeId = take.id, .data = "ZmxhYw=="}}};
}
} // namespace

TEST_CASE("Takes keep their metadata and hash, move to the kept takes with their notes, and export as copies",
          "[takes]")
{
    const test::ScopedTestStorage storage;
    TakeStore store(storage.locations(), "1d0a7b6c-3e2f-4a5b-8c9d-0e1f2a3b4c5d");
    const auto added = store.add(takeInCache(storage.locations(), "job-1"));
    REQUIRE(added.ok());
    const auto& take = added.value();
    CHECK(take.id.size() == 36);
    CHECK(take.sha256 == sha256OfFile(stemFile()).value());
    CHECK(store.fileState(take) == TakeFileState::present);
    CHECK(store.add(TakeInfo{}).error().code == "take_missing");

    // On project save the take moves out of the cache, with its notes.
    const auto kept = store.keepTakes();
    REQUIRE(kept.ok());
    CHECK(kept.value() == 1);
    const auto* moved = store.find(take.id);
    REQUIRE(moved != nullptr);
    const juce::File keptFile(juce::String(moved->file));
    CHECK(keptFile.isAChildOf(storage.locations().keptTakesDirectory()));
    CHECK(keptFile.getParentDirectory() == store.keptFolder());
    CHECK(keptFile.withFileExtension("notes.json").existsAsFile());
    CHECK_FALSE(juce::File(juce::String(take.file)).exists());
    CHECK(store.fileState(*moved) == TakeFileState::present);
    CHECK(store.keepTakes().value() == 0); // kept takes stay where they are

    // Exports are copies with free names, in the exports folder.
    const auto first = store.exportTake(take.id, "Bass take: draft/1");
    const auto second = store.exportTake(take.id, "Bass take: draft/1");
    REQUIRE(first.ok());
    REQUIRE(second.ok());
    CHECK(first.value().isAChildOf(storage.locations().exportsDirectory()));
    CHECK(first.value() != second.value());
    CHECK(first.value().getFileName() == "Bass take_ draft_1.wav");
    CHECK(keptFile.existsAsFile());
    CHECK(store.exportTake("no-such-take", "x").error().code == "take_not_found");
}

TEST_CASE("Takes are reordered, removed by their own id, put back where they were and updated in place", "[takes]")
{
    const test::ScopedTestStorage storage;
    TakeStore store(storage.locations(), "project");
    std::vector<std::string> ids;
    for (const auto* job : {"job-a", "job-b", "job-c"})
    {
        const auto added = store.add(takeInCache(storage.locations(), job));
        REQUIRE(added.ok());
        ids.push_back(added.value().id);
    }
    const auto order = [&store]
    {
        std::vector<std::string> now;
        for (const auto& take : store.all())
            now.push_back(take.id);
        return now;
    };
    store.move(ids[2], 0);
    CHECK(order() == std::vector{ids[2], ids[0], ids[1]});
    store.move(ids[2], 99); // past the end: last
    CHECK(order() == std::vector{ids[0], ids[1], ids[2]});
    auto removed = *store.find(ids[1]);
    store.remove(store.all()[1].id); // the stored take's own id
    CHECK(order() == std::vector{ids[0], ids[2]});
    store.insert(removed, 1);
    CHECK(order() == std::vector{ids[0], ids[1], ids[2]});
    removed.bpm = 120.0;
    REQUIRE(store.update(removed).ok());
    CHECK(store.find(ids[1])->bpm == 120.0);
    removed.id = "nobody";
    CHECK(store.update(removed).error().code == "take_not_found");
}

TEST_CASE("A take found missing or changed is reported as such", "[takes]")
{
    const test::ScopedTestStorage storage;
    TakeStore store(storage.locations(), "project");
    const auto added = store.add(takeInCache(storage.locations(), "job-2"));
    REQUIRE(added.ok());
    const juce::File file(juce::String(added.value().file));
    REQUIRE(file.appendText("x"));
    CHECK(store.fileState(added.value()) == TakeFileState::changed);
    REQUIRE(file.deleteFile());
    CHECK(store.fileState(added.value()) == TakeFileState::missing);
    store.remove(added.value().id);
    CHECK(store.all().empty());
}

TEST_CASE("The session state round-trips and refuses what a newer Sideman wrote", "[state]")
{
    const test::ScopedTestStorage storage;
    TakeStore store(storage.locations(), "project");
    const auto take = store.add(takeInCache(storage.locations(), "job-3"));
    REQUIRE(take.ok());
    const auto session = sampleSession(take.value());
    const auto decoded = StateCodec::decode(StateCodec::encode(session));
    REQUIRE(decoded.ok());
    CHECK(decoded.value().state == session);
    CHECK(decoded.value().fromVersion == StateCodec::currentVersion);

    SessionState empty{.projectId = "p",
                       .songJson = std::nullopt,
                       .takes = {},
                       .activeTakeId = std::nullopt,
                       .embedTakes = false,
                       .embedded = {}};
    CHECK(StateCodec::decode(StateCodec::encode(empty)).value().state == empty);
    CHECK(StateCodec::decode(R"({"state_version":3,"project_id":"p","takes":[]})").error().code == "state_too_new");
    CHECK(StateCodec::decode(R"({"project_id":"p","takes":[]})").error().code == "state_corrupt");
    CHECK(StateCodec::decode("not json").error().code == "state_corrupt");
}

TEST_CASE("A version-1 session is migrated to version 2 with every take's notes not yet written out", "[state]")
{
    // plugins/tests/data/state-v1.json was written by the version-1 encoder (a bass take and a drums take).
    const auto text = juce::File(SIDEMAN_TEST_DATA_DIRECTORY "/state-v1.json").loadFileAsString().toStdString();
    const auto decoded = StateCodec::decode(text);
    REQUIRE(decoded.ok());
    CHECK(decoded.value().fromVersion == 1);
    const auto& state = decoded.value().state;
    CHECK(state.projectId == "1d0a7b6c-3e2f-4a5b-8c9d-0e1f2a3b4c5d");
    REQUIRE(state.takes.size() == 2);
    CHECK(state.takes[0].instrument == "bass");
    CHECK(state.takes[0].keyscale == "A major");
    CHECK(state.takes[0].created == "2026-12-23T14:00:00Z");
    CHECK(state.takes[0].notes.empty());
    CHECK(state.takes[1].instrument == "drums");
    CHECK(state.takes[1].notes.empty());
    CHECK(state.activeTakeId == state.takes[0].id);
    CHECK(state.songJson.has_value());

    // Saved again, it is a version-2 session that reads back the same.
    const auto again = StateCodec::encode(state);
    CHECK(again.find(R"("state_version":2)") != std::string::npos);
    const auto reread = StateCodec::decode(again);
    REQUIRE(reread.ok());
    CHECK(reread.value().fromVersion == 2);
    CHECK(reread.value().state == state);
}

TEST_CASE("What can be saved from an unreadable session is saved, and the text is kept", "[state]")
{
    const test::ScopedTestStorage storage;
    TakeStore store(storage.locations(), "project");
    const auto take = store.add(takeInCache(storage.locations(), "job-4"));
    REQUIRE(take.ok());
    // One complete take and one without its file: the session as a whole is unreadable.
    auto text = StateCodec::encode(sampleSession(take.value()));
    const auto takesAt = text.find(R"("takes":[)") + 9;
    text.insert(takesAt, R"({"id":"broken"},)");
    CHECK(StateCodec::decode(text).error().code == "state_corrupt");
    const auto recovered = StateCodec::recover(text);
    CHECK(recovered.state.projectId == "1d0a7b6c-3e2f-4a5b-8c9d-0e1f2a3b4c5d");
    CHECK(recovered.takesSaved == 1);
    CHECK(recovered.takesLost == 1);
    REQUIRE(recovered.state.takes.size() == 1);
    CHECK(recovered.state.takes.front() == take.value());
    CHECK(StateCodec::recover("garbage").state.projectId.size() == 36); // a new project

    const auto kept = StateCodec::keepUnreadable(text, storage.locations().appData);
    REQUIRE(kept.ok());
    CHECK(kept.value().getParentDirectory().getFileName() == "recovered-states");
    CHECK(kept.value().loadFileAsString().toStdString() == text);
}

TEST_CASE("An embedded take comes back as the same audio within 24-bit precision", "[takes]")
{
    const test::ScopedTestStorage storage;
    const auto data = embedTake(stemFile());
    REQUIRE(data.ok());
    CHECK(static_cast<std::int64_t>(data.value().size()) < stemFile().getSize()); // compressed, even after base64
    const auto restored = storage.locations().cache.getChildFile("restored/take.wav");
    REQUIRE(restoreEmbeddedTake(data.value(), restored).ok());

    const float largest = largestDifference(stemFile(), restored);
    CHECK(largest <= 1.0F / 8'388'608.0F); // one step of 24 bits

    CHECK(restoreEmbeddedTake("@@@", restored).error().code == "embedded_take_unreadable");
    CHECK(embedTake(storage.locations().cache.getChildFile("none.wav")).error().code == "take_missing");
}
