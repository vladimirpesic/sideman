#include "Midi.h"

#include "Spelling.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <utility>

namespace sideman::notation
{
namespace
{
constexpr int ticksPerQuarter = 960;
constexpr int ticksPerDivision = ticksPerQuarter / divisionsPerQuarter;
constexpr double bendRangeCents = 200.0; // ±2 semitones
constexpr int bendCentre = 8192;
constexpr int bendMaximum = 16383;
constexpr std::uint8_t channel = 0; // channel 1

struct TimedEvent
{
    std::int64_t tick = 0;
    int order = 0; // at the same tick: note-offs and resets before set-ups before note-ons
    std::vector<std::uint8_t> bytes;
};

void variableLength(std::vector<std::uint8_t>& out, std::uint64_t value)
{
    std::array<std::uint8_t, 10> reversed{};
    std::size_t count = 0;
    reversed[count++] = static_cast<std::uint8_t>(value & 0x7FU);
    while ((value >>= 7U) != 0)
        reversed[count++] = static_cast<std::uint8_t>((value & 0x7FU) | 0x80U);
    while (count > 0)
        out.push_back(reversed[--count]);
}

void bigEndian(std::vector<std::uint8_t>& out, std::uint32_t value, int bytes)
{
    for (int shift = (bytes - 1) * 8; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>((value >> static_cast<unsigned>(shift)) & 0xFFU));
}

std::vector<std::uint8_t> meta(std::uint8_t type, const std::vector<std::uint8_t>& data)
{
    std::vector<std::uint8_t> bytes{0xFF, type};
    variableLength(bytes, data.size());
    bytes.insert(bytes.end(), data.begin(), data.end());
    return bytes;
}

std::vector<std::uint8_t> text(std::uint8_t type, const std::string& value)
{
    return meta(type, std::vector<std::uint8_t>(value.begin(), value.end()));
}

void appendTrack(std::vector<std::uint8_t>& file, std::vector<TimedEvent> events)
{
    std::ranges::stable_sort(events, [](const TimedEvent& a, const TimedEvent& b)
                             { return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; });
    std::vector<std::uint8_t> track;
    std::int64_t now = 0;
    for (const auto& event : events)
    {
        variableLength(track, static_cast<std::uint64_t>(std::max<std::int64_t>(0, event.tick - now)));
        now = std::max(now, event.tick);
        track.insert(track.end(), event.bytes.begin(), event.bytes.end());
    }
    variableLength(track, 0);
    const auto end = meta(0x2F, {});
    track.insert(track.end(), end.begin(), end.end());
    file.insert(file.end(), {'M', 'T', 'r', 'k'});
    bigEndian(file, static_cast<std::uint32_t>(track.size()), 4);
    file.insert(file.end(), track.begin(), track.end());
}

struct Sounding
{
    std::int64_t start = 0;
    std::int64_t end = 0;
    int pitch = 60;
    int velocity = 100;
    std::optional<double> bendCents;
};

// Swung 8ths go back to the triplet position for Quantised MIDI (the score writes them straight).
std::int64_t reswing(std::int64_t division)
{
    const auto start = (division / divisionsPerQuarter) * divisionsPerQuarter;
    const auto inside = division - start;
    constexpr std::int64_t straightOffbeat = 6;
    constexpr std::int64_t swungOffbeat = 8;
    const auto moved = inside <= straightOffbeat
                           ? inside * swungOffbeat / straightOffbeat
                           : swungOffbeat
                                 + ((inside - straightOffbeat) * (divisionsPerQuarter - swungOffbeat)
                                    / (divisionsPerQuarter - straightOffbeat));
    return start + moved;
}

// The played note nearest to a quantised one, for its velocity.
int velocityNear(const std::vector<PlayedNote>& played, int pitch, double seconds)
{
    int velocity = 100;
    double best = 1.0e9;
    for (const auto& note : played)
    {
        if (note.pitch == pitch && std::abs(note.startSeconds - seconds) < best)
        {
            best = std::abs(note.startSeconds - seconds);
            velocity = note.velocity;
        }
    }
    return velocity;
}

std::vector<Sounding> quantisedNotes(const Notes& notes)
{
    const auto& header = notes.header;
    const int length = std::max(1, header.timeSignature.numerator) * 4 * divisionsPerQuarter
                       / std::max(1, header.timeSignature.denominator);
    const std::int64_t offset = std::lround(header.startBeatOffset * divisionsPerQuarter);
    const double secondsPerDivision = 60.0 / header.bpm / divisionsPerQuarter;
    std::vector<Sounding> sounding;
    std::map<std::pair<int, int>, std::size_t> open; // (voice, pitch) → the note a tie continues
    for (std::size_t m = 0; m < notes.notation.measures.size(); ++m)
    {
        for (const auto& event : notes.notation.measures[m].events)
        {
            if (event.rest())
                continue;
            auto from = (static_cast<std::int64_t>(m) * length) + event.onset;
            auto to = from + event.duration;
            if (notes.notation.swing)
            {
                from = reswing(from);
                to = reswing(to);
            }
            for (const int pitch : event.pitches)
            {
                const auto key = std::pair{event.voice, pitch};
                if (event.tieStop && open.contains(key))
                {
                    sounding[open[key]].end = (to - offset) * ticksPerDivision;
                }
                else
                {
                    const double seconds = static_cast<double>(from - offset) * secondsPerDivision;
                    sounding.push_back({.start = (from - offset) * ticksPerDivision,
                                        .end = (to - offset) * ticksPerDivision,
                                        .pitch = pitch,
                                        .velocity = velocityNear(notes.played, pitch, seconds),
                                        .bendCents = std::nullopt});
                }
                if (event.tieStart)
                    open[key] = event.tieStop && open.contains(key) ? open[key] : sounding.size() - 1;
                else
                    open.erase(key);
            }
        }
    }
    return sounding;
}

std::vector<Sounding> playedNotes(const Notes& notes)
{
    const double ticksPerSecond = notes.header.bpm / 60.0 * ticksPerQuarter;
    std::vector<Sounding> sounding;
    sounding.reserve(notes.played.size());
    for (const auto& note : notes.played)
    {
        sounding.push_back({.start = std::llround(note.startSeconds * ticksPerSecond),
                            .end = std::llround(note.endSeconds * ticksPerSecond),
                            .pitch = note.pitch,
                            .velocity = note.velocity,
                            .bendCents = note.bendCents});
    }
    return sounding;
}

std::uint8_t dataByte(int value)
{
    constexpr int dataMaximum = 127;
    return static_cast<std::uint8_t>(std::clamp(value, 0, dataMaximum));
}
} // namespace

std::vector<std::uint8_t> writeMidi(const Notes& notes, const MidiOptions& options)
{
    const auto& header = notes.header;
    std::vector<std::uint8_t> file{'M', 'T', 'h', 'd'};
    bigEndian(file, 6, 4);
    bigEndian(file, 1, 2); // type 1
    bigEndian(file, 2, 2); // conductor and part
    bigEndian(file, ticksPerQuarter, 2);

    // The conductor: tempo, time signature, key signature, marker.
    std::vector<TimedEvent> conductor;
    const auto microseconds = static_cast<std::uint32_t>(std::lround(60'000'000.0 / header.bpm));
    std::vector<std::uint8_t> tempo;
    bigEndian(tempo, microseconds, 3);
    conductor.push_back({.tick = 0, .order = 0, .bytes = meta(0x51, tempo)});
    const auto denominatorPower = static_cast<std::uint8_t>(
        std::lround(std::log2(static_cast<double>(std::max(1, header.timeSignature.denominator)))));
    conductor.push_back({.tick = 0,
                         .order = 0,
                         .bytes = meta(0x58, {dataByte(header.timeSignature.numerator), denominatorPower, 24, 8})});
    if (header.key)
    {
        conductor.push_back(
            {.tick = 0,
             .order = 0,
             .bytes = meta(0x59, {static_cast<std::uint8_t>(static_cast<std::int8_t>(fifthsOf(*header.key))),
                                  static_cast<std::uint8_t>(header.key->minor ? 1 : 0)})});
    }
    conductor.push_back(
        {.tick = 0, .order = 0, .bytes = text(0x06, "Sideman take " + std::to_string(options.takeNumber))});
    appendTrack(file, conductor);

    // The part.
    std::vector<TimedEvent> part;
    part.push_back({.tick = 0, .order = 0, .bytes = text(0x03, header.partName)});
    part.push_back(
        {.tick = 0, .order = 0, .bytes = {static_cast<std::uint8_t>(0xC0U | channel), dataByte(header.gmProgram)}});
    const bool bends = options.pitchBends && header.singleLine && !options.quantised;
    if (bends)
    {
        // RPN 0 (pitch-bend sensitivity) = 2 semitones, then the RPN is closed; one controller message per event.
        const auto cc = static_cast<std::uint8_t>(0xB0U | channel);
        // Controller and value pairs.
        constexpr std::array<std::uint8_t, 12> rpn{101, 0, 100, 0, 6, 2, 38, 0, 101, 127, 100, 127};
        for (std::size_t i = 0; i < rpn.size(); i += 2)
            part.push_back({.tick = 0, .order = 1, .bytes = {cc, rpn[i], rpn[i + 1]}});
    }
    const auto sounding = options.quantised ? quantisedNotes(notes) : playedNotes(notes);
    for (const auto& note : sounding)
    {
        if (note.end <= note.start)
            continue;
        if (bends && note.bendCents)
        {
            const int value =
                std::clamp(bendCentre + static_cast<int>(std::lround(*note.bendCents / bendRangeCents * bendCentre)), 0,
                           bendMaximum);
            part.push_back(
                {.tick = note.start,
                 .order = 1,
                 .bytes = {static_cast<std::uint8_t>(0xE0U | channel), static_cast<std::uint8_t>(value & 0x7F),
                           static_cast<std::uint8_t>((value >> 7) & 0x7F)}});
            part.push_back({.tick = note.end,
                            .order = 0,
                            .bytes = {static_cast<std::uint8_t>(0xE0U | channel), 0, 64}}); // back to the centre
        }
        part.push_back({.tick = note.start,
                        .order = 2,
                        .bytes = {static_cast<std::uint8_t>(0x90U | channel), dataByte(note.pitch),
                                  dataByte(std::max(1, note.velocity))}});
        part.push_back({.tick = note.end,
                        .order = 0,
                        .bytes = {static_cast<std::uint8_t>(0x80U | channel), dataByte(note.pitch), 0}});
    }
    appendTrack(file, part);
    return file;
}
} // namespace sideman::notation
