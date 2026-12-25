// T1 tests of the notation library (tasks P8.4, P8.5; plan §8.10.5, §8.10.6): composed note lists for every score
// rule, every measure's voices adding up to the measure, spelling in all 24 keys, the notes JSON round trip, the MIDI
// file re-read by JUCE and the MusicXML written to <build>/test-output/notation/ for tools/ci/validate_musicxml.py and
// tools/ci/check_smf.py.

#include "Midi.h"
#include "MusicXml.h"
#include "NotesJson.h"
#include "Quantiser.h"
#include "Spelling.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <map>
#include <string>
#include <vector>

using namespace sideman::notation;

namespace
{
constexpr double bpm = 120.0; // half a second per quarter note

Key keyNamed(const char* name)
{
    return parseKey(name).value_or(Key{});
}

TakeHeader header(const std::string& instrument = "bass", TimeSignature metre = {}, bool singleLine = true)
{
    TakeHeader take;
    take.takeId = "b6a1c3e0-6c2d-4a85-9a51-0c4cfa1e4a11";
    take.instrument = instrument;
    take.partName = "Bass";
    take.gmProgram = 33;
    take.bpm = bpm;
    take.timeSignature = metre;
    take.key = parseKey("A major");
    take.keySource = "request";
    take.singleLine = singleLine;
    return take;
}

// A note from `beat` (quarter notes from the take's start) lasting `length` quarter notes.
PlayedNote note(double beat, double length, int pitch, int velocity = 90)
{
    return {.startSeconds = beat * 60.0 / bpm,
            .endSeconds = (beat + length) * 60.0 / bpm,
            .pitch = pitch,
            .velocity = velocity,
            .bendCents = std::nullopt};
}

int measureLength(const TimeSignature& metre)
{
    return metre.numerator * 4 * divisionsPerQuarter / metre.denominator;
}

// Every voice present in a measure fills it exactly, without gaps or overlaps (plan §8.10.5).
void checkMeasuresAddUp(const Notation& notation, const TimeSignature& metre)
{
    for (const auto& measure : notation.measures)
    {
        std::map<std::pair<int, int>, int> filled;
        for (const auto& event : measure.events)
        {
            auto& at = filled[{event.staff, event.voice}];
            INFO("measure " << measure.number << ", staff " << event.staff << ", voice " << event.voice);
            CHECK(event.onset == at);
            at += event.duration;
        }
        for (const auto& [voice, length] : filled)
        {
            INFO("measure " << measure.number << ", staff " << voice.first << ", voice " << voice.second);
            CHECK(length == measureLength(metre));
        }
    }
}

std::vector<Event> voiceOf(const Measure& measure, int voice, int staff = 1)
{
    std::vector<Event> events;
    for (const auto& event : measure.events)
    {
        if (event.voice == voice && event.staff == staff)
            events.push_back(event);
    }
    return events;
}

juce::File outputFolder()
{
    const juce::File folder(SIDEMAN_TEST_OUTPUT_DIRECTORY);
    static_cast<void>(folder.createDirectory());
    return folder;
}

// The score and MIDI files of a case, for the Python checks.
void writeFiles(const std::string& name, const Notes& notes)
{
    const auto folder = outputFolder();
    const ScoreOptions options{
        .instrumentName = "Bass", .takeNumber = 1, .software = "Sideman test", .encodingDate = "2026-12-23"};
    REQUIRE(folder.getChildFile(juce::String(name) + ".musicxml").replaceWithText(writeMusicXml(notes, options)));
    for (const bool quantised : {false, true})
    {
        const auto bytes = writeMidi(notes, {.quantised = quantised, .pitchBends = true, .takeNumber = 1});
        const auto file = folder.getChildFile(juce::String(name) + (quantised ? ".quantised.mid" : ".played.mid"));
        REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    }
}

Notes notesOf(const TakeHeader& take, const std::vector<PlayedNote>& played)
{
    return {.header = take, .played = played, .notation = quantise(take, played), .stats = statsOf(played)};
}
} // namespace

