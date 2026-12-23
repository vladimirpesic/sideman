#pragma once

#include "audio/WavFile.h"

#include <optional>

namespace sideman::engine
{
// How much of `mixture`'s energy `part` accounts for, whatever the levels of the two (plan §6.6 instrument dominance,
// the settings study, ADR-060). Both are mixed to mono and cut into 4096-sample Hann frames every 2048 samples and 32
// bands spaced evenly in log frequency from 40 Hz to 16 kHz; each signal's band energies over all frames are scaled
// to sum to 1, and the share is their overlap Σ min(p, q), 0–1: 1 when the two spread their energy the same way over
// time and frequency, the part's share of the energy when the mixture holds the part and other sounds, near 0 when
// the part sounds where the mixture does not. Nothing when either is silent or shorter than one frame.
std::optional<double> energyShare(const AudioBuffer& mixture, const AudioBuffer& part);
} // namespace sideman::engine
