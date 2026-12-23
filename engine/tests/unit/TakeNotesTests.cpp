// T1 tests of note events and instrument profiles (task P8.3, plan §8.10.4): parity of the note events with the Basic
// Pitch reference, the built-in profiles, played notes with the single-line cleanup, the key of a take's notes and
// the note-level metric.

#include "common/Json.h"
#include "transcribe/NoteCreation.h"
#include "transcribe/TakeNotes.h"
#include "transcribe/Transcriber.h"
#include "transcribe/Weights.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_core/juce_core.h>

#include <cmath>
#include <cstdint>
#include <cstring>

using namespace sideman::engine::transcribe;
namespace notation = sideman::notation;

namespace
{
// The whole stem the reference keeps (22 050 Hz mono, as basic-pitch loads it) from its stage file.
std::vector<float> referenceAudio(const juce::File& file)
{
    juce::MemoryBlock block;
    REQUIRE(file.loadFileAsData(block));
    REQUIRE(block.getSize() >= 12);
    std::vector<char> bytes(block.getSize());
    std::memcpy(bytes.data(), block.getData(), bytes.size());
    std::uint32_t length = 0;
    std::memcpy(&length, bytes.data() + 8, sizeof length);
    const auto document = sideman::json::Document::parse(std::string_view(bytes.data() + 12, length));
    REQUIRE(document.ok());
    const auto index = document.value().root();
    for (std::size_t i = 0; i < index.size(); ++i)
    {
        if (index.at(i)["name"].asString() != "audio")
            continue;
        const auto offset = static_cast<std::size_t>(index.at(i)["offset"].asInt64().value_or(0));
        std::vector<float> audio(static_cast<std::size_t>(index.at(i)["count"].asInt64().value_or(0)));
        REQUIRE(12 + std::size_t{length} + offset + (audio.size() * sizeof(float)) <= bytes.size());
        std::memcpy(audio.data(), bytes.data() + 12 + length + offset, audio.size() * sizeof(float));
        return audio;
    }
    FAIL("the stage file holds no audio");
    return {};
}

struct ReferenceEvent
{
    double start = 0.0;
    double end = 0.0;
    int pitch = 0;
};

std::vector<ReferenceEvent> referenceEvents(const juce::File& file, std::size_t& frames)
{
    const auto document = sideman::json::Document::parse(file.loadFileAsString().toStdString());
    REQUIRE(document.ok());
    const auto root = document.value().root();
    frames = static_cast<std::size_t>(root["frames"].asInt64().value_or(0));
    std::vector<ReferenceEvent> events;
    const auto list = root["events"];
    events.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        events.push_back({.start = list.at(i)["start_s"].asNumber().value_or(0.0),
                          .end = list.at(i)["end_s"].asNumber().value_or(0.0),
                          .pitch = static_cast<int>(list.at(i)["pitch"].asInt64().value_or(0))});
    }
    return events;
}

// How many reference events have an event of the same pitch whose onset and end lie within one frame, each event
// counted once.
std::size_t identicalNotes(const std::vector<ReferenceEvent>& reference, const std::vector<NoteEvent>& events)
{
    const double frame = (256.0 / 22'050.0) + 1e-6;
    std::vector<bool> used(events.size(), false);
    std::size_t identical = 0;
    for (const auto& expected : reference)
    {
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            if (used[i] || events[i].pitch != expected.pitch)
                continue;
            if (std::abs(frameToSeconds(events[i].startFrame) - expected.start) <= frame
                && std::abs(frameToSeconds(events[i].endFrame) - expected.end) <= frame)
            {
                used[i] = true;
                ++identical;
                break;
            }
        }
    }
    return identical;
}

NoteEvent event(int pitch, std::size_t start, std::size_t end, float amplitude, std::vector<int> bends = {})
{
    return {.startFrame = start, .endFrame = end, .pitch = pitch, .amplitude = amplitude, .bends = std::move(bends)};
}

const InstrumentProfile& profile(std::string_view instrument)
{
    const auto& profiles = builtInProfiles();
    REQUIRE(profiles.ok());
    const auto* found = profiles.value().find(instrument);
    REQUIRE(found != nullptr);
    return *found;
}
} // namespace

TEST_CASE("Note events match the reference's", "[notes]")
{
    // Plan P8.3: at least 99 % identical notes (same pitch, onset and end within one frame) on the stem whose whole
    // audio the reference keeps, so the comparison starts from the same samples.
    const juce::File data(SIDEMAN_TEST_DATA_DIRECTORY "/basic_pitch");
    const auto audio = referenceAudio(data.getChildFile("stages/blues_01_bass.bin"));
    std::size_t referenceFrames = 0;
    const auto reference = referenceEvents(data.getChildFile("notes/blues_01_bass.json"), referenceFrames);
    REQUIRE(reference.size() > 50);

    const auto& weights = builtInWeights();
    REQUIRE(weights.ok());
    const auto maps = computeActivations(audio, weights.value(), {});
    REQUIRE(maps.ok());
    CHECK(maps.value().frames == referenceFrames);
    const auto events = createNotes(maps.value(), NoteSettings{});

    const std::size_t identical = identicalNotes(reference, events);
    CHECK(static_cast<double>(identical) >= 0.99 * static_cast<double>(reference.size()));
    CHECK(static_cast<double>(identical) >= 0.99 * static_cast<double>(events.size()));
}

TEST_CASE("The built-in profiles cover every pitched instrument", "[notes]")
{
    const auto& profiles = builtInProfiles();
    REQUIRE(profiles.ok());
    for (const auto* instrument : {"bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds"})
        CHECK(profiles.value().find(instrument) != nullptr);
    CHECK(profiles.value().find("drums") == nullptr);
    CHECK(parseProfiles("{}").error().code == "invalid_profiles");
    CHECK(parseProfiles(R"({"profiles":[{"instrument":"bass"}]})").error().code == "invalid_profiles");
}

