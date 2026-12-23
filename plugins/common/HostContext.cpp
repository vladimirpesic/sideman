#include "common/HostContext.h"

#include <algorithm>

namespace sideman
{
namespace
{
constexpr double fallbackBpm = 120.0;

// The position's time in seconds: as reported, else from its quarter notes at `map`.
double secondsOf(const HostPosition& position, const TempoMap& map)
{
    if (position.seconds)
        return *position.seconds;
    return map.secondsAt(position.quarterNotes.value_or(0.0));
}
} // namespace

TempoMap HostContext::mapFor(const HostPosition& position) const
{
    if (projectMap)
        return *projectMap;
    return TempoMap::constant(position.bpm.value_or(fallbackBpm), position.signature.value_or(TimeSignature{}));
}

BarPosition HostContext::barAt(const HostPosition& position) const
{
    if (projectMap)
        return projectMap->barAt(secondsOf(position, *projectMap));
    if (position.quarterNotes && position.lastBarStartQuarterNotes && position.barCount)
    {
        return {.bar = static_cast<int>(*position.barCount) + 1,
                .quarterNotesIntoBar = std::max(0.0, *position.quarterNotes - *position.lastBarStartQuarterNotes)};
    }
    const auto map = mapFor(position);
    return map.barAt(secondsOf(position, map));
}

SectionStart HostContext::sectionStart(const HostPosition& position) const
{
    const auto map = mapFor(position);
    const double seconds = secondsOf(position, map);
    return {.seconds = seconds,
            .quarterNotes = position.quarterNotes.value_or(map.quarterNotesAt(seconds)),
            .bpm = projectMap ? projectMap->bpmAt(seconds) : position.bpm.value_or(fallbackBpm),
            .signature = projectMap ? projectMap->signatureAt(seconds) : position.signature.value_or(TimeSignature{}),
            .bar = barAt(position)};
}

double HostContext::secondsAt(const HostPosition& position, double quarterNotes) const
{
    return mapFor(position).secondsAt(quarterNotes);
}

double HostContext::quarterNotesAt(const HostPosition& position, double seconds) const
{
    return mapFor(position).quarterNotesAt(seconds);
}
} // namespace sideman
