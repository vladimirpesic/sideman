#pragma once

#include "common/TempoMap.h"
#include "common/TripleBuffer.h"

#include <cstdint>
#include <optional>
#include <utility>

namespace sideman
{
// Where the host is, as one plain value (task P6.1): what juce::AudioPlayHead::PositionInfo reports, each field only
// when the host gives it.
struct HostPosition
{
    bool playing = false;
    bool recording = false;
    bool looping = false;
    std::optional<double> bpm;
    std::optional<TimeSignature> signature;
    std::optional<double> seconds;
    std::optional<double> quarterNotes;
    std::optional<std::int64_t> samples;
    std::optional<double> lastBarStartQuarterNotes;
    std::optional<std::int64_t> barCount; // bars before the current one
    std::optional<std::pair<double, double>> loopQuarterNotes;
};

// A HostPosition from juce::AudioPlayHead::PositionInfo (or any type with its getters); header-only, so this library
// stays free of JUCE's audio modules.
template <typename Info>
HostPosition hostPositionFrom(const Info& info)
{
    HostPosition position;
    position.playing = info.getIsPlaying();
    position.recording = info.getIsRecording();
    position.looping = info.getIsLooping();
    if (const auto bpm = info.getBpm())
        position.bpm = *bpm;
    if (const auto signature = info.getTimeSignature())
        position.signature = TimeSignature{.numerator = signature->numerator, .denominator = signature->denominator};
    if (const auto seconds = info.getTimeInSeconds())
        position.seconds = *seconds;
    if (const auto quarterNotes = info.getPpqPosition())
        position.quarterNotes = *quarterNotes;
    if (const auto samples = info.getTimeInSamples())
        position.samples = *samples;
    if (const auto barStart = info.getPpqPositionOfLastBarStart())
        position.lastBarStartQuarterNotes = *barStart;
    if (const auto bars = info.getBarCount())
        position.barCount = *bars;
    if (const auto loop = info.getLoopPoints())
        position.loopQuarterNotes = std::pair{loop->ppqStart, loop->ppqEnd};
    return position;
}

// Where a captured section starts (plan §8.5 metadata, §8.10 `start_bar` and `start_beat_offset`).
struct SectionStart
{
    double seconds = 0.0;
    double quarterNotes = 0.0;
    double bpm = 120.0;
    TimeSignature signature;
    BarPosition bar;
};

// The host's position and tempo for the plugin (task P6.1): the audio thread publishes the position every block
// without blocking; the message thread reads the latest one and converts positions, through REAPER's project tempo map
// when ReaperBridge provides it (P6.2), else at the host's current tempo and time signature.
class HostContext
{
public:
    // Audio thread (one writer).
    void publish(const HostPosition& position) noexcept { positions.write(position); }

    // Message thread (one reader).
    [[nodiscard]] HostPosition latest() noexcept { return positions.read(); }

    void setTempoMap(std::optional<TempoMap> map) { projectMap = std::move(map); }

    [[nodiscard]] bool hasProjectTempoMap() const noexcept { return projectMap.has_value(); }

    // The map conversions use for `position`: the project's, or the host's current tempo and time signature.
    [[nodiscard]] TempoMap mapFor(const HostPosition& position) const;
    // The bar and quarter notes into it at `position`: from the project's tempo map, else from the host's bar fields,
    // else counted from the project start at the current time signature.
    [[nodiscard]] BarPosition barAt(const HostPosition& position) const;
    // A section starting at `position` (Listen while playing, Grab from project, dropped audio).
    [[nodiscard]] SectionStart sectionStart(const HostPosition& position) const;
    // Seconds from the project start of `quarterNotes`, and back (audition and placement, plan §8.5 steps 5–6).
    [[nodiscard]] double secondsAt(const HostPosition& position, double quarterNotes) const;
    [[nodiscard]] double quarterNotesAt(const HostPosition& position, double seconds) const;

private:
    TripleBuffer<HostPosition> positions;
    std::optional<TempoMap> projectMap;
};
} // namespace sideman
