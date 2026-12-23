#include "Quantiser.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <set>

namespace sideman::notation
{
namespace
{
constexpr int quarter = divisionsPerQuarter;
constexpr int whole = 4 * quarter;
constexpr int straightStep = 3; // a 16th
constexpr int tripletStep = 4;  // an 8th-note triplet
constexpr int middleC = 60;
constexpr int octave = 12;
constexpr double fitShare = 0.9;
constexpr int minimumSwingNotes = 4;

// Three ledger lines above and below each staff (plan §8.10.5).
constexpr int trebleLowest = 53;  // F3
constexpr int trebleHighest = 88; // E6
constexpr int bassLowest = 33;    // A1
constexpr int bassHighest = 67;   // G4

// The note values a score writes, in divisions: dotted whole, whole, dotted half, half, dotted quarter, quarter.
constexpr std::array<int, 8> standardValues{72, 48, 36, 24, 18, 12, 9, 6};

// How a metre is counted: the beat (placement of long notes) and the grid unit (the span whose grid is chosen).
struct Metre
{
    int measure = whole;
    int beat = quarter;
    int unit = quarter;
    int beatsPerMeasure = 4;
    bool triplets = true; // 8th-note triplets are possible (simple metres in quarters or halves)
};

Metre metreOf(const TimeSignature& signature)
{
    Metre metre;
    const int numerator = std::max(1, signature.numerator);
    const int denominator = std::max(1, signature.denominator);
    metre.measure = numerator * whole / denominator;
    const bool compound = denominator == 8 && numerator % 3 == 0 && numerator > 3;
    if (compound)
    {
        metre.beat = 3 * whole / denominator; // a dotted quarter
        metre.unit = metre.beat;
        metre.triplets = false;
    }
    else if (denominator >= 8)
    {
        metre.beat = whole / denominator;
        metre.unit = metre.beat;
        metre.triplets = false;
    }
    else
    {
        metre.beat = whole / denominator;
        metre.unit = quarter;
    }
    metre.beatsPerMeasure = std::max(1, metre.measure / metre.beat);
    return metre;
}

struct Quantised
{
    int onset = 0;
    int end = 0;
    int pitch = 0;
    int velocity = 0;
};

struct Chord
{
    int onset = 0;
    int end = 0;
    std::vector<int> pitches;
};

int floorDiv(int value, int divisor)
{
    return static_cast<int>(std::floor(static_cast<double>(value) / divisor));
}

double distanceToGrid(double position, int step)
{
    const double remainder = std::fmod(position, step);
    return std::min(remainder, step - remainder);
}

// Swung 8ths written straight: positions within each quarter move from the triplet grid to the straight one.
double straighten(double position)
{
    const double start = std::floor(position / quarter) * quarter;
    const double inside = position - start;
    constexpr double swungOffbeat = 8.0;
    constexpr double straightOffbeat = 6.0;
    const double moved =
        inside <= swungOffbeat
            ? inside * straightOffbeat / swungOffbeat
            : straightOffbeat + ((inside - swungOffbeat) * (quarter - straightOffbeat) / (quarter - swungOffbeat));
    return start + moved;
}

// The grid step of every unit (by its index from the first measure's start): 16ths, or triplets where they fit
// better by more than the penalty.
std::map<int, int> chooseGrid(const std::vector<double>& onsets, const Metre& metre, bool swing)
{
    std::map<int, std::vector<double>> byUnit;
    for (const double onset : onsets)
        byUnit[static_cast<int>(std::floor(onset / metre.unit))].push_back(onset);
    std::map<int, int> steps;
    for (const auto& [unit, inUnit] : byUnit)
    {
        int step = straightStep;
        if (metre.triplets && !swing)
        {
            double straight = 0.0;
            double triplet = 0.0;
            for (const double onset : inUnit)
            {
                straight += distanceToGrid(onset, straightStep);
                triplet += distanceToGrid(onset, tripletStep) + tripletPenalty;
            }
            if (triplet < straight)
                step = tripletStep;
        }
        steps[unit] = step;
    }
    return steps;
}

int stepAt(const std::map<int, int>& steps, int position, const Metre& metre)
{
    const auto found = steps.find(floorDiv(position, metre.unit));
    return found == steps.end() ? straightStep : found->second;
}

int snap(double position, const std::map<int, int>& steps, const Metre& metre)
{
    const int unit = static_cast<int>(std::floor(position / metre.unit));
    const auto found = steps.find(unit);
    const int step = found == steps.end() ? straightStep : found->second;
    const double start = static_cast<double>(unit) * metre.unit;
    return static_cast<int>(start + (std::round((position - start) / step) * step));
}

// Off-beat 8ths mostly at the triplet position (plan §8.10.5).
bool swung(const std::vector<double>& onsets, const Metre& metre)
{
    if (!metre.triplets)
        return false;
    int offbeats = 0;
    int atTriplet = 0;
    for (const double onset : onsets)
    {
        const double inside = std::fmod(onset, quarter);
        constexpr double low = 4.5;
        constexpr double high = 9.5;
        if (inside < low || inside >= high)
            continue;
        ++offbeats;
        constexpr double straightOffbeat = 6.0;
        constexpr double swungOffbeat = 8.0;
        if (std::abs(inside - swungOffbeat) < std::abs(inside - straightOffbeat))
            ++atTriplet;
    }
    return offbeats >= minimumSwingNotes && static_cast<double>(atTriplet) >= swingShare * offbeats;
}

// Notes that overlap within a voice are cut at the next onset.
void cutOverlaps(std::vector<Chord>& chords)
{
    std::ranges::sort(chords, {}, &Chord::onset);
    for (std::size_t i = 0; i + 1 < chords.size(); ++i)
        chords[i].end = std::min(chords[i].end, chords[i + 1].onset);
    std::erase_if(chords, [](const Chord& chord) { return chord.end <= chord.onset; });
}

// One voice for single-line parts: at each onset the loudest note, cut at the next onset.
std::vector<Chord> singleLine(std::vector<Quantised> notes)
{
    std::ranges::sort(notes, [](const Quantised& a, const Quantised& b)
                      { return a.onset != b.onset ? a.onset < b.onset : a.velocity > b.velocity; });
    std::vector<Chord> line;
    for (const auto& note : notes)
    {
        if (!line.empty() && line.back().onset == note.onset)
            continue;
        line.push_back({.onset = note.onset, .end = note.end, .pitches = {note.pitch}});
    }
    cutOverlaps(line);
    return line;
}

// Chords for chordal parts (plan §8.10.5): notes with the same onset form a chord; a note sustaining at least one beat
// past the next onset moves to voice 2 when voice 2 is free, else it is cut at that onset.
std::pair<std::vector<Chord>, std::vector<Chord>> chordalVoices(const std::vector<Quantised>& notes, int beat)
{
    std::map<int, std::vector<Quantised>> byOnset;
    for (const auto& note : notes)
        byOnset[note.onset].push_back(note);
    std::vector<Chord> first;
    std::vector<Chord> second;
    int secondFreeFrom = 0;
    for (auto it = byOnset.begin(); it != byOnset.end(); ++it)
    {
        const auto next = std::next(it);
        const int nextOnset = next == byOnset.end() ? std::numeric_limits<int>::max() : next->first;
        Chord main{.onset = it->first, .end = it->first, .pitches = {}};
        Chord held{.onset = it->first, .end = it->first, .pitches = {}};
        for (const auto& note : it->second)
        {
            const bool sustains = nextOnset != std::numeric_limits<int>::max() && note.end >= nextOnset + beat;
            if (sustains && it->first >= secondFreeFrom)
            {
                held.pitches.push_back(note.pitch);
                held.end = std::max(held.end, note.end);
            }
            else
            {
                main.pitches.push_back(note.pitch);
                main.end = std::max(main.end, std::min(note.end, nextOnset));
            }
        }
        if (!held.pitches.empty())
        {
            std::ranges::sort(held.pitches);
            second.push_back(held);
            secondFreeFrom = held.end;
        }
        if (!main.pitches.empty())
        {
            std::ranges::sort(main.pitches);
            first.push_back(main);
        }
    }
    cutOverlaps(first);
    cutOverlaps(second);
    return {first, second};
}

// The longest whole-beat span a note may take from `beatIndex`: a standard value that starts on a multiple of its own
// length in beats (so in 4/4 a half note starts on beat 1 or 3) and stays inside the measure.
int beatSpan(int beatIndex, int availableBeats, const Metre& metre)
{
    for (int beats = std::min(availableBeats, metre.beatsPerMeasure - beatIndex); beats > 1; --beats)
    {
        const int length = beats * metre.beat;
        if (std::ranges::find(standardValues, length) != standardValues.end() && beatIndex % beats == 0)
            return beats;
    }
    return 1;
}

struct Piece
{
    int onset = 0;
    int duration = 0;
    bool triplet = false;
};

// Standard values for [start, end) inside a measure (measure-local divisions), showing the beat.
std::vector<Piece> decompose(int start, int end, int measureStart, const Metre& metre, const std::map<int, int>& steps)
{
    std::vector<Piece> pieces;
    int at = start;
    while (at < end)
    {
        if (at % metre.beat == 0 && end - at >= metre.beat)
        {
            const int beats = beatSpan(at / metre.beat, (end - at) / metre.beat, metre);
            const int length = beats * metre.beat;
            if (beats > 1 || std::ranges::find(standardValues, length) != standardValues.end())
            {
                pieces.push_back({.onset = at, .duration = length, .triplet = false});
                at += length;
                continue;
            }
        }
        const int unitStart = floorDiv(at, metre.unit) * metre.unit;
        const int unitEnd = unitStart + metre.unit;
        const int chunk = std::min(end, unitEnd) - at;
        const int inside = at - unitStart;
        const int step = stepAt(steps, measureStart + at, metre);
        int value = 0;
        bool triplet = false;
        if (inside == 0 && chunk == metre.unit && metre.unit == quarter)
        {
            value = quarter;
        }
        else if (step == tripletStep)
        {
            triplet = true;
            constexpr int quarterTriplet = 2 * tripletStep;
            value = chunk >= quarterTriplet && inside % quarterTriplet == 0 ? quarterTriplet : tripletStep;
        }
        else
        {
            constexpr int dottedEighth = 9;
            constexpr int eighth = 6;
            constexpr int quarterInCompound = 12;
            if (metre.unit > quarter && inside == 0 && chunk >= quarterInCompound)
                value = quarterInCompound;
            else if (inside == 0 && chunk >= dottedEighth && chunk < metre.unit)
                value = dottedEighth;
            else if (inside % eighth == 0 && chunk >= eighth)
                value = eighth;
            else
                value = straightStep;
            value = std::min(value, chunk);
        }
        pieces.push_back({.onset = at, .duration = value, .triplet = triplet});
        at += value;
    }
    return pieces;
}

// Triplet groups: each unit's triplet pieces start, continue and stop a tuplet.
void markTuplets(std::vector<Event>& events, const Metre& metre)
{
    std::map<int, std::vector<Event*>> byUnit;
    for (auto& event : events)
    {
        if (event.tuplet != Tuplet::none)
            byUnit[floorDiv(event.onset, metre.unit)].push_back(&event);
    }
    for (auto& [unit, group] : byUnit)
    {
        for (auto* event : group)
            event->tuplet = Tuplet::middle;
        if (group.size() == 1)
        {
            group.front()->tuplet = Tuplet::single;
            continue;
        }
        group.front()->tuplet = Tuplet::start;
        group.back()->tuplet = Tuplet::stop;
    }
}

struct VoiceOf
{
    int voice = 1;
    int staff = 1;
};

// The written values of [from, to) in one measure: a chord's (tied where it continues) or a rest's.
void emitPieces(std::vector<Event>& written, int from, int to, int measureStart, const Chord* chord, VoiceOf where,
                const Metre& metre, const std::map<int, int>& steps)
{
    const auto pieces = decompose(from - measureStart, to - measureStart, measureStart, metre, steps);
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        Event event{.voice = where.voice,
                    .staff = where.staff,
                    .onset = pieces[i].onset,
                    .duration = pieces[i].duration,
                    .pitches = chord != nullptr ? chord->pitches : std::vector<int>{},
                    .tieStart = false,
                    .tieStop = false,
                    .tuplet = pieces[i].triplet ? Tuplet::middle : Tuplet::none,
                    .wholeMeasureRest = false};
        if (chord != nullptr)
        {
            event.tieStop = i > 0 || chord->onset < from;
            event.tieStart = i + 1 < pieces.size() || chord->end > to;
        }
        written.push_back(event);
    }
}

// One measure of one voice: its chords and the rests between them.
std::vector<Event> measureOfVoice(const std::vector<Chord>& inMeasure, int measureStart, VoiceOf where,
                                  const Metre& metre, const std::map<int, int>& steps)
{
    const int measureEnd = measureStart + metre.measure;
    std::vector<Event> written;
    int at = measureStart;
    for (const auto& chord : inMeasure)
    {
        const int from = std::max(chord.onset, measureStart);
        const int to = std::min(chord.end, measureEnd);
        if (from > at)
            emitPieces(written, at, from, measureStart, nullptr, where, metre, steps);
        emitPieces(written, from, to, measureStart, &chord, where, metre, steps);
        at = to;
    }
    if (at < measureEnd)
        emitPieces(written, at, measureEnd, measureStart, nullptr, where, metre, steps);
    markTuplets(written, metre);
    return written;
}

// One voice of one staff across the measures: its notes split at bar lines and beats, rests in the gaps; a voice that
// is always written gets a whole-measure rest where it has nothing.
void writeVoice(const std::vector<Chord>& chords, VoiceOf where, bool always, const Metre& metre,
                const std::map<int, int>& steps, std::vector<Measure>& measures)
{
    for (std::size_t m = 0; m < measures.size(); ++m)
    {
        const int measureStart = static_cast<int>(m) * metre.measure;
        std::vector<Chord> inMeasure;
        std::ranges::copy_if(chords, std::back_inserter(inMeasure), [&](const Chord& chord)
                             { return chord.end > measureStart && chord.onset < measureStart + metre.measure; });
        if (inMeasure.empty() && !always)
            continue;
        auto& events = measures[m].events;
        if (inMeasure.empty())
        {
            events.push_back({.voice = where.voice,
                              .staff = where.staff,
                              .onset = 0,
                              .duration = metre.measure,
                              .pitches = {},
                              .tieStart = false,
                              .tieStop = false,
                              .tuplet = Tuplet::none,
                              .wholeMeasureRest = true});
            continue;
        }
        const auto written = measureOfVoice(inMeasure, measureStart, where, metre, steps);
        events.insert(events.end(), written.begin(), written.end());
    }
}

int median(std::vector<int> values)
{
    if (values.empty())
        return middleC;
    std::ranges::sort(values);
    return values[values.size() / 2];
}

// The notes of each staff: everything on one staff, or on a grand staff split at middle C, where a chord stays on one
// staff unless it spans more than an octave.
std::vector<std::vector<Quantised>> distribute(const std::map<int, std::vector<Quantised>>& byOnset, std::size_t staves)
{
    std::vector<std::vector<Quantised>> byStaff(staves);
    for (const auto& [onset, chord] : byOnset)
    {
        if (staves == 1)
        {
            byStaff[0].insert(byStaff[0].end(), chord.begin(), chord.end());
            continue;
        }
        const auto [low, high] = std::ranges::minmax_element(chord, {}, &Quantised::pitch);
        const bool split = high->pitch - low->pitch > octave;
        std::vector<int> pitches;
        pitches.reserve(chord.size());
        for (const auto& note : chord)
            pitches.push_back(note.pitch);
        const std::size_t together = median(pitches) >= middleC ? 0U : 1U;
        for (const auto& note : chord)
        {
            const std::size_t own = note.pitch >= middleC ? 0U : 1U;
            byStaff[split ? own : together].push_back(note);
        }
    }
    return byStaff;
}
} // namespace

