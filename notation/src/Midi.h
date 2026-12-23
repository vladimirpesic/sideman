#pragma once

#include "Notes.h"

#include <cstdint>
#include <vector>

namespace sideman::notation
{
struct MidiOptions
{
    bool quantised = false;  // MIDI timing: As played (false) or Quantised
    bool pitchBends = false; // Include pitch bends (single-line takes)
    int takeNumber = 1;
};

// The take's notes as a Standard MIDI File (plan §8.10.2): type 1, 960 PPQ; a conductor track with the tempo, time
// signature, key signature (when known) and the marker "Sideman take N"; one track named after the part with its
// General MIDI program on channel 1 and the notes with their velocities, time 0 at the take's start. Quantised timing
// comes from the notation (swung 8ths keep their swung position); with pitch bends, single-line takes get each note's
// bend over a ±2-semitone range set by RPN 0.
std::vector<std::uint8_t> writeMidi(const Notes& notes, const MidiOptions& options);
} // namespace sideman::notation
