#pragma once

#include "Notes.h"

#include <string>

namespace sideman::notation
{
struct ScoreOptions
{
    std::string instrumentName = "Bass"; // the work title's {Instrument}
    int takeNumber = 1;
    std::string software = "Sideman"; // "Sideman 1.0.0"
    std::string encodingDate;         // "2026-12-23", passed in: the library never reads a clock
};

// The take's score as MusicXML 4.0 score-partwise, UTF-8 (plan §8.10.2, §8.10.5): one part with the take's quantised
// notation in concert pitch, the key, metre, clefs, tempo (metronome mark and sound), a Swing direction when swung,
// ties, triplet brackets and accidentals that hold to the end of the measure.
std::string writeMusicXml(const Notes& notes, const ScoreOptions& options);
} // namespace sideman::notation
