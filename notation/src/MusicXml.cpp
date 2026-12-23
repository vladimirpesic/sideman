#include "MusicXml.h"

#include "Spelling.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>

namespace sideman::notation
{
namespace
{
constexpr int maximumMidiProgram = 127;

std::string escaped(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (const char c : text)
    {
        switch (c)
        {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        default:
            out += c;
        }
    }
    return out;
}

// Integers as text without locale (the notation rules).
std::string number(int value)
{
    return std::to_string(value);
}

std::string tempoText(double bpm)
{
    const auto rounded = std::lround(bpm * 100.0);
    const auto whole = rounded / 100;
    const auto hundredths = rounded % 100;
    if (hundredths == 0)
        return std::to_string(whole);
    return std::to_string(whole) + "." + (hundredths < 10 ? "0" : "") + std::to_string(hundredths);
}

struct NoteType
{
    std::string_view type;
    int dots = 0;
};

// The written value of a duration: plain values, or 8th and quarter triplets (3 in the time of 2).
NoteType noteType(int duration, bool triplet)
{
    if (triplet)
        return duration >= 2 * 4 ? NoteType{.type = "quarter", .dots = 0} : NoteType{.type = "eighth", .dots = 0};
    static constexpr std::array<std::pair<int, NoteType>, 9> values{{
        {72, {.type = "whole", .dots = 1}},
        {48, {.type = "whole", .dots = 0}},
        {36, {.type = "half", .dots = 1}},
        {24, {.type = "half", .dots = 0}},
        {18, {.type = "quarter", .dots = 1}},
        {12, {.type = "quarter", .dots = 0}},
        {9, {.type = "eighth", .dots = 1}},
        {6, {.type = "eighth", .dots = 0}},
        {3, {.type = "16th", .dots = 0}},
    }};
    for (const auto& [length, type] : values)
    {
        if (duration == length)
            return type;
    }
    return {.type = "16th", .dots = 0};
}

std::string_view accidentalName(int alter)
{
    switch (alter)
    {
    case -2:
        return "flat-flat";
    case -1:
        return "flat";
    case 1:
        return "sharp";
    case 2:
        return "double-sharp";
    default:
        return "natural";
    }
}

struct ClefSign
{
    std::string_view sign;
    int line = 2;
    bool octaveDown = false;
};

ClefSign clefSign(Clef clef)
{
    switch (clef)
    {
    case Clef::bass:
        return {.sign = "F", .line = 4, .octaveDown = false};
    case Clef::bassOctaveDown:
        return {.sign = "F", .line = 4, .octaveDown = true};
    case Clef::trebleOctaveDown:
        return {.sign = "G", .line = 2, .octaveDown = true};
    case Clef::treble:
        break;
    }
    return {.sign = "G", .line = 2, .octaveDown = false};
}

int measureLength(const TimeSignature& signature)
{
    return std::max(1, signature.numerator) * 4 * divisionsPerQuarter / std::max(1, signature.denominator);
}

void writeAttributes(std::string& xml, const Notes& notes)
{
    const auto& header = notes.header;
    xml += "      <attributes>\n        <divisions>" + number(notes.notation.divisions) + "</divisions>\n";
    if (header.key)
    {
        xml += "        <key><fifths>" + number(fifthsOf(*header.key)) + "</fifths><mode>"
               + (header.key->minor ? "minor" : "major") + "</mode></key>\n";
    }
    xml += "        <time><beats>" + number(header.timeSignature.numerator) + "</beats><beat-type>"
           + number(header.timeSignature.denominator) + "</beat-type></time>\n";
    const auto staves = notes.notation.staves.size();
    if (staves > 1)
        xml += "        <staves>" + number(static_cast<int>(staves)) + "</staves>\n";
    for (std::size_t i = 0; i < staves; ++i)
    {
        const auto clef = clefSign(notes.notation.staves[i]);
        xml += staves > 1 ? "        <clef number=\"" + number(static_cast<int>(i) + 1) + "\">" : "        <clef>";
        xml += "<sign>" + std::string(clef.sign) + "</sign><line>" + number(clef.line) + "</line>";
        if (clef.octaveDown)
            xml += "<clef-octave-change>-1</clef-octave-change>";
        xml += "</clef>\n";
    }
    xml += "      </attributes>\n";
}

void writeDirections(std::string& xml, const Notes& notes)
{
    const auto tempo = tempoText(notes.header.bpm);
    xml += "      <direction placement=\"above\">\n        <direction-type><metronome><beat-unit>quarter</beat-unit>"
           "<per-minute>"
           + tempo + "</per-minute></metronome></direction-type>\n        <sound tempo=\"" + tempo
           + "\"/>\n      </direction>\n";
    if (notes.notation.swing)
        xml += "      <direction placement=\"above\">\n        <direction-type><words>Swing</words></direction-type>\n"
               "      </direction>\n";
}

// The accidentals shown in one measure: a written alteration holds for its letter and octave to the bar line.
class Accidentals
{
public:
    explicit Accidentals(std::optional<Key> keyOfScore)
        : key(keyOfScore)
    {
    }

