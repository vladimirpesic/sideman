#pragma once

#include "common/Result.h"

#include <optional>
#include <vector>

namespace sideman
{
struct TimeSignature
{
    int numerator = 4;
    int denominator = 4;

    [[nodiscard]] double quarterNotesPerBar() const noexcept { return numerator * 4.0 / denominator; }

    bool operator==(const TimeSignature&) const = default;
};

// A tempo (and possibly time-signature) change, as REAPER reports it (GetTempoTimeSigMarker): its time, its tempo,
// the time signature it starts (a new bar begins there), and whether the tempo moves gradually to the next marker's.
struct TempoMarker
{
    double seconds = 0.0;
    double bpm = 120.0;
    std::optional<TimeSignature> signature;
    bool gradual = false;
};

// A position in bars: the bar (counted from 1 at the project start) and the quarter notes into it.
struct BarPosition
{
    int bar = 1;
    double quarterNotesIntoBar = 0.0;
};

// A project's tempo map (task P6.1, plan §8.5): conversions between seconds, quarter notes and bars as REAPER makes
// them. A gradual tempo change is linear in time (measured against REAPER, ADR-054); a time signature starts a bar.
class TempoMap
{
public:
    static TempoMap constant(double bpm, TimeSignature signature = {});
    // Markers in time order, the first at 0 s, each with a tempo above 0; error "invalid_tempo_map".
    static Result<TempoMap> fromMarkers(std::vector<TempoMarker> markers);

    [[nodiscard]] double quarterNotesAt(double seconds) const noexcept;
    [[nodiscard]] double secondsAt(double quarterNotes) const noexcept;
    [[nodiscard]] double bpmAt(double seconds) const noexcept;
    [[nodiscard]] TimeSignature signatureAt(double seconds) const noexcept;
    [[nodiscard]] BarPosition barAt(double seconds) const noexcept;
    // Whether the tempo or the time signature changes after `fromSeconds` and before `toSeconds`.
    [[nodiscard]] bool changesWithin(double fromSeconds, double toSeconds) const noexcept;

    [[nodiscard]] const std::vector<TempoMarker>& markers() const noexcept { return points; }

private:
    struct Segment
    {
        double seconds = 0.0;      // where it starts
        double quarterNotes = 0.0; // the quarter notes before it
        double startBpm = 120.0;
        double endBpm = 120.0;      // the tempo at the next marker (equal to startBpm unless gradual)
        double lengthSeconds = 0.0; // 0 for the last, which lasts for ever
    };

    struct Bars
    {
        double quarterNotes = 0.0; // where the time signature starts
        int firstBar = 1;
        TimeSignature signature;
    };

    [[nodiscard]] const Segment& segmentAtSeconds(double seconds) const noexcept;
    [[nodiscard]] const Segment& segmentAtQuarterNotes(double quarterNotes) const noexcept;
    [[nodiscard]] const Bars& barsAt(double quarterNotes) const noexcept;

    std::vector<TempoMarker> points;
    std::vector<Segment> segments;
    std::vector<Bars> bars;
};
} // namespace sideman