TEST_CASE("A profile sets the pitch range and the part names follow the program", "[notes]")
{
    const auto& profiles = builtInProfiles();
    REQUIRE(profiles.ok());
    CHECK(profile("bass").singleLine);
    CHECK(profile("bass").lowestPitch == 23);
    CHECK(profile("bass").highestPitch == 72);
    CHECK_FALSE(profile("keyboard").singleLine);
    CHECK(profiles.value().partName(32, "bass") == "Upright bass");
    CHECK(profiles.value().partName(127, "guitar") == "Guitar");
    const auto settings = settingsFor(profile("guitar"));
    CHECK(settings.lowestPitch == 40);
    CHECK(settings.highestPitch == 88);
}

TEST_CASE("Played notes carry seconds and velocities", "[notes]")
{
    const auto notes =
        takeNotes({event(60, 100, 120, 0.5f), event(64, 100, 130, 0.8f), event(67, 50, 90, 1.0f)}, profile("keyboard"));
    REQUIRE(notes.played.size() == 3);
    CHECK(notes.played[0].pitch == 67); // sorted by onset
    CHECK(notes.played[0].startSeconds == frameToSeconds(50));
    CHECK(notes.played[0].velocity == 127);
    CHECK(notes.played[1].pitch == 60);
    CHECK(notes.played[1].velocity == 64);
    CHECK_FALSE(notes.played[1].bendCents.has_value());
}

TEST_CASE("A single-line take loses overtone ghosts and overlaps and keeps its bends", "[notes]")
{
    const auto notes = takeNotes(
        {
            event(40, 10, 60, 0.9f, {0, 1, 1, 1, 2}), // bends median 1 bin: 33.3 cents
            event(52, 12, 40, 0.5f),                  // an octave above, 2 frames later, weaker: a ghost
            event(43, 50, 90, 0.8f, {0, 0, 0}),       // overlaps the first note
            event(55, 70, 80, 0.9f),                  // an octave above, but stronger: kept, and cuts the 43
        },
        profile("bass"));
    CHECK(notes.singleLine);
    REQUIRE(notes.played.size() == 3);
    CHECK(notes.played[0].pitch == 40);
    CHECK(notes.played[0].endSeconds == frameToSeconds(50));
    REQUIRE(notes.played[0].bendCents.has_value());
    CHECK(std::abs(notes.played[0].bendCents.value_or(0.0) - (100.0 / 3.0)) < 1e-9);
    CHECK(notes.played[1].pitch == 43);
    CHECK(notes.played[1].endSeconds == frameToSeconds(70));
    CHECK_FALSE(notes.played[1].bendCents.has_value());
    CHECK(notes.played[2].pitch == 55);
}

TEST_CASE("A take is single-line when at most one note sounds almost all the time", "[notes]")
{
    // Guitar's profile is chordal; a line with one short overlap is still single-line, a chord part is not.
    const auto line =
        takeNotes({event(50, 0, 100, 0.8f), event(52, 99, 200, 0.8f), event(55, 200, 300, 0.8f)}, profile("guitar"));
    CHECK(line.singleLine);
    const auto chords =
        takeNotes({event(50, 0, 100, 0.8f), event(54, 0, 100, 0.8f), event(57, 0, 100, 0.8f)}, profile("guitar"));
    CHECK_FALSE(chords.singleLine);
    CHECK(chords.played.size() == 3);
}

TEST_CASE("The key of a take's notes", "[notes]")
{
    // A G major line with its bass on G and D.
    std::vector<notation::PlayedNote> played;
    double time = 0.0;
    for (const int pitch : {43, 67, 71, 74, 79, 50, 74, 72, 71, 69, 43, 67, 66, 67, 62, 50, 71, 69, 67, 43})
    {
        played.push_back({.startSeconds = time,
                          .endSeconds = time + 0.5,
                          .pitch = pitch,
                          .velocity = 90,
                          .bendCents = std::nullopt});
        time += 0.5;
    }
    const auto key = keyOfNotes(played);
    REQUIRE(key.has_value());
    CHECK(key.value_or(notation::Key{}) == notation::Key{.tonic = 7, .minor = false});
    CHECK_FALSE(keyOfNotes({}).has_value());
}

TEST_CASE("The note-level metric matches notes one to one within 50 ms", "[notes]")
{
    const std::vector<ScoredNote> reference{
        {.onsetSeconds = 0.0, .pitch = 60}, {.onsetSeconds = 1.0, .pitch = 62}, {.onsetSeconds = 2.0, .pitch = 64}};
    // 0.05 s away counts (inclusive, after rounding to 4 decimals); 0.0501 s does not; a wrong pitch never does.
    const std::vector<ScoredNote> estimated{
        {.onsetSeconds = 0.05, .pitch = 60}, {.onsetSeconds = 1.0501, .pitch = 62}, {.onsetSeconds = 2.0, .pitch = 65}};
    const auto score = scoreNotes(reference, estimated);
    CHECK(score.matched == 1);
    CHECK(std::abs(score.precision - (1.0 / 3.0)) < 1e-12);
    CHECK(std::abs(score.f1 - (1.0 / 3.0)) < 1e-12);

    // Two estimates near one reference note count once; the matching is the largest possible.
    const auto doubled = scoreNotes({{.onsetSeconds = 0.0, .pitch = 60}, {.onsetSeconds = 0.06, .pitch = 60}},
                                    {{.onsetSeconds = 0.03, .pitch = 60}, {.onsetSeconds = 0.01, .pitch = 60}});
    CHECK(doubled.matched == 2);
    CHECK(scoreNotes(reference, {}).f1 == 0.0);
}
