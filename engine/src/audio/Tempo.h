#pragma once

#include "audio/WavFile.h"

#include <optional>

namespace sideman::engine
{
// The tempo of a take near the host's (task P4.3): the beat period, within ±8 % of `hostBpm`, whose multiples line up
// best in the autocorrelation of the take's onset envelope, refined below one envelope step. Nothing when the take has
// no rhythm to measure.
std::optional<double> measureTempo(const AudioBuffer& audio, double hostBpm);

// The take at a new tempo, `ratio` = new tempo / old tempo, pitch unchanged (Signalsmith Stretch, the whole take at
// once so that its start stays in place): round(frames / ratio) frames. Takes too short for the stretcher, and a ratio
// of 1, come back unchanged.
AudioBuffer changeTempo(const AudioBuffer& audio, double ratio);

// Whether a measured tempo is far enough from the host's to be corrected (plan §8.5: more than 0.5 %).
bool needsTempoFit(double measuredBpm, double hostBpm);
} // namespace sideman::engine
