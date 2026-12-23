#pragma once

#include "audio/WavFile.h"

#include <optional>
#include <vector>

namespace sideman::engine
{
// How strongly new sounds start over time (plan §8.5): the spectral flux of 2048-sample Hann frames, one value per hop,
// on magnitudes compressed as log(1 + 1000·|X|), half-wave rectified and summed over the bins up to 8 kHz. Channels are
// mixed to mono first.
struct OnsetEnvelope
{
    double valuesPerSecond = 0.0;
    std::vector<float> values;
};

OnsetEnvelope onsetEnvelope(const AudioBuffer& audio, int hop = 128);

// Where a take sits against the song (task P4.2): the delay of the take's onsets behind the song's, in seconds
// (positive: the take is late), searched within ±`maxShiftSeconds` by cross-correlating the envelopes; of the
// correlation peaks within 10 % of the highest (music repeats a beat apart) the smallest offset is taken, refined
// below one hop by parabolic interpolation. `strength` is the normalised correlation at the
// peak (0–1). Nothing when either envelope is flat (silence).
struct Alignment
{
    double delaySeconds = 0.0;
    double strength = 0.0;
};

std::optional<Alignment> alignTake(const AudioBuffer& song, const AudioBuffer& take, double maxShiftSeconds = 0.25);
// The same with envelopes made once (a song's is used for each of its takes); both must have the same rate.
std::optional<Alignment> alignEnvelopes(const OnsetEnvelope& song, const OnsetEnvelope& take,
                                        double maxShiftSeconds = 0.25);

// Moves audio in time by whole samples, keeping its length: a positive delay moves it later (silence at the start),
// a negative one earlier (the start is dropped, silence at the end).
void shiftInTime(AudioBuffer& audio, double delaySeconds);
} // namespace sideman::engine
