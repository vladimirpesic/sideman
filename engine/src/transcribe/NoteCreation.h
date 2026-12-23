#pragma once

#include <cstddef>
#include <vector>

namespace sideman::engine::transcribe
{
// The transcriber's activation maps for a take (plan §8.10.3): one row per frame (86.13 per second), note and onset
// with 88 pitches (A0 = MIDI 21 upwards), contour with 264 bins (3 per semitone from A0).
struct Activations
{
    std::size_t frames = 0;
    std::vector<float> note;    // frames × 88
    std::vector<float> onset;   // frames × 88
    std::vector<float> contour; // frames × 264
};

inline constexpr std::size_t pitchCount = 88;
inline constexpr std::size_t contourBins = 264;
inline constexpr int lowestMidi = 21;
inline constexpr double sampleRate = 22'050.0;
inline constexpr int hop = 256;

// Note creation settings (plan §8.10.4), basic-pitch's defaults: onset 0.5, frame 0.3, at least 11 frames (127.7 ms),
// inferred onsets, the melodia trick, energy tolerance 11; an instrument profile narrows the pitch range.
struct NoteSettings
{
    float onsetThreshold = 0.5f;
    float frameThreshold = 0.3f;
    int minimumFrames = 11;
    bool inferOnsets = true;
    bool melodiaTrick = true;
    int energyTolerance = 11;
    int lowestPitch = lowestMidi;       // MIDI, inclusive
    int highestPitch = lowestMidi + 87; // MIDI, inclusive
};

// A note in frames: [startFrame, endFrame), its MIDI pitch, its amplitude (the mean note activation) and its pitch
// bend per frame in thirds of a semitone.
struct NoteEvent
{
    std::size_t startFrame = 0;
    std::size_t endFrame = 0;
    int pitch = 60;
    float amplitude = 0.0f;
    std::vector<int> bends;
};

// The port of basic-pitch's note_creation (model_output_to_notes → output_to_notes_polyphonic, get_infered_onsets,
// get_pitch_bends): onset peaks above the threshold start notes that last while the note activation stays above the
// frame threshold (with the energy tolerance), from the last onset backwards; the melodia trick then follows the
// remaining energy from its maximum in both directions. Notes are listed in that order.
std::vector<NoteEvent> createNotes(const Activations& activations, const NoteSettings& settings);

// basic-pitch's model_frames_to_time: the time of a frame, with the windows' overlap taken out.
double frameToSeconds(std::size_t frame);
} // namespace sideman::engine::transcribe
