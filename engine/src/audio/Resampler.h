#pragma once

#include "audio/WavFile.h"
#include "common/Result.h"

namespace sideman::engine
{
// Sample-rate conversion with r8brain at 24-bit quality (plan §8.5, task P4.1): linear phase, its latency
// compensated, so a sound keeps its place in time; the output has round(frames × target / source) frames. Songs at
// 44.1, 88.2, 96 or 192 kHz become 48 kHz for the models; any rate from 8 to 384 kHz is accepted. Error
// "unsupported_audio" for a rate outside that range.
//
// `ResampleQuality::analysis` uses r8brain's 16-bit filters with a wide transition band (the band up to 70 % of the
// lower Nyquist frequency is kept), much shorter and faster, for audio that is only measured, such as the key
// estimator's input (ADR-048).
enum class ResampleQuality
{
    audio,    // 24-bit: anything that is heard
    analysis, // 16-bit: anything that is only measured
};

Result<AudioBuffer> resample(const AudioBuffer& input, int targetRate,
                             ResampleQuality quality = ResampleQuality::audio);
} // namespace sideman::engine
