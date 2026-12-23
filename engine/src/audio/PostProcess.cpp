#include "audio/PostProcess.h"

#include "audio/Loudness.h"
#include "audio/Tempo.h"

#include <algorithm>
#include <cmath>

namespace sideman::engine
{
namespace
{
constexpr double minOffset = 0.020; // smaller offsets lie within the spread of instruments' onsets (ADR-047)
constexpr double minStrength = 0.2; // weaker correlations are not a basis for moving a take
constexpr double maxWindow = 0.25;  // plan §8.5

void fitLength(AudioBuffer& audio, double seconds)
{
    const auto frames = static_cast<std::size_t>(std::lround(seconds * audio.sampleRate));
    audio.samples.resize(frames * static_cast<std::size_t>(audio.channels), 0.0F);
}
} // namespace

double alignmentWindowSeconds(double bpm) noexcept
{
    return bpm > 0.0 ? std::min(maxWindow, 60.0 / bpm / 8.0) : maxWindow;
}

PostProcessReport postProcess(AudioBuffer& take, const OnsetEnvelope* songOnsets, const PostProcessTarget& target)
{
    PostProcessReport report;
    report.measuredBpm = measureTempo(take, target.bpm);
    if (report.measuredBpm && needsTempoFit(*report.measuredBpm, target.bpm))
    {
        report.stretchRatio = target.bpm / *report.measuredBpm;
        take = changeTempo(take, report.stretchRatio);
    }
    if (songOnsets != nullptr)
    {
        if (const auto alignment = alignEnvelopes(*songOnsets, onsetEnvelope(take), alignmentWindowSeconds(target.bpm)))
        {
            report.measuredOffsetSeconds = alignment->delaySeconds;
            report.alignmentStrength = alignment->strength;
            if (std::abs(alignment->delaySeconds) >= minOffset && alignment->strength >= minStrength)
            {
                shiftInTime(take, -alignment->delaySeconds);
                report.appliedOffsetSeconds = alignment->delaySeconds;
            }
        }
    }
    if (target.durationSeconds > 0.0)
        fitLength(take, target.durationSeconds);
    const auto before = measureLoudness(take);
    report.gainDb = normalisationGainDb(before, target.targetLufs, target.ceilingDbtp);
    applyGainDb(take, report.gainDb);
    const auto after = measureLoudness(take);
    report.loudnessLufs = after.integratedLufs;
    report.truePeakDbtp = after.truePeakDbtp;
    return report;
}
} // namespace sideman::engine
