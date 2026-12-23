#pragma once

#include "audio/WavFile.h"
#include "common/Result.h"

#include <KeyProfiles.h>
#include <juce_core/juce_core.h>

#include <optional>
#include <string>
#include <vector>

namespace sideman::engine
{
// A MIDI note of the grabbed tracks (plan §8.5 notes.json): seconds from the section's start.
struct NoteEvent
{
    int pitch = 60;
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    int velocity = 100;
};

// The host's tempo and metre at the song's start, for the key timeline's bars; absent when unknown.
struct KeyContext
{
    std::optional<double> bpm;
    std::optional<double> quarterNotesPerBar; // 4 for 4/4, 3 for 6/8 …
};

struct KeySegment
{
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    notation::Key key;
    double confidence = 0.0;
};

// The estimator's answer (plan §6.4, §8.11, Appendix D).
struct KeyEstimate
{
    std::optional<notation::Key> key;  // the main key; nothing when confidence is below the threshold or nothing sounds
    std::optional<notation::Key> best; // the main key even when unsure
    double confidence = 0.0;           // 0–1
    std::vector<notation::KeyCandidate> alternatives; // the next two keys
    double tuningCents = 0.0;
    std::string source = "audio"; // "audio" or "audio+notes"
    bool changesKey = false;
    std::vector<KeySegment> segments;

    // {"keyscale","confidence","tuning_cents","source","alternatives","changes_key","segments"}
    [[nodiscard]] std::string toJson() const;
};

// The estimator's choices, made on the development data (ADR-048).
struct KeyEstimatorSettings
{
    notation::KeyProfileSet profiles = notation::KeyProfileSet::albrechtShanahan;
    double bassWeight = 1.0;
    double threshold = 0.3;     // τ: below it the key is reported as unknown
    double changePenalty = 0.5; // cost of a key change in the timeline, in score units
};

// Sideman's key estimator (task P4.6, plan §8.11): no model files needed. `notes` may be empty.
KeyEstimate estimateKey(const AudioBuffer& song, const std::vector<NoteEvent>& notes, const KeyContext& context,
                        const KeyEstimatorSettings& settings = {});

// Reads notes.json ({"notes":[{"pitch","start_s","end_s","velocity"}]}); error "invalid_notes".
Result<std::vector<NoteEvent>> readNotesFile(const juce::File& file);
} // namespace sideman::engine
