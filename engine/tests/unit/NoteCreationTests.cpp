// T1 tests of note creation (task P8.3, plan §8.10.4): synthetic activation maps through the port of basic-pitch's
// note_creation. Parity with the reference note events of the fixture stems comes with the reference data (P8.1).

#include "transcribe/NoteCreation.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace sideman::engine::transcribe;

namespace
{
Activations silent(std::size_t frames)
{
    return {.frames = frames,
            .note = std::vector<float>(frames * pitchCount, 0.0f),
            .onset = std::vector<float>(frames * pitchCount, 0.0f),
            .contour = std::vector<float>(frames * contourBins, 0.0f)};
}

// A note at MIDI `pitch` over [from, to) frames, with an onset peak at `from` when `withOnset`, and its contour centred
// `bendBins` thirds of a semitone off its bin.
void addNote(Activations& maps, int pitch, std::size_t from, std::size_t to, bool withOnset, int bendBins = 0)
{
    const auto index = static_cast<std::size_t>(pitch - lowestMidi);
    for (std::size_t f = from; f < to; ++f)
    {
        maps.note[(f * pitchCount) + index] = 0.8f;
        const auto bin = (3 * index) + static_cast<std::size_t>(bendBins);
        maps.contour[(f * contourBins) + bin] = 0.9f;
    }
    if (withOnset)
        maps.onset[(from * pitchCount) + index] = 0.9f;
}
} // namespace

TEST_CASE("An onset peak starts a note that lasts while its activation stays above the frame threshold", "[notes]")
{
    auto maps = silent(200);
    addNote(maps, 45, 20, 80, true);
    const auto notes = createNotes(maps, {});
    REQUIRE(notes.size() == 1);
    CHECK(notes[0].pitch == 45);
    CHECK(notes[0].startFrame == 20);
    CHECK(notes[0].endFrame == 80);
    CHECK(std::abs(notes[0].amplitude - 0.8f) < 1e-6f);
    CHECK(notes[0].bends.size() == 60);
    CHECK(notes[0].bends.front() == 0);
}

TEST_CASE("The melodia trick finds a sustained note without an onset; short notes are dropped", "[notes]")
{
    auto maps = silent(200);
    addNote(maps, 60, 50, 120, false);
    addNote(maps, 64, 10, 18, true); // 8 frames: shorter than 11
    const auto notes = createNotes(maps, {});
    REQUIRE(notes.size() == 1);
    CHECK(notes[0].pitch == 60);
    CHECK(notes[0].startFrame == 50);
    CHECK(notes[0].endFrame == 120);
    NoteSettings plain;
    plain.melodiaTrick = false;
    plain.inferOnsets = false;
    CHECK(createNotes(maps, plain).empty());
}

TEST_CASE("An instrument's pitch range and the contour's bend shape the notes", "[notes]")
{
    auto maps = silent(200);
    addNote(maps, 30, 20, 80, true, 2); // two thirds of a semitone sharp
    addNote(maps, 90, 20, 80, true);
    NoteSettings bass;
    bass.lowestPitch = 23;
    bass.highestPitch = 72;
    const auto notes = createNotes(maps, bass);
    REQUIRE(notes.size() == 1);
    CHECK(notes[0].pitch == 30);
    CHECK(notes[0].bends.front() == 2);
}

TEST_CASE("Frame times take out the overlap of the model's windows", "[notes]")
{
    CHECK(frameToSeconds(0) == 0.0);
    CHECK(std::abs(frameToSeconds(86) - (86.0 * 256.0 / 22'050.0)) < 1e-12);
    // The second window's first frame: its overlap with the first window is taken out.
    const double expected = (172.0 * 256.0 / 22'050.0) - ((256.0 / 22'050.0) * (172.0 - (43'844.0 / 256.0)) + 0.0018);
    CHECK(std::abs(frameToSeconds(172) - expected) < 1e-12);
}