namespace
{
juce::MidiFile readMidi(const std::vector<std::uint8_t>& bytes)
{
    juce::MemoryInputStream stream(bytes.data(), bytes.size(), false);
    juce::MidiFile file;
    REQUIRE(file.readFrom(stream));
    return file;
}

struct PartEvents
{
    std::vector<std::pair<double, int>> noteOns; // time and velocity
    bool program = false;
    bool bentUp = false;
};

PartEvents partEvents(const juce::MidiFile& file, int program)
{
    PartEvents events;
    const auto* part = file.getTrack(1);
    REQUIRE(part != nullptr);
    for (const auto* holder : *part)
    {
        const auto& message = holder->message;
        if (message.isNoteOn())
            events.noteOns.emplace_back(message.getTimeStamp(), message.getVelocity());
        events.program = events.program || (message.isProgramChange() && message.getProgramChangeNumber() == program);
        events.bentUp = events.bentUp || (message.isPitchWheel() && message.getPitchWheelValue() > 8192);
    }
    return events;
}
} // namespace

TEST_CASE("Straight 8ths and 16ths land on the grid in standard values that show the beat", "[notation]")
{
    const auto take = header();
    // Slightly early and late, as played: a quarter, two 8ths, a dotted 8th and a 16th, a half note on beat 3.
    const std::vector<PlayedNote> played{note(0.02, 0.98, 45), note(0.98, 0.5, 47),  note(1.52, 0.45, 49),
                                         note(2.0, 0.75, 50),  note(2.76, 0.24, 52), note(4.0, 2.0, 45),
                                         note(6.0, 2.0, 52)};
    const auto notes = notesOf(take, played);
    REQUIRE(notes.notation.measures.size() == 2);
    CHECK_FALSE(notes.notation.swing);
    CHECK(notes.notation.staves == std::vector{Clef::bassOctaveDown});
    const auto first = voiceOf(notes.notation.measures[0], 1);
    REQUIRE(first.size() == 6);
    CHECK(first[0].duration == 12);
    CHECK(first[1].onset == 12);
    CHECK(first[1].duration == 6);
    CHECK(first[2].onset == 18);
    CHECK(first[3].duration == 9); // dotted 8th
    CHECK(first[4].duration == 3); // 16th
    CHECK(first[5].rest());        // the rest of the bar
    const auto second = voiceOf(notes.notation.measures[1], 1);
    REQUIRE(second.size() == 2);
    CHECK(second[0].duration == 24); // half notes on beats 1 and 3
    CHECK(second[1].onset == 24);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("straight", notes);
}

TEST_CASE("8th-note triplets are written as triplets with their bracket", "[notation]")
{
    const auto take = header();
    const std::vector<PlayedNote> played{note(0.0, 1.0 / 3, 45), note(1.0 / 3, 1.0 / 3, 47), note(2.0 / 3, 1.0 / 3, 49),
                                         note(1.0, 1.0, 50)};
    const auto notes = notesOf(take, played);
    const auto events = voiceOf(notes.notation.measures[0], 1);
    REQUIRE(events.size() >= 4);
    CHECK(events[0].duration == 4);
    CHECK(events[0].tuplet == Tuplet::start);
    CHECK(events[1].tuplet == Tuplet::middle);
    CHECK(events[2].tuplet == Tuplet::stop);
    CHECK(events[3].tuplet == Tuplet::none);
    CHECK(notes.notation.measures[0].gridPerBeat.front() == 3);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("triplets", notes);
}

TEST_CASE("Swung 8ths are written straight with a Swing direction, and Quantised MIDI keeps them swung", "[notation]")
{
    const auto take = header();
    std::vector<PlayedNote> played;
    for (int beat = 0; beat < 8; ++beat)
    {
        played.push_back(note(beat, 2.0 / 3, 45));
        played.push_back(note(beat + (2.0 / 3), 1.0 / 3, 52));
    }
    const auto notes = notesOf(take, played);
    CHECK(notes.notation.swing);
    const auto events = voiceOf(notes.notation.measures[0], 1);
    REQUIRE(events.size() == 8);
    CHECK(events[1].onset == 6); // written on the straight off-beat
    CHECK(events[1].duration == 6);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("swing", notes);

    // Quantised MIDI: the off-beat at two thirds of the beat (640 of 960 ticks).
    const auto part =
        partEvents(readMidi(writeMidi(notes, {.quantised = true, .pitchBends = false, .takeNumber = 1})), 33);
    REQUIRE(part.noteOns.size() >= 2);
    CHECK(part.noteOns[1].first == 640.0);
}

