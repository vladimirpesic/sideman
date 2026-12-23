#pragma once

#include "Notes.h"
#include "common/Result.h"
#include "transcribe/NoteCreation.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sideman::engine::transcribe
{
// An instrument's transcription profile (plan §8.10.4): its pitch range, whether it plays one note at a time, and the
// note-creation thresholds.
struct InstrumentProfile
{
    std::string instrument;
    int lowestPitch = lowestMidi;
    int highestPitch = lowestMidi + 87;
    bool singleLine = false;
    float onsetThreshold = 0.5f;
    float frameThreshold = 0.3f;
};

// engine/transcribe/instrument_profiles.json: the profiles of the pitched instruments and the part name of each
// General MIDI program a caption can select.
struct InstrumentProfiles
{
    std::map<std::string, InstrumentProfile, std::less<>> profiles;
    std::map<int, std::string> partNames;

    // Nothing for an instrument that is not transcribed (drums, percussion, fx).
    [[nodiscard]] const InstrumentProfile* find(std::string_view instrument) const;

    // The program's part name; the instrument's name, capitalised, for a program without one.
    [[nodiscard]] std::string partName(int program, std::string_view instrument) const;
};

// Error "invalid_profiles" when the text is not a complete profiles file.
Result<InstrumentProfiles> parseProfiles(std::string_view text);

// The profiles built into the engine, parsed on first use.
const Result<InstrumentProfiles>& builtInProfiles();

// The note-creation settings of a profile: basic-pitch's defaults with the profile's thresholds and pitch range.
NoteSettings settingsFor(const InstrumentProfile& profile);

// A take's played notes (plan §8.10.4, §8.10.6), sorted by onset, then pitch.
struct TakeNotes
{
    std::vector<notation::PlayedNote> played;
    bool singleLine = false;
};

// Played notes from note events: seconds from the take's start, velocity round(127 × amplitude). A take is
// single-line when its profile says so or when at most one note sounds during at least 95 % of its sounding time; in a
// single-line take a note 12, 19 or 24 semitones above a stronger note whose onset is within 60 ms is removed (an
// overtone ghost), overlapping notes are cut at the next onset, and each note carries its pitch bend (the median of its
// bends, in cents) when that is not zero.
TakeNotes takeNotes(const std::vector<NoteEvent>& events, const InstrumentProfile& profile);

// The key of played notes, as the key estimator reads MIDI notes (plan §8.11): duration × velocity per pitch class,
// a bass profile from the notes below MIDI 52, the Albrecht–Shanahan profiles; nothing below confidence 0.3.
std::optional<notation::Key> keyOfNotes(const std::vector<notation::PlayedNote>& played);

// A note as the note-level metric sees it.
struct ScoredNote
{
    double onsetSeconds = 0.0;
    int pitch = 60;
};

struct NoteScore
{
    double precision = 0.0;
    double recall = 0.0;
    double f1 = 0.0;
    std::size_t matched = 0;
};

// The note-level metric of plan P8.3, as mir_eval's precision_recall_f1_overlap with offsets ignored: pitch exact,
// onsets within `tolerance` seconds (distances rounded to 4 decimals, as mir_eval does), the largest one-to-one
// matching. All zero when either list is empty.
NoteScore scoreNotes(const std::vector<ScoredNote>& reference, const std::vector<ScoredNote>& estimated,
                     double tolerance = 0.05);
} // namespace sideman::engine::transcribe
