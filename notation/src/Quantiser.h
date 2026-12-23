#pragma once

#include "Notes.h"

#include <vector>

namespace sideman::notation
{
// The staves and clefs of a part (plan §8.10.5): bass in bass clef 8vb, guitar in treble clef 8vb, keyboard on a grand
// staff split at middle C; other instruments on one staff (treble or bass by median pitch) when at least 90 % of the
// notes fit within three ledger lines, else on a grand staff.
std::vector<Clef> stavesFor(const std::string& instrument, const std::vector<PlayedNote>& played);

// Quantised notation of the played notes (plan §8.10.5): the grid per beat (straight 16ths or 8th-note triplets; 16ths
// only in compound metres), swing written as straight 8ths with a Swing direction, durations snapped to the grid and
// written in standard values that show the beat, notes split and tied at bar lines and beats, rests in every gap (a
// whole-measure rest for an empty measure), one voice for single-line parts and up to two per staff otherwise.
// Measures are numbered from the take's start bar; a take starting mid-bar is preceded by rests.
Notation quantise(const TakeHeader& header, const std::vector<PlayedNote>& played);

// The triplet penalty in divisions per onset: a beat is written in triplets only when that fits its onsets better by
// more than this (plan §8.10.5; tuned in P8.4, ADR-062).
inline constexpr double tripletPenalty = 0.5;
// The share of off-beat 8ths at the triplet position from which a part is written as swung 8ths.
inline constexpr double swingShare = 0.7;
} // namespace sideman::notation