    // The accidental to show for a note, if any; a tied continuation shows none.
    std::optional<int> shown(const Spelling& spelling, int staff, bool tiedFromBefore)
    {
        const auto slot = std::make_tuple(staff, spelling.step, spelling.octave);
        const auto current = held.contains(slot) ? held[slot] : signatureAlter(spelling.step, key);
        held[slot] = spelling.alter;
        if (tiedFromBefore || current == spelling.alter)
            return std::nullopt;
        return spelling.alter;
    }

private:
    std::optional<Key> key;
    std::map<std::tuple<int, char, int>, int> held;
};

// <voice>, <type> and <dot>s of a written value (a whole-measure rest has no type).
std::string voiceAndType(const Event& event)
{
    std::string text = "        <voice>" + number(event.voice) + "</voice>\n";
    if (event.wholeMeasureRest)
        return text;
    const auto type = noteType(event.duration, event.tuplet != Tuplet::none);
    text += "        <type>" + std::string(type.type) + "</type>\n";
    for (int dot = 0; dot < type.dots; ++dot)
        text += "        <dot/>\n";
    return text;
}

// <time-modification>, <staff> and <notations> (ties, and the tuplet bracket on the first note of a chord).
std::string ending(const Event& event, bool grandStaff, bool firstOfChord)
{
    std::string text;
    if (event.tuplet != Tuplet::none)
    {
        text += "        <time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes>"
                "</time-modification>\n";
    }
    if (grandStaff)
        text += "        <staff>" + number(event.staff) + "</staff>\n";
    std::string notations;
    if (!event.rest() && event.tieStop)
        notations += R"(<tied type="stop"/>)";
    if (!event.rest() && event.tieStart)
        notations += R"(<tied type="start"/>)";
    const bool opens = event.tuplet == Tuplet::start || event.tuplet == Tuplet::single;
    const bool closes = event.tuplet == Tuplet::stop || event.tuplet == Tuplet::single;
    if (firstOfChord && opens)
        notations += R"(<tuplet type="start" bracket="yes"/>)";
    if (firstOfChord && closes)
        notations += R"(<tuplet type="stop"/>)";
    if (!notations.empty())
        text += "        <notations>" + notations + "</notations>\n";
    return text;
}

void writeRest(std::string& xml, const Event& event, bool grandStaff)
{
    xml += "      <note>\n";
    xml += event.wholeMeasureRest ? "        <rest measure=\"yes\"/>\n" : "        <rest/>\n";
    xml += "        <duration>" + number(event.duration) + "</duration>\n";
    xml += voiceAndType(event) + ending(event, grandStaff, true) + "      </note>\n";
}

void writePitches(std::string& xml, const Event& event, bool grandStaff, std::optional<Key> key,
                  Accidentals& accidentals)
{
    for (std::size_t i = 0; i < event.pitches.size(); ++i)
    {
        const auto spelling = spell(event.pitches[i], key);
        xml += "      <note>\n";
        if (i > 0)
            xml += "        <chord/>\n";
        xml += "        <pitch><step>" + std::string(1, spelling.step) + "</step>";
        if (spelling.alter != 0)
            xml += "<alter>" + number(spelling.alter) + "</alter>";
        xml += "<octave>" + number(spelling.octave) + "</octave></pitch>\n";
        xml += "        <duration>" + number(event.duration) + "</duration>\n";
        if (event.tieStop)
            xml += "        <tie type=\"stop\"/>\n";
        if (event.tieStart)
            xml += "        <tie type=\"start\"/>\n";
        xml += voiceAndType(event);
        if (const auto accidental = accidentals.shown(spelling, event.staff, event.tieStop))
            xml += "        <accidental>" + std::string(accidentalName(*accidental)) + "</accidental>\n";
        xml += ending(event, grandStaff, i == 0) + "      </note>\n";
    }
}

void writeEvent(std::string& xml, const Event& event, bool grandStaff, std::optional<Key> key, Accidentals& accidentals)
{
    if (event.rest())
        writeRest(xml, event, grandStaff);
    else
        writePitches(xml, event, grandStaff, key, accidentals);
}
} // namespace

std::string writeMusicXml(const Notes& notes, const ScoreOptions& options)
{
    const auto& header = notes.header;
    std::string xml;
    xml += R"(<?xml version="1.0" encoding="UTF-8" standalone="no"?>)"
           "\n"
           R"(<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" )"
           R"("http://www.musicxml.org/dtds/partwise.dtd">)"
           "\n";
    xml += "<score-partwise version=\"4.0\">\n";
    xml += "  <work><work-title>" + escaped(options.instrumentName) + " (Sideman take " + number(options.takeNumber)
           + ")</work-title></work>\n";
    xml += "  <identification>\n    <encoding>\n      <software>" + escaped(options.software) + "</software>\n";
    if (!options.encodingDate.empty())
        xml += "      <encoding-date>" + escaped(options.encodingDate) + "</encoding-date>\n";
    xml += "    </encoding>\n  </identification>\n";
    xml += "  <part-list>\n    <score-part id=\"P1\">\n      <part-name>" + escaped(header.partName)
           + "</part-name>\n      <score-instrument id=\"P1-I1\"><instrument-name>" + escaped(header.partName)
           + "</instrument-name></score-instrument>\n      <midi-instrument id=\"P1-I1\"><midi-channel>1"
             "</midi-channel><midi-program>"
           + number(std::clamp(header.gmProgram, 0, maximumMidiProgram) + 1)
           + "</midi-program></midi-instrument>\n    </score-part>\n  </part-list>\n";
    xml += "  <part id=\"P1\">\n";
    const bool grandStaff = notes.notation.staves.size() > 1;
    const int length = measureLength(header.timeSignature);
    for (std::size_t m = 0; m < notes.notation.measures.size(); ++m)
    {
        const auto& measure = notes.notation.measures[m];
        xml += "    <measure number=\"" + number(measure.number) + "\">\n";
        if (m == 0)
        {
            writeAttributes(xml, notes);
            writeDirections(xml, notes);
        }
        Accidentals accidentals(header.key);
        std::optional<std::pair<int, int>> voice;
        for (const auto& event : measure.events)
        {
            const std::pair current{event.staff, event.voice};
            // Each voice fills the measure; the next one starts again from its beginning.
            if (voice && *voice != current)
                xml += "      <backup><duration>" + number(length) + "</duration></backup>\n";
            voice = current;
            writeEvent(xml, event, grandStaff, header.key, accidentals);
        }
        xml += "    </measure>\n";
    }
    xml += "  </part>\n</score-partwise>\n";
    return xml;
}
} // namespace sideman::notation