TEST_CASE("Compound metres count dotted quarters on a 16th grid", "[notation]")
{
    const auto take = header("bass", {.numerator = 6, .denominator = 8});
    // 6/8: dotted quarter, three 8ths, then a dotted half in the next bar.
    const std::vector<PlayedNote> played{note(0.0, 1.5, 45), note(1.5, 0.5, 47), note(2.0, 0.5, 49), note(2.5, 0.5, 50),
                                         note(3.0, 3.0, 45)};
    const auto notes = notesOf(take, played);
    REQUIRE(notes.notation.measures.size() == 2);
    const auto first = voiceOf(notes.notation.measures[0], 1);
    REQUIRE(first.size() == 4);
    CHECK(first[0].duration == 18);
    CHECK(first[1].duration == 6);
    CHECK(notes.notation.measures[0].gridPerBeat == std::vector{6, 6});
    const auto second = voiceOf(notes.notation.measures[1], 1);
    REQUIRE(second.size() == 1);
    CHECK(second[0].duration == 36);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("compound", notes);
}

TEST_CASE("A take starting mid-bar is preceded by rests and keeps the project's bar numbers", "[notation]")
{
    auto take = header();
    take.startBar = 17;
    take.startBeatOffset = 2.0; // on beat 3 of bar 17
    const std::vector<PlayedNote> played{note(0.0, 1.0, 45), note(1.0, 1.0, 47), note(2.0, 4.0, 49)};
    const auto notes = notesOf(take, played);
    REQUIRE(notes.notation.measures.size() == 2);
    CHECK(notes.notation.measures[0].number == 17);
    CHECK(notes.notation.measures[1].number == 18);
    const auto first = voiceOf(notes.notation.measures[0], 1);
    REQUIRE(first.size() == 3);
    CHECK(first[0].rest());
    CHECK(first[0].duration == 24);
    CHECK(first[1].onset == 24);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("midbar", notes);
}

TEST_CASE("Notes across a bar line or off the beat are split and tied; empty bars get a whole-measure rest",
          "[notation]")
{
    const auto take = header();
    // From the second half of beat 4 for two beats (across the bar line), then a half note from beat 2 (split at
    // beat 3), and an empty bar before the last note.
    const std::vector<PlayedNote> played{note(3.5, 2.0, 45), note(5.0, 2.0, 47), note(12.0, 1.0, 45)};
    const auto notes = notesOf(take, played);
    REQUIRE(notes.notation.measures.size() == 4);
    const auto first = voiceOf(notes.notation.measures[0], 1);
    CHECK(first.back().tieStart);
    CHECK_FALSE(first.back().tieStop);
    const auto second = voiceOf(notes.notation.measures[1], 1);
    CHECK(second.front().tieStop);
    // The half note starting on beat 2 is a quarter tied to a quarter.
    const auto onBeatTwo = std::ranges::find(second, 12, &Event::onset);
    REQUIRE(onBeatTwo != second.end());
    CHECK(onBeatTwo->duration == 12);
    CHECK(onBeatTwo->tieStart);
    const auto third = voiceOf(notes.notation.measures[2], 1);
    REQUIRE(third.size() == 1);
    CHECK(third[0].wholeMeasureRest);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("ties", notes);
}

