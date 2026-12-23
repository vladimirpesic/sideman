#pragma once

#include "KeyProfiles.h"

#include <optional>
#include <string>
#include <vector>

namespace sideman::notation
{
// A take's notes as the transcriber heard them (plan §8.10.4, §8.10.6): seconds from the take's start.
struct PlayedNote
{
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    int pitch = 60; // MIDI note number
    int velocity = 100;
    std::optional<double> bendCents; // single-line takes: the note's pitch bend

    friend bool operator==(const PlayedNote&, const PlayedNote&) = default;
};

struct TimeSignature
{
    int numerator = 4;
    int denominator = 4;

    friend bool operator==(const TimeSignature&, const TimeSignature&) = default;
};

// What the score needs to know about the take besides its notes.
struct TakeHeader
{
    std::string takeId;
    std::string instrument; // the request's track: bass, guitar, keyboard, strings, synth, brass, woodwinds
    std::string partName;   // "Bass", or from a caption keyword ("Upright bass")
    int gmProgram = 0;      // 0-based General MIDI program
    double bpm = 120.0;
    TimeSignature timeSignature;
    std::optional<Key> key;       // nothing: no key signature
    std::string keySource;        // "request", "estimator", "notes" or "none"
    int startBar = 1;             // the project's bar the take starts in
    double startBeatOffset = 0.0; // quarter notes from that bar's start to the take's start
    bool singleLine = false;

    friend bool operator==(const TakeHeader&, const TakeHeader&) = default;
};

// The quantised notation (plan §8.10.5): measures of events per voice and staff, in divisions (12 per quarter note).
inline constexpr int divisionsPerQuarter = 12;

enum class Tuplet
{
    none,
    start,
    middle,
    stop,
    single, // a triplet group of one written value: the bracket starts and stops on it
};

struct Event
{
    int voice = 1;
    int staff = 1;
    int onset = 0;            // divisions from the measure's start
    int duration = 0;         // divisions; triplet values are their sounding length (an 8th triplet is 4)
    std::vector<int> pitches; // empty for a rest
    bool tieStart = false;
    bool tieStop = false;
    Tuplet tuplet = Tuplet::none;
    bool wholeMeasureRest = false;

    [[nodiscard]] bool rest() const noexcept { return pitches.empty(); }

    friend bool operator==(const Event&, const Event&) = default;
};

struct Measure
{
    int number = 1;
    std::vector<int> gridPerBeat; // per quarter note (or per beat in /8 metres): 4 (16ths), 3 (8th triplets) or 2
    std::vector<Event> events;    // by staff, voice, then onset

    friend bool operator==(const Measure&, const Measure&) = default;
};

enum class Clef
{
    treble,
    bass,
    trebleOctaveDown, // guitar: treble clef 8vb
    bassOctaveDown,   // bass: bass clef 8vb
};

struct Notation
{
    int divisions = divisionsPerQuarter;
    bool swing = false;
    std::vector<Clef> staves; // one or two (a grand staff: treble over bass)
    std::vector<Measure> measures;

    friend bool operator==(const Notation&, const Notation&) = default;
};

struct Stats
{
    int noteCount = 0;
    int pitchMin = 0;
    int pitchMax = 0;
    int polyphonyMax = 0;
    double notesPerSecond = 0.0;

    friend bool operator==(const Stats&, const Stats&) = default;
};

// A take's notes JSON (plan §8.10.6).
struct Notes
{
    TakeHeader header;
    std::vector<PlayedNote> played;
    Notation notation;
    Stats stats;

    friend bool operator==(const Notes&, const Notes&) = default;
};

// The statistics of played notes.
Stats statsOf(const std::vector<PlayedNote>& played);
} // namespace sideman::notation
