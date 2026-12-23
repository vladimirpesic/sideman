#include "common/TempoMap.h"

#include <algorithm>
#include <cmath>

namespace sideman
{
namespace
{
// Time signatures start on a bar; markers a hair off one (REAPER stores 1e-11 beats) still count as on it.
constexpr double barTolerance = 1e-6;

// The quarter notes played `elapsed` seconds into a segment whose tempo moves linearly from `startBpm` to `endBpm`
// over `length` seconds (constant when `length` is 0).
double quarterNotesInto(double startBpm, double endBpm, double length, double elapsed) noexcept
{
    const double slope = length > 0.0 ? (endBpm - startBpm) / length : 0.0;
    return ((startBpm * elapsed) + (slope * elapsed * elapsed / 2.0)) / 60.0;
}

// The inverse: the seconds it takes to play `quarterNotes` into such a segment.
double secondsInto(double startBpm, double endBpm, double length, double quarterNotes) noexcept
{
    const double slope = length > 0.0 ? (endBpm - startBpm) / length : 0.0;
    const double a = slope / 120.0;
    const double b = startBpm / 60.0;
    if (std::abs(a) < 1e-15)
        return quarterNotes / b;
    // a·t² + b·t − q = 0, in the form that stays exact as a approaches 0.
    return 2.0 * quarterNotes / (b + std::sqrt(std::max(0.0, (b * b) + (4.0 * a * quarterNotes))));
}
} // namespace

TempoMap TempoMap::constant(double bpm, TimeSignature signature)
{
    auto map = fromMarkers({TempoMarker{.seconds = 0.0, .bpm = bpm, .signature = signature, .gradual = false}});
    if (map.ok())
        return std::move(map).value();
    return std::move(fromMarkers({TempoMarker{}})).value(); // a tempo of 0 or less: 120 BPM in 4/4
}

Result<TempoMap> TempoMap::fromMarkers(std::vector<TempoMarker> markers)
{
    const auto invalid = [](const char* why)
    {
        return makeError("invalid_tempo_map", why);
    };
    if (markers.empty())
        return invalid("A tempo map needs at least one marker.");
    if (std::abs(markers.front().seconds) > barTolerance)
        return invalid("The first tempo marker must be at the project start.");
    for (std::size_t i = 0; i < markers.size(); ++i)
    {
        if (!(markers[i].bpm > 0.0) || !std::isfinite(markers[i].bpm))
            return invalid("Every tempo must be above 0 BPM.");
        const auto signature = markers[i].signature.value_or(TimeSignature{});
        if (signature.numerator <= 0 || signature.denominator <= 0)
            return invalid("A time signature needs a positive numerator and denominator.");
        if (i > 0 && !(markers[i].seconds > markers[i - 1].seconds))
            return invalid("Tempo markers must be in time order.");
    }
    markers.front().seconds = 0.0;

    TempoMap map;
    double quarterNotes = 0.0;
    for (std::size_t i = 0; i < markers.size(); ++i)
    {
        const bool last = i + 1 == markers.size();
        const double length = last ? 0.0 : markers[i + 1].seconds - markers[i].seconds;
        const double endBpm = (!last && markers[i].gradual) ? markers[i + 1].bpm : markers[i].bpm;
        map.segments.push_back({.seconds = markers[i].seconds,
                                .quarterNotes = quarterNotes,
                                .startBpm = markers[i].bpm,
                                .endBpm = endBpm,
                                .lengthSeconds = length});
        if (!last)
            quarterNotes += quarterNotesInto(markers[i].bpm, endBpm, length, length);
    }
    // Bars: each time signature starts a bar; the first marker without one plays 4/4.
    for (std::size_t i = 0; i < markers.size(); ++i)
    {
        if (!markers[i].signature && i > 0)
            continue;
        const auto signature = markers[i].signature.value_or(TimeSignature{});
        const double at = map.segments[i].quarterNotes;
        int firstBar = 1;
        if (!map.bars.empty())
        {
            const auto& previous = map.bars.back();
            const double barsBefore = (at - previous.quarterNotes) / previous.signature.quarterNotesPerBar();
            firstBar = previous.firstBar + static_cast<int>(std::ceil(barsBefore - barTolerance));
        }
        map.bars.push_back({.quarterNotes = at, .firstBar = firstBar, .signature = signature});
    }
    map.points = std::move(markers);
    return map;
}

const TempoMap::Segment& TempoMap::segmentAtSeconds(double seconds) const noexcept
{
    const auto after = std::ranges::upper_bound(segments, seconds, {}, &Segment::seconds);
    return after == segments.begin() ? segments.front() : *std::prev(after);
}

const TempoMap::Segment& TempoMap::segmentAtQuarterNotes(double quarterNotes) const noexcept
{
    const auto after = std::ranges::upper_bound(segments, quarterNotes, {}, &Segment::quarterNotes);
    return after == segments.begin() ? segments.front() : *std::prev(after);
}

const TempoMap::Bars& TempoMap::barsAt(double quarterNotes) const noexcept
{
    const auto after = std::ranges::upper_bound(bars, quarterNotes + barTolerance, {}, &Bars::quarterNotes);
    return after == bars.begin() ? bars.front() : *std::prev(after);
}

double TempoMap::quarterNotesAt(double seconds) const noexcept
{
    const auto& segment = segmentAtSeconds(seconds);
    // Before the project start the first tempo continues backwards; within a gradual change it follows the line.
    const double elapsed = seconds - segment.seconds;
    if (elapsed < 0.0)
        return segment.quarterNotes + (elapsed * segment.startBpm / 60.0);
    const double length = segment.lengthSeconds;
    if (length > 0.0 && elapsed > length)
        return segment.quarterNotes + quarterNotesInto(segment.startBpm, segment.endBpm, length, length);
    return segment.quarterNotes + quarterNotesInto(segment.startBpm, segment.endBpm, length, elapsed);
}

double TempoMap::secondsAt(double quarterNotes) const noexcept
{
    const auto& segment = segmentAtQuarterNotes(quarterNotes);
    const double into = quarterNotes - segment.quarterNotes;
    if (into < 0.0)
        return segment.seconds + (into * 60.0 / segment.startBpm);
    return segment.seconds + secondsInto(segment.startBpm, segment.endBpm, segment.lengthSeconds, into);
}

double TempoMap::bpmAt(double seconds) const noexcept
{
    const auto& segment = segmentAtSeconds(seconds);
    if (segment.lengthSeconds <= 0.0 || seconds <= segment.seconds)
        return segment.startBpm;
    const double fraction = std::min(1.0, (seconds - segment.seconds) / segment.lengthSeconds);
    return segment.startBpm + ((segment.endBpm - segment.startBpm) * fraction);
}

TimeSignature TempoMap::signatureAt(double seconds) const noexcept
{
    return barsAt(quarterNotesAt(seconds)).signature;
}

BarPosition TempoMap::barAt(double seconds) const noexcept
{
    const double quarterNotes = quarterNotesAt(seconds);
    const auto& section = barsAt(quarterNotes);
    const double perBar = section.signature.quarterNotesPerBar();
    const double into = quarterNotes - section.quarterNotes;
    const auto whole = static_cast<int>(std::floor((into / perBar) + 1e-9));
    return {.bar = section.firstBar + whole, .quarterNotesIntoBar = std::max(0.0, into - (whole * perBar))};
}

bool TempoMap::changesWithin(double fromSeconds, double toSeconds) const noexcept
{
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const auto& segment = segments[i];
        const bool gradualOverlaps = segment.startBpm != segment.endBpm && segment.seconds < toSeconds
                                     && segment.seconds + segment.lengthSeconds > fromSeconds;
        if (gradualOverlaps)
            return true;
        if (i == 0 || segment.seconds <= fromSeconds || segment.seconds >= toSeconds)
            continue;
        const auto& previous = segments[i - 1];
        const bool tempoChanges = points[i].bpm != previous.endBpm;
        const bool metreChanges = points[i].signature.has_value()
                                  && points[i].signature.value_or(TimeSignature{}) != signatureAt(previous.seconds);
        if (tempoChanges || metreChanges)
            return true;
    }
    return false;
}
} // namespace sideman