TEST_CASE("Chords keep their notes together and a held note moves to voice 2", "[notation]")
{
    const auto take = header("guitar", {}, false);
    // A held E2 under a moving chord: it sustains a beat past the next onset, so it takes voice 2.
    const std::vector<PlayedNote> played{note(0.0, 4.0, 40), note(0.0, 1.0, 52), note(0.0, 1.0, 56),
                                         note(1.0, 1.0, 52), note(1.0, 1.0, 57), note(2.0, 2.0, 59)};
    const auto notes = notesOf(take, played);
    CHECK(notes.notation.staves == std::vector{Clef::trebleOctaveDown});
    const auto upper = voiceOf(notes.notation.measures[0], 1);
    REQUIRE_FALSE(upper.empty());
    CHECK(upper[0].pitches == std::vector{52, 56});
    const auto lower = voiceOf(notes.notation.measures[0], 2);
    REQUIRE(lower.size() == 1);
    CHECK(lower[0].pitches == std::vector{40});
    CHECK(lower[0].duration == 48);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("voices", notes);
}

TEST_CASE("Keyboard parts are on a grand staff split at middle C; other parts choose their clef", "[notation]")
{
    auto take = header("keyboard", {}, false);
    // A close chord around middle C stays together; a wide one is split; a low bass note goes down.
    const std::vector<PlayedNote> played{note(0.0, 1.0, 55), note(0.0, 1.0, 60), note(0.0, 1.0, 64),
                                         note(1.0, 1.0, 43), note(1.0, 1.0, 72), note(2.0, 2.0, 36)};
    const auto notes = notesOf(take, played);
    CHECK(notes.notation.staves == std::vector{Clef::treble, Clef::bass});
    const auto upper = voiceOf(notes.notation.measures[0], 1, 1);
    const auto lower = voiceOf(notes.notation.measures[0], 5, 2);
    REQUIRE(upper.size() >= 2);
    CHECK(upper[0].pitches == std::vector{55, 60, 64}); // within an octave: one staff
    CHECK(upper[1].pitches == std::vector{72});
    REQUIRE(lower.size() >= 2);
    CHECK(lower[0].rest());
    CHECK(lower[1].pitches == std::vector{43});
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("grandstaff", notes);

    // Strings: a high line on one treble staff; a line from cello range to violin range on a grand staff.
    CHECK(stavesFor("strings", {note(0, 1, 76), note(1, 1, 79), note(2, 1, 84)}) == std::vector{Clef::treble});
    CHECK(stavesFor("strings", {note(0, 1, 45), note(1, 1, 48), note(2, 1, 50)}) == std::vector{Clef::bass});
    CHECK(stavesFor("strings", {note(0, 1, 36), note(1, 1, 40), note(2, 1, 91), note(3, 1, 93)})
          == std::vector{Clef::treble, Clef::bass});
}

TEST_CASE("Notes are spelled by the key: the signature, chromatic sharps or flats, raised 6th and 7th in minor",
          "[notation]")
{
    CHECK(fifthsOf(keyNamed("A major")) == 3);
    CHECK(fifthsOf(keyNamed("Eb minor")) == -6);
    CHECK(fifthsOf(keyNamed("F# major")) == 6);
    CHECK(spell(66, keyNamed("G major")) == Spelling{.step = 'F', .alter = 1, .octave = 4});
    CHECK(spell(70, keyNamed("F major")) == Spelling{.step = 'B', .alter = -1, .octave = 4});
    CHECK(spell(63, keyNamed("G major")) == Spelling{.step = 'D', .alter = 1, .octave = 4});  // chromatic, sharp key
    CHECK(spell(63, keyNamed("F major")) == Spelling{.step = 'E', .alter = -1, .octave = 4}); // chromatic, flat key
    CHECK(spell(65, keyNamed("G major")) == Spelling{.step = 'F', .alter = 0, .octave = 4});  // a natural
    CHECK(spell(71, keyNamed("D minor")) == Spelling{.step = 'B', .alter = 0, .octave = 4});  // raised 6th
    CHECK(spell(61, keyNamed("D minor")) == Spelling{.step = 'C', .alter = 1, .octave = 4});  // raised 7th
    CHECK(spell(68, keyNamed("A minor")) == Spelling{.step = 'G', .alter = 1, .octave = 4});
    CHECK(spell(70, std::nullopt) == Spelling{.step = 'A', .alter = 1, .octave = 4});         // no key: as C major
    CHECK(spell(60, keyNamed("C# minor")) == Spelling{.step = 'B', .alter = 1, .octave = 3}); // B♯3 is middle C
}

