#include "NotesJson.h"

#include "common/Json.h"

#include <array>
#include <charconv>
#include <utility>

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

Result<Event> readEvent(const json::Value& entry)
{
    Event event;
    const auto voice = entry["voice"].asInt64();
    const auto staff = entry["staff"].asInt64();
    const auto onset = entry["onset_div"].asInt64();
    const auto duration = entry["duration_div"].asInt64();
    const auto tuplet = valueOf(tupletNames, entry["tuplet"].asString());
    if (!voice || !staff || !onset || !duration || !tuplet)
        return invalid("an event lacks its voice, staff, onset, duration or tuplet");
    event.voice = static_cast<int>(*voice);
    event.staff = static_cast<int>(*staff);
    event.onset = static_cast<int>(*onset);
    event.duration = static_cast<int>(*duration);
    event.tuplet = *tuplet;
    event.tieStart = entry["tie_start"].asBool().value_or(false);
    event.tieStop = entry["tie_stop"].asBool().value_or(false);
    event.wholeMeasureRest = entry["measure_rest"].asBool().value_or(false);
    const auto pitches = entry["pitches"];
    for (std::size_t i = 0; i < pitches.size(); ++i)
    {
        const auto pitch = pitches.at(i).asInt64();
        if (!pitch)
            return invalid("a pitch is not a number");
        event.pitches.push_back(static_cast<int>(*pitch));
    }
    return event;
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
    auto& header = notes.header;
    header.takeId = root["take_id"].asString().value_or("");
    header.instrument = root["instrument"].asString().value_or("");
    header.partName = root["part_name"].asString().value_or("");
    header.gmProgram = static_cast<int>(root["gm_program"].asInt64().value_or(0));
    header.bpm = root["bpm"].asNumber().value_or(0.0);
    const auto metre = root["time_signature"].asString().value_or("");
    const auto slash = metre.find('/');
    if (header.bpm <= 0.0 || slash == std::string::npos)
        return invalid("its tempo or time signature is missing");
    int numerator = 0;
    int denominator = 0;
    const auto* digits = metre.data();
    if (std::from_chars(digits, digits + slash, numerator).ec != std::errc{}
        || std::from_chars(digits + slash + 1, digits + metre.size(), denominator).ec != std::errc{} || numerator <= 0
        || denominator <= 0)
        return invalid("its time signature is not readable");
    header.timeSignature = {.numerator = numerator, .denominator = denominator};
    if (const auto keyscale = root["keyscale"].asString())
        header.key = parseKey(*keyscale);
    header.keySource = root["key_source"].asString().value_or("none");
    header.startBar = static_cast<int>(root["start_bar"].asInt64().value_or(1));
    header.startBeatOffset = root["start_beat_offset"].asNumber().value_or(0.0);
    header.singleLine = root["single_line"].asBool().value_or(false);
    const auto played = root["played"];
    for (std::size_t i = 0; i < played.size(); ++i)
    {
        const auto entry = played.at(i);
        const auto start = entry["start_s"].asNumber();
        const auto end = entry["end_s"].asNumber();
        const auto pitch = entry["pitch"].asInt64();
        const auto velocity = entry["velocity"].asInt64();
        if (!start || !end || !pitch || !velocity)
            return invalid("a played note lacks its times, pitch or velocity");
        notes.played.push_back({.startSeconds = *start,
                                .endSeconds = *end,
                                .pitch = static_cast<int>(*pitch),
                                .velocity = static_cast<int>(*velocity),
                                .bendCents = entry["bend_cents"].asNumber()});
    }
    const auto notation = root["notation"];
    notes.notation.divisions = static_cast<int>(notation["divisions"].asInt64().value_or(divisionsPerQuarter));
    notes.notation.swing = notation["swing"].asBool().value_or(false);
    const auto staves = notation["staves"];
    for (std::size_t i = 0; i < staves.size(); ++i)
    {
        const auto clef = valueOf(clefNames, staves.at(i).asString());
        if (!clef)
            return invalid("a staff's clef is unknown");
        notes.notation.staves.push_back(*clef);
    }
    const auto measures = notation["measures"];
    for (std::size_t i = 0; i < measures.size(); ++i)
    {
        const auto entry = measures.at(i);
        Measure measure;
        measure.number = static_cast<int>(entry["number"].asInt64().value_or(0));
        const auto grid = entry["grid_per_beat"];
        for (std::size_t g = 0; g < grid.size(); ++g)
            measure.gridPerBeat.push_back(static_cast<int>(grid.at(g).asInt64().value_or(0)));
        const auto events = entry["events"];
        for (std::size_t e = 0; e < events.size(); ++e)
        {
            auto event = readEvent(events.at(e));
            if (!event.ok())
                return event.error();
            measure.events.push_back(std::move(event).value());
        }
        notes.notation.measures.push_back(std::move(measure));
    }
    const auto stats = root["stats"];
    notes.stats = {.noteCount = static_cast<int>(stats["note_count"].asInt64().value_or(0)),
                   .pitchMin = static_cast<int>(stats["pitch_min"].asInt64().value_or(0)),
                   .pitchMax = static_cast<int>(stats["pitch_max"].asInt64().value_or(0)),
                   .polyphonyMax = static_cast<int>(stats["polyphony_max"].asInt64().value_or(0)),
                   .notesPerSecond = stats["notes_per_second"].asNumber().value_or(0.0)};
    return notes;
}
} // namespace sideman::notation
