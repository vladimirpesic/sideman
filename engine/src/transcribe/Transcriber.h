#pragma once

#include "common/Result.h"
#include "transcribe/NoteCreation.h"
#include "transcribe/Weights.h"

#include <cstddef>
#include <functional>
#include <span>

namespace sideman::engine::transcribe
{
// The number of activation frames basic-pitch keeps for `samples` at 22 050 Hz: ⌊samples · (86 / 22 050)⌋, in
// double precision as the reference computes it.
std::size_t activationFrames(std::size_t samples);

// The model's activation maps for a whole take of mono audio at 22 050 Hz, joined as basic-pitch's run_inference does
// (plan §8.10.3): 3 840 zeros in front, windows of 43 844 samples every 36 164 (30 frames of overlap), the last one
// zero-padded, 15 frames dropped from each side of every window's maps, the rest joined and trimmed to
// activationFrames(samples). Windows run on `threads` threads (0: one per core) and are independent, so the result
// does not depend on the thread count. `cancelled` is checked before each window, possibly from several threads at
// once; once it returns true the work ends with error "cancelled".
Result<Activations> computeActivations(std::span<const float> audio, const ModelWeights& weights,
                                       const std::function<bool()>& cancelled, unsigned threads = 0);
} // namespace sideman::engine::transcribe