namespace
{
// The scale's notes take the key signature's alterations.
void checkScaleFollowsSignature(Key key)
{
    const std::array<int, 7> steps = key.minor ? std::array{0, 2, 3, 5, 7, 8, 10} : std::array{0, 2, 4, 5, 7, 9, 11};
    for (const int step : steps)
    {
        const auto spelling = spell(60 + key.tonic + step, key);
        INFO(keyName(key) << ", degree " << step);
        CHECK(spelling.alter == signatureAlter(spelling.step, key));
    }
}
} // namespace

TEST_CASE("In all 24 keys the scale's notes follow the key signature", "[notation]")
{
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        checkScaleFollowsSignature({.tonic = tonic, .minor = false});
        checkScaleFollowsSignature({.tonic = tonic, .minor = true});
    }
}

TEST_CASE("The notes JSON round-trips and refuses what is not notes", "[notation]")
{
    auto take = header();
    auto played = std::vector{note(0.0, 1.0, 45), note(1.0, 1.0, 47)};
    played[0].bendCents = 35.0;
    const auto notes = notesOf(take, played);
    const auto parsed = notesFromJson(toJson(notes));
    REQUIRE(parsed.ok());
    CHECK(parsed.value() == notes);
    CHECK(notes.stats.noteCount == 2);
    CHECK(notes.stats.polyphonyMax == 1);
    CHECK(notesFromJson("{}").error().code == "notes_invalid");
    CHECK(notesFromJson("not json").error().code == "notes_invalid");
    take.key.reset();
    take.keySource = "none";
    const auto keyless = notesOf(take, played);
    CHECK(notesFromJson(toJson(keyless)).value().header.key == std::nullopt);
}

TEST_CASE("A notes document with values out of range is refused", "[notation]")
{
    // Found by the notes fuzzer (T10): a huge bar offset overflowed the MIDI writer's arithmetic.
    const auto valid = toJson(notesOf(header(), std::vector{note(0.0, 1.0, 45)}));
    REQUIRE(notesFromJson(valid).ok());
    const auto replaced = [&valid](const std::string& from, const std::string& to)
    {
        auto text = valid;
        const auto at = text.find(from);
        REQUIRE(at != std::string::npos);
        return text.replace(at, from.size(), to);
    };
    for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{
             {R"("start_beat_offset":0.0)", R"("start_beat_offset":2.2e101)"},
             {R"("start_bar":1)", R"("start_bar":9223372036854775807)"},
             {R"("bpm":120.0)", R"("bpm":1e9)"},
             {R"("time_signature":"4/4")", R"("time_signature":"4/5")"},
             {R"("pitch":45)", R"("pitch":-1)"},
             {R"("divisions":12)", R"("divisions":13)"},
             {R"("gm_program":33)", R"("gm_program":128)"}})
    {
        INFO(to);
        CHECK(notesFromJson(replaced(from, to)).error().code == "notes_invalid");
    }
}

TEST_CASE("The MIDI file has a conductor and a part, re-read by JUCE", "[notation]")
{
    auto take = header();
    auto played = std::vector{note(0.0, 1.0, 45, 100), note(1.0, 0.5, 47, 80), note(2.0, 1.0, 49, 70)};
    played[1].bendCents = 50.0;
    const auto notes = notesOf(take, played);
    const auto file = readMidi(writeMidi(notes, {.quantised = false, .pitchBends = true, .takeNumber = 3}));
    CHECK(file.getNumTracks() == 2);
    CHECK(file.getTimeFormat() == 960);
    juce::MidiMessageSequence tempos;
    file.findAllTempoEvents(tempos);
    REQUIRE(tempos.getNumEvents() == 1);
    CHECK(tempos.getEventPointer(0)->message.getTempoSecondsPerQuarterNote() == 0.5);
    juce::MidiMessageSequence keys;
    file.findAllKeySigEvents(keys);
    REQUIRE(keys.getNumEvents() == 1);
    CHECK(keys.getEventPointer(0)->message.getKeySignatureNumberOfSharpsOrFlats() == 3);
    const auto part = partEvents(file, 33);
    CHECK(part.program);
    CHECK(part.bentUp); // a single-line take's bend, as played
    REQUIRE(part.noteOns.size() == 3);
    CHECK(part.noteOns[1].first == 960.0);
    CHECK(part.noteOns[2].second == 70);
    writeFiles("midi", notes);
}

