#pragma once

#include "audio/WavFile.h"

#include <optional>

namespace sideman::engine
{
// ITU-R BS.1770-4 measurement (task P4.4).
struct LoudnessMeasurement
{
    // Gated integrated loudness in LUFS (K-weighting, 400 ms blocks overlapping by 75 %, absolute gate −70 LUFS,
    // relative gate −10 LU); nothing when no block passes the absolute gate (silence).
    std::optional<double> integratedLufs;
    // True peak in dBTP: the largest magnitude after 4× oversampling with the interpolation filter of BS.1770-4
    // Annex 2 (2× at 88.2–96 kHz, none from 176.4 kHz); nothing for digital silence.
    std::optional<double> truePeakDbtp;
};

// Measures mono or stereo audio (more channels: the first two, each weighted 1.0 as BS.1770 weights front channels).
LoudnessMeasurement measureLoudness(const AudioBuffer& audio);

// The gain in dB that brings audio to `targetLufs` without its true peak exceeding `ceilingDbtp` (plan §8.5: −18 LUFS,
// −1 dBTP); 0 for silence.
double normalisationGainDb(const LoudnessMeasurement& measurement, double targetLufs, double ceilingDbtp);

// Multiplies every sample by the gain.
void applyGainDb(AudioBuffer& audio, double gainDb);
} // namespace sideman::engine