std::vector<Clef> stavesFor(const std::string& instrument, const std::vector<PlayedNote>& played)
{
    if (instrument == "bass")
        return {Clef::bassOctaveDown};
    if (instrument == "guitar")
        return {Clef::trebleOctaveDown};
    if (instrument == "keyboard")
        return {Clef::treble, Clef::bass};
    std::vector<int> pitches;
    pitches.reserve(played.size());
    for (const auto& note : played)
        pitches.push_back(note.pitch);
    const bool treble = median(pitches) >= middleC;
    const int lowest = treble ? trebleLowest : bassLowest;
    const int highest = treble ? trebleHighest : bassHighest;
    const auto fitting = std::ranges::count_if(pitches, [&](int pitch) { return pitch >= lowest && pitch <= highest; });
    if (pitches.empty() || static_cast<double>(fitting) >= fitShare * static_cast<double>(pitches.size()))
        return {treble ? Clef::treble : Clef::bass};
    return {Clef::treble, Clef::bass};
}

Notation quantise(const TakeHeader& header, const std::vector<PlayedNote>& played)
{
    Notation notation;
    notation.staves = stavesFor(header.instrument, played);
    const auto metre = metreOf(header.timeSignature);
    const double divisionsPerSecond = header.bpm / 60.0 * quarter;
    const double offset = header.startBeatOffset * quarter;

    // Positions in divisions from the first measure's start.
    std::vector<double> onsets;
    onsets.reserve(played.size());
    for (const auto& note : played)
        onsets.push_back(offset + (note.startSeconds * divisionsPerSecond));
    notation.swing = swung(onsets, metre);
    const auto position = [&](double seconds)
    {
        const double raw = offset + (seconds * divisionsPerSecond);
        return notation.swing ? straighten(raw) : raw;
    };
    std::vector<double> gridOnsets;
    gridOnsets.reserve(played.size());
    for (const auto& note : played)
        gridOnsets.push_back(position(note.startSeconds));
    const auto steps = chooseGrid(gridOnsets, metre, notation.swing);

    // Notes on the grid, each at least one grid step long, on their staff.
    std::map<int, std::vector<Quantised>> byOnset;
    int last = 0;
    for (const auto& note : played)
    {
        const int onset = snap(position(note.startSeconds), steps, metre);
        const int step = stepAt(steps, onset, metre);
        const int end = std::max(onset + step, snap(position(note.endSeconds), steps, metre));
        byOnset[onset].push_back({.onset = onset, .end = end, .pitch = note.pitch, .velocity = note.velocity});
        last = std::max(last, end);
    }
    const auto byStaff = distribute(byOnset, notation.staves.size());

    // Measures from the take's start bar to the last note.
    const int measureCount = std::max(1, (std::max(last, 1) + metre.measure - 1) / metre.measure);
    notation.measures.resize(static_cast<std::size_t>(measureCount));
    for (int m = 0; m < measureCount; ++m)
    {
        auto& measure = notation.measures[static_cast<std::size_t>(m)];
        measure.number = header.startBar + m;
        for (int at = m * metre.measure; at < (m + 1) * metre.measure; at += metre.unit)
            measure.gridPerBeat.push_back(metre.unit / stepAt(steps, at, metre));
    }
    for (std::size_t staff = 0; staff < byStaff.size(); ++staff)
    {
        const int firstVoice = staff == 0 ? 1 : 5; // voices 1–2 on the upper staff, 5–6 on the lower
        const int staffNumber = static_cast<int>(staff) + 1;
        if (header.singleLine)
        {
            writeVoice(singleLine(byStaff[staff]), {.voice = firstVoice, .staff = staffNumber}, true, metre, steps,
                       notation.measures);
            continue;
        }
        const auto [first, second] = chordalVoices(byStaff[staff], metre.beat);
        writeVoice(first, {.voice = firstVoice, .staff = staffNumber}, true, metre, steps, notation.measures);
        writeVoice(second, {.voice = firstVoice + 1, .staff = staffNumber}, false, metre, steps, notation.measures);
    }
    for (auto& measure : notation.measures)
    {
        std::ranges::stable_sort(measure.events, [](const Event& a, const Event& b)
                                 { return a.staff != b.staff ? a.staff < b.staff : a.voice < b.voice; });
    }
    return notation;
}

Stats statsOf(const std::vector<PlayedNote>& played)
{
    Stats stats;
    stats.noteCount = static_cast<int>(played.size());
    if (played.empty())
        return stats;
    stats.pitchMin = std::ranges::min_element(played, {}, &PlayedNote::pitch)->pitch;
    stats.pitchMax = std::ranges::max_element(played, {}, &PlayedNote::pitch)->pitch;
    std::vector<std::pair<double, int>> changes;
    double end = 0.0;
    for (const auto& note : played)
    {
        changes.emplace_back(note.startSeconds, 1);
        changes.emplace_back(note.endSeconds, -1);
        end = std::max(end, note.endSeconds);
    }
    std::ranges::sort(changes); // an ending before a start at the same time
    int sounding = 0;
    for (const auto& [time, change] : changes)
    {
        sounding += change;
        stats.polyphonyMax = std::max(stats.polyphonyMax, sounding);
    }
    stats.notesPerSecond = end > 0.0 ? static_cast<double>(played.size()) / end : 0.0;
    return stats;
}
} // namespace sideman::notation
