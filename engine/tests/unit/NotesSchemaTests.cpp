// T1 test of the notes JSON schema (tasks P8.5, P8.6; plan §8.10.6): what the notation library writes for a single-line
// and a chordal take validates against engine/src/http/schemas/notes.schema.json, and a broken document does not.

#include "NotesJson.h"
#include "Quantiser.h"
#include "common/Json.h"
#include "http/Schemas.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace sideman;

namespace
{
notation::PlayedNote note(double beat, double length, int pitch)
{
    constexpr double secondsPerBeat = 0.5;
    return {.startSeconds = beat * secondsPerBeat,
            .endSeconds = (beat + length) * secondsPerBeat,
            .pitch = pitch,
            .velocity = 90,
            .bendCents = std::nullopt};
}

std::string notesJson(const std::string& instrument, bool singleLine, const std::vector<notation::PlayedNote>& played)
{
    notation::TakeHeader header;
    header.takeId = "b6a1c3e0-6c2d-4a85-9a51-0c4cfa1e4a11";
    header.instrument = instrument;
    header.partName = "Part";
    header.gmProgram = 33;
    header.bpm = 120.0;
    header.key = notation::parseKey("E minor");
    header.keySource = "estimator";
    header.startBar = 9;
    header.startBeatOffset = 1.0;
    header.singleLine = singleLine;
    const notation::Notes notes{.header = header,
                                .played = played,
                                .notation = notation::quantise(header, played),
                                .stats = notation::statsOf(played)};
    return notation::toJson(notes);
}

std::optional<std::string> problemOf(const std::string& text)
{
    const auto schema = engine::embeddedSchema("notes.schema.json");
    REQUIRE(schema.ok());
    auto document = json::Document::parse(text);
    REQUIRE(document.ok());
    if (auto problem = schema.value()->validate(document.value().root()))
        return problem->path + " " + problem->problem;
    return std::nullopt;
}
} // namespace

TEST_CASE("The notes JSON the notation library writes matches its schema", "[notes]")
{
    auto bass = std::vector{note(0.0, 1.0, 40), note(1.0, 0.5, 43), note(1.5, 2.0, 45)};
    bass[1].bendCents = 20.0;
    const auto single = notesJson("bass", true, bass);
    INFO(single);
    CHECK_FALSE(problemOf(single).has_value());
    const auto chordal =
        notesJson("keyboard", false, {note(0.0, 4.0, 48), note(0.0, 1.0, 64), note(0.0, 1.0, 67), note(1.0, 1.0, 69)});
    INFO(chordal);
    CHECK_FALSE(problemOf(chordal).has_value());
    // A document with a velocity of 0 or an unknown instrument is refused.
    auto broken = single;
    broken.replace(broken.find("\"velocity\":90"), 13, "\"velocity\":0");
    CHECK(problemOf(broken).has_value());
    auto drums = single;
    drums.replace(drums.find("\"bass\""), 6, "\"drums\"");
    CHECK(problemOf(drums).has_value());
}
