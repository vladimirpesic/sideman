#pragma once

#include "audio/Onsets.h"
#include "audio/WavFile.h"

#include <optional>

namespace sideman::engine
{
// What a take must fit (plan §8.5): the tempo it was asked for, the song's length, the loudness target.
struct PostProcessTarget
{
    double bpm = 0.0;             // the tempo sent with the request
    double durationSeconds = 0.0; // the song's length
    double targetLufs = -18.0;
    double ceilingDbtp = -1.0;
};

// What was measured and done to one take.
struct PostProcessReport
{
    std::optional<double> measuredBpm;
    double stretchRatio = 1.0; // new tempo ÷ old tempo, 1 when it was not stretched
    std::optional<double> measuredOffsetSeconds;
    std::optional<double> alignmentStrength; // the normalised correlation the offset was measured with
    double appliedOffsetSeconds = 0.0;       // the delay removed (positive: the take was late)
    double gainDb = 0.0;
    std::optional<double> loudnessLufs;
    std::optional<double> truePeakDbtp;
};

// How far from the song's onsets a take is searched: half a sixteenth note at `bpm`, at most 250 ms (plan §8.5). A
// take is made in the song's time; further away a different part fits the song about as well a subdivision off (a
// generated drum part over a shuffle matched best a swung eighth early, ADR-047), so the search stops there.
double alignmentWindowSeconds(double bpm) noexcept;

// Locks a take to the song (task P4.5): its tempo is measured and, when it is more than 0.5 % off, stretched to the
// requested tempo; it is aligned to the song's onsets when `songOnsets` is given and the offset is clear (at least
// 20 ms, the spread of different instruments' onsets, ADR-047); it is cut or padded with silence to the song's length;
// and brought to the target loudness under the true-peak ceiling.
PostProcessReport postProcess(AudioBuffer& take, const OnsetEnvelope* songOnsets, const PostProcessTarget& target);
} // namespace sideman::engine