TEST_CASE("The MusicXML score has the header, key, clefs, tempo, ties and backups of the notation", "[notation]")
{
    auto take = header("keyboard", {.numerator = 3, .denominator = 4}, false);
    take.partName = "Electric piano";
    take.key = parseKey("D minor");
    const std::vector<PlayedNote> played{note(0.0, 4.0, 50), note(0.0, 1.0, 69), note(0.0, 1.0, 73), note(1.0, 1.0, 71),
                                         note(2.0, 1.0, 70)};
    const auto notes = notesOf(take, played);
    const auto xml = writeMusicXml(
        notes, {.instrumentName = "Keys", .takeNumber = 2, .software = "Sideman 1.0.0", .encodingDate = "2026-12-23"});
    CHECK(xml.find("<work-title>Keys (Sideman take 2)</work-title>") != std::string::npos);
    CHECK(xml.find("<software>Sideman 1.0.0</software>") != std::string::npos);
    CHECK(xml.find("<encoding-date>2026-12-23</encoding-date>") != std::string::npos);
    CHECK(xml.find("<fifths>-1</fifths><mode>minor</mode>") != std::string::npos);
    CHECK(xml.find("<staves>2</staves>") != std::string::npos);
    CHECK(xml.find("<sound tempo=\"120\"/>") != std::string::npos);
    CHECK(xml.find("<midi-program>34</midi-program>") != std::string::npos);
    CHECK(xml.find("<backup>") != std::string::npos);
    CHECK(xml.find("<tie type=\"start\"/>") != std::string::npos);          // the held D across the bar line
    CHECK(xml.find("<step>C</step><alter>1</alter>") != std::string::npos); // C♯, the raised 7th of D minor
    CHECK(xml.find("<accidental>sharp</accidental>") != std::string::npos);
    checkMeasuresAddUp(notes.notation, take.timeSignature);
    writeFiles("score", notes);
}

#if defined(NDEBUG)
TEST_CASE("A long take's MIDI and score are written within the time budget", "[notation]")
{
    // Plan §10.4: writing a take's MIDI or MusicXML takes at most 50 ms (optimised builds). Three minutes of a dense
    // keyboard part at 120 BPM, read back from its notes file: a chord on every 8th under a 16th-note line.
    auto take = header("keyboard", {}, false);
    take.partName = "Piano";
    std::vector<PlayedNote> played;
    for (int eighth = 0; eighth < 720; ++eighth)
    {
        const double beat = eighth * 0.5;
        for (const int pitch : {48 + (eighth % 4), 52 + (eighth % 3), 55})
            played.push_back(note(beat, 0.45, pitch, 70));
        played.push_back(note(beat, 0.24, 72 + (eighth % 7), 90));
        played.push_back(note(beat + 0.25, 0.24, 74 + (eighth % 5), 85));
    }
    const auto notes = notesFromJson(toJson(notesOf(take, played)));
    REQUIRE(notes.ok());
    const auto timed = [](const auto& write)
    {
        const auto started = std::chrono::steady_clock::now();
        CHECK(write() > 0);
        return std::chrono::steady_clock::now() - started;
    };
    for (const bool quantised : {true, false})
    {
        CHECK(timed(
                  [&notes, quantised]
                  {
                      return writeMidi(notes.value(), {.quantised = quantised, .pitchBends = true, .takeNumber = 1})
                          .size();
                  })
              <= std::chrono::milliseconds(50));
    }
    const ScoreOptions options{
        .instrumentName = "Keys", .takeNumber = 1, .software = "Sideman test", .encodingDate = "2026-12-25"};
    CHECK(timed([&notes, &options] { return writeMusicXml(notes.value(), options).size(); })
          <= std::chrono::milliseconds(50));
}
#endif
