#include "NotesJson.h"

#include "common/Json.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sideman::notation
{
namespace
{
constexpr int version = 1;

constexpr std::array<std::pair<Clef, std::string_view>, 4> clefNames{{
    {Clef::treble, "treble"},
    {Clef::bass, "bass"},
    {Clef::trebleOctaveDown, "treble_8vb"},
    {Clef::bassOctaveDown, "bass_8vb"},
}};

constexpr std::array<std::pair<Tuplet, std::string_view>, 5> tupletNames{{
    {Tuplet::none, "none"},
    {Tuplet::start, "start"},
    {Tuplet::middle, "middle"},
    {Tuplet::stop, "stop"},
    {Tuplet::single, "single"},
}};

template <typename Value, std::size_t count>
std::string nameOf(const std::array<std::pair<Value, std::string_view>, count>& names, Value value)
{
    for (const auto& [candidate, name] : names)
    {
        if (candidate == value)
            return std::string(name);
    }
    return std::string(names.front().second);
}

template <typename Value, std::size_t count>
std::optional<Value> valueOf(const std::array<std::pair<Value, std::string_view>, count>& names,
                             const std::optional<std::string>& name)
{
    for (const auto& [candidate, text] : names)
    {
        if (name == text)
            return candidate;
    }
    return std::nullopt;
}

Error invalid(const std::string& what)
{
    return makeError("notes_invalid", "The notes file is not readable: " + what + ".");
}

void writeEvent(json::Node entry, const Event& event)
{
    entry.set("voice", event.voice)
        .set("staff", event.staff)
        .set("onset_div", event.onset)
        .set("duration_div", event.duration)
        .set("rest", event.rest())
        .set("tie_start", event.tieStart)
        .set("tie_stop", event.tieStop)
        .set("tuplet", nameOf(tupletNames, event.tuplet))
        .set("measure_rest", event.wholeMeasureRest);
    auto pitches = entry.setArray("pitches");
    for (const int pitch : event.pitches)
        pitches.append(std::int64_t{pitch});
}

// Bounds a valid notes document keeps (notes.schema.json, plus limits no take reaches), so that nothing a file holds
// can overflow what is computed from it.
constexpr double longestTakeSeconds = 86'400.0;
constexpr double fastestBpm = 999.0;
constexpr int largestNumerator = 99;
constexpr double longestBarQuarterNotes = 99.0 * 4.0; // 99/1
constexpr std::int64_t farthestBar = 100'000;
constexpr std::int64_t longestEventDivisions = 100'000;
constexpr std::int64_t finestGrid = 48;
constexpr double widestBendCents = 2'400.0;
constexpr std::int64_t mostNotes = 10'000'000;
constexpr double mostNotesPerSecond = 1'000.0;

// An integer within [lowest, highest]; nothing when it is absent, fractional or outside.
std::optional<int> integerIn(const json::Value& value, std::int64_t lowest, std::int64_t highest)
{
    const auto number = value.asInt64();
    if (!number || *number < lowest || *number > highest)
        return std::nullopt;
    return static_cast<int>(*number);
}

// A finite number within [lowest, highest].
std::optional<double> numberIn(const json::Value& value, double lowest, double highest)
{
    const auto number = value.asNumber();
    if (!number || !std::isfinite(*number) || *number < lowest || *number > highest)
        return std::nullopt;
    return number;
}

Result<Event> readEvent(const json::Value& entry)
{
    Event event;
    const auto voice = integerIn(entry["voice"], 1, 8);
    const auto staff = integerIn(entry["staff"], 1, 2);
    const auto onset = integerIn(entry["onset_div"], 0, longestEventDivisions);
    const auto duration = integerIn(entry["duration_div"], 1, longestEventDivisions);
    const auto tuplet = valueOf(tupletNames, entry["tuplet"].asString());
    if (!voice || !staff || !onset || !duration || !tuplet)
        return invalid("an event lacks its voice, staff, onset, duration or tuplet, or one is out of range");
    event.voice = *voice;
    event.staff = *staff;
    event.onset = *onset;
    event.duration = *duration;
    event.tuplet = *tuplet;
    event.tieStart = entry["tie_start"].asBool().value_or(false);
    event.tieStop = entry["tie_stop"].asBool().value_or(false);
    event.wholeMeasureRest = entry["measure_rest"].asBool().value_or(false);
    const auto pitches = entry["pitches"];
    for (std::size_t i = 0; i < pitches.size(); ++i)
    {
        const auto pitch = integerIn(pitches.at(i), 0, 127);
        if (!pitch)
            return invalid("a pitch is not a MIDI note number");
        event.pitches.push_back(*pitch);
    }
    return event;
}

Result<void> readHeader(const json::Value& root, TakeHeader& header)
{
    header.takeId = root["take_id"].asString().value_or("");
    header.instrument = root["instrument"].asString().value_or("");
    header.partName = root["part_name"].asString().value_or("");
    const auto program = integerIn(root["gm_program"], 0, 127);
    const auto bpm = numberIn(root["bpm"], 0.0, fastestBpm);
    const auto metre = root["time_signature"].asString().value_or("");
    const auto slash = metre.find('/');
    if (!program || !bpm || *bpm <= 0.0 || slash == std::string::npos)
        return invalid("its program, tempo or time signature is missing or out of range");
    header.gmProgram = *program;
    header.bpm = *bpm;
    int numerator = 0;
    int denominator = 0;
    const std::string top = metre.substr(0, slash);
    const std::string bottom = metre.substr(slash + 1);
    constexpr std::array<int, 5> denominators{1, 2, 4, 8, 16};
    if (std::from_chars(top.c_str(), top.c_str() + top.size(), numerator).ec != std::errc{}
        || std::from_chars(bottom.c_str(), bottom.c_str() + bottom.size(), denominator).ec != std::errc{}
        || numerator < 1 || numerator > largestNumerator
        || std::ranges::find(denominators, denominator) == denominators.end())
        return invalid("its time signature is not readable");
    header.timeSignature = {.numerator = numerator, .denominator = denominator};
    if (const auto keyscale = root["keyscale"].asString())
        header.key = parseKey(*keyscale);
    header.keySource = root["key_source"].asString().value_or("none");
    const auto bar = integerIn(root["start_bar"], -farthestBar, farthestBar);
    const auto offset = numberIn(root["start_beat_offset"], 0.0, longestBarQuarterNotes);
    if (!bar || !offset)
        return invalid("its bar position is missing or out of range");
    header.startBar = *bar;
    header.startBeatOffset = *offset;
    header.singleLine = root["single_line"].asBool().value_or(false);
    return {};
}

Result<void> readPlayed(const json::Value& played, std::vector<PlayedNote>& notes)
{
    for (std::size_t i = 0; i < played.size(); ++i)
    {
        const auto entry = played.at(i);
        const auto start = numberIn(entry["start_s"], 0.0, longestTakeSeconds);
        const auto end = numberIn(entry["end_s"], 0.0, longestTakeSeconds);
        const auto pitch = integerIn(entry["pitch"], 0, 127);
        const auto velocity = integerIn(entry["velocity"], 1, 127);
        if (!start || !end || !pitch || !velocity)
            return invalid("a played note lacks its times, pitch or velocity, or one is out of range");
        std::optional<double> bend;
        if (entry["bend_cents"].exists())
        {
            bend = numberIn(entry["bend_cents"], -widestBendCents, widestBendCents);
            if (!bend)
                return invalid("a played note's bend is out of range");
        }
        notes.push_back(
            {.startSeconds = *start, .endSeconds = *end, .pitch = *pitch, .velocity = *velocity, .bendCents = bend});
    }
    return {};
}

Result<void> readNotation(const json::Value& notation, Notation& out)
{
    if (integerIn(notation["divisions"], divisionsPerQuarter, divisionsPerQuarter) != divisionsPerQuarter)
        return invalid("its divisions are not 12 per quarter note");
    out.divisions = divisionsPerQuarter;
    out.swing = notation["swing"].asBool().value_or(false);
    const auto staves = notation["staves"];
    for (std::size_t i = 0; i < staves.size(); ++i)
    {
        const auto clef = valueOf(clefNames, staves.at(i).asString());
        if (!clef)
            return invalid("a staff's clef is unknown");
        out.staves.push_back(*clef);
    }
    const auto measures = notation["measures"];
    for (std::size_t i = 0; i < measures.size(); ++i)
    {
        const auto entry = measures.at(i);
        Measure measure;
        const auto number = integerIn(entry["number"], -farthestBar, farthestBar);
        if (!number)
            return invalid("a measure's number is missing or out of range");
        measure.number = *number;
        const auto grid = entry["grid_per_beat"];
        for (std::size_t g = 0; g < grid.size(); ++g)
        {
            const auto steps = integerIn(grid.at(g), 1, finestGrid);
            if (!steps)
                return invalid("a measure's grid is out of range");
            measure.gridPerBeat.push_back(*steps);
        }
        const auto events = entry["events"];
        for (std::size_t e = 0; e < events.size(); ++e)
        {
            auto event = readEvent(events.at(e));
            if (!event.ok())
                return event.error();
            measure.events.push_back(std::move(event).value());
        }
        out.measures.push_back(std::move(measure));
    }
    return {};
}

Result<Stats> readStats(const json::Value& stats)
{
    const auto count = integerIn(stats["note_count"], 0, mostNotes);
    const auto lowest = integerIn(stats["pitch_min"], 0, 127);
    const auto highest = integerIn(stats["pitch_max"], 0, 127);
    const auto polyphony = integerIn(stats["polyphony_max"], 0, mostNotes);
    const auto rate = numberIn(stats["notes_per_second"], 0.0, mostNotesPerSecond);
    if (!count || !lowest || !highest || !polyphony || !rate)
        return invalid("its statistics are missing or out of range");
    return Stats{.noteCount = *count,
                 .pitchMin = *lowest,
                 .pitchMax = *highest,
                 .polyphonyMax = *polyphony,
                 .notesPerSecond = *rate};
}
} // namespace

std::string toJson(const Notes& notes)
{
    const json::Writer writer;
    auto root = writer.root();
    const auto& header = notes.header;
    root.set("version", version)
        .set("take_id", header.takeId)
        .set("instrument", header.instrument)
        .set("part_name", header.partName)
        .set("gm_program", header.gmProgram)
        .set("bpm", header.bpm)
        .set("time_signature",
             std::to_string(header.timeSignature.numerator) + "/" + std::to_string(header.timeSignature.denominator))
        .set("key_source", header.keySource)
        .set("start_bar", header.startBar)
        .set("start_beat_offset", header.startBeatOffset)
        .set("single_line", header.singleLine);
    if (header.key)
        root.set("keyscale", keyName(*header.key));
    else
        root.setNull("keyscale");
    auto played = root.setArray("played");
    for (const auto& note : notes.played)
    {
        auto entry = played.appendObject();
        entry.set("start_s", note.startSeconds)
            .set("end_s", note.endSeconds)
            .set("pitch", note.pitch)
            .set("velocity", note.velocity);
        if (note.bendCents)
            entry.set("bend_cents", *note.bendCents);
    }
    auto notation = root.setObject("notation");
    notation.set("divisions", notes.notation.divisions).set("swing", notes.notation.swing);
    auto staves = notation.setArray("staves");
    for (const auto clef : notes.notation.staves)
        staves.append(nameOf(clefNames, clef));
    auto measures = notation.setArray("measures");
    for (const auto& measure : notes.notation.measures)
    {
        auto entry = measures.appendObject();
        entry.set("number", measure.number);
        auto grid = entry.setArray("grid_per_beat");
        for (const int steps : measure.gridPerBeat)
            grid.append(std::int64_t{steps});
        auto events = entry.setArray("events");
        for (const auto& event : measure.events)
            writeEvent(events.appendObject(), event);
    }
    root.setObject("stats")
        .set("note_count", notes.stats.noteCount)
        .set("pitch_min", notes.stats.pitchMin)
        .set("pitch_max", notes.stats.pitchMax)
        .set("polyphony_max", notes.stats.polyphonyMax)
        .set("notes_per_second", notes.stats.notesPerSecond);
    return writer.toString();
}

Result<Notes> notesFromJson(std::string_view text)
{
    const auto document = json::Document::parse(text);
    if (!document.ok())
        return invalid("it is not JSON");
    const auto root = document.value().root();
    if (root["version"].asInt64() != version)
        return invalid("its version is not 1");
    Notes notes;
    if (const auto header = readHeader(root, notes.header); !header.ok())
        return header.error();
    if (const auto played = readPlayed(root["played"], notes.played); !played.ok())
        return played.error();
    if (const auto notation = readNotation(root["notation"], notes.notation); !notation.ok())
        return notation.error();
    auto stats = readStats(root["stats"]);
    if (!stats.ok())
        return stats.error();
    notes.stats = stats.value();
    return notes;
}
} // namespace sideman::notation
