#pragma once

// User-facing copy of the plugin (plan §5.8): plain language, Sideman-only terms, and every error says what happened,
// why, and what to do. Engine error texts are never shown; the plugin maps error codes to this copy.

namespace sideman::strings
{
namespace buses
{
inline constexpr const char* input = "Input";
inline constexpr const char* output = "Output";
inline constexpr const char* song = "Song";
} // namespace buses

namespace parameters
{
inline constexpr const char* takeGain = "Take gain";
inline constexpr const char* songMonitor = "Song monitor";
inline constexpr const char* playbackEnabled = "Take playback";
inline constexpr const char* decibels = "dB";
} // namespace parameters

namespace engine
{
inline constexpr const char* statusTitle = "Sound engine";
inline constexpr const char* notStarted = "Sound engine not started";
inline constexpr const char* starting = "Starting the sound engine…";
inline constexpr const char* restarting = "Restarting the sound engine…";
inline constexpr const char* ready = "Engine ready";
inline constexpr const char* restart = "Restart engine";
inline constexpr const char* restartDescription = "Stops the sound engine and starts it again.";

inline constexpr const char* missing =
    "The sound engine is missing: its files are not in this Sideman installation. Reinstall Sideman to restore them.";
inline constexpr const char* launchFailed =
    "The sound engine couldn't start: your system refused to run it. Restart the engine, or restart your DAW if this "
    "keeps happening.";
inline constexpr const char* startTimeout =
    "The sound engine didn't start in time: your computer may be busy. Restart the engine to try again.";
inline constexpr const char* storageUnavailable =
    "The sound engine couldn't start: Sideman can't find your user folders. Check that your home folder exists and is "
    "writable, then restart the engine.";
inline constexpr const char* unreachable =
    "The sound engine stopped responding: it may have closed unexpectedly. Restart the engine to continue.";
} // namespace engine

// Description guidance (UX_SPEC §7.1, §8.4, §9).
namespace guide
{
inline constexpr const char* sound = "Sound";                      // ui.guide.sound
inline constexpr const char* playing = "Playing";                  // ui.guide.playing
inline constexpr const char* feel = "Feel";                        // ui.guide.feel
inline constexpr const char* style = "Style";                      // ui.guide.style
inline constexpr const char* balanceTitle = "Description balance"; // tip.describe.balance
inline constexpr const char* balanceBody =
    "Lit dots show what your description covers: Sound, Playing, Feel, Style. Click an empty dot for ideas.";
inline constexpr const char* balanceTip = "Three or four lit dots usually give the most predictable takes.";
inline constexpr const char* balanceState = "Covered: {covered}. Could add: {missing}."; // tip.describe.balanceState
inline constexpr const char* coverageAnnouncement = "Description covers {covered}.";     // a11y.coverage
inline constexpr const char* dismissTitle = "Dismiss this tip";                          // tip.describe.dismiss
inline constexpr const char* dismissBody = "It stays hidden until you change the description.";
inline constexpr const char* fixBody = "Applies the suggested change.";               // tip.describe.fix
inline constexpr const char* hintAnnouncement = "Tip about your description: {hint}"; // a11y.hint
inline constexpr const char* chipBody =
    "Click to turn it on or off; right-click for alternatives."; // tip.describe.chip
inline constexpr const char* chipRemove = "Remove “{chip}”";     // tip.describe.chipRemove
} // namespace guide

// The Describe region (UX_SPEC §6.6, §8).
namespace describe
{
inline constexpr const char* instrumentGroup = "Instrument"; // the tiles' radio group (§11)
inline constexpr const char* instrumentBody =
    "The part Sideman will play. Each take contains only this instrument."; // tip.describe.instrument
inline constexpr const char* suggestionBody =
    "A starting point picked for your song. Click to load it into the description."; // tip.describe.suggestion
inline constexpr const char* suggestionTip = "Suggestions favour parts your song doesn't have yet.";
} // namespace describe

// Shared controls (UX_SPEC §8).
namespace common
{
inline constexpr const char* close = "Close"; // tip.panel.close (slide-overs, banners)
} // namespace common

// Progress phases (UX_SPEC §9.2); the phase list shows the ones that apply, in this order.
namespace phase
{
inline constexpr const char* queued = "Waiting for another Sideman to finish…"; // phase.queued
inline constexpr const char* preparing = "Getting the sound engine ready…";     // phase.preparing
inline constexpr const char* reading = "Reading the song…";                     // phase.reading
inline constexpr const char* writing = "Writing the {part}…";                   // phase.writing
inline constexpr const char* rendering = "Rendering audio…";                    // phase.rendering
inline constexpr const char* pickingOut = "Picking out the {instrument}…";      // phase.pickingOut
inline constexpr const char* locking = "Locking to the grid…";                  // phase.locking
inline constexpr const char* listening = "Sideman is listening to the song…";   // phase.listening
inline constexpr const char* notes = "Writing out the notes…";                  // phase.notes
inline constexpr const char* fitting = "Fitting to {bpm} BPM…";                 // phase.fitting
inline constexpr const char* polishing = "Polishing…";                          // phase.polishing
inline constexpr const char* download = "Downloading the sound engine";         // phase.download
inline constexpr const char* checking = "Checking the downloaded files…";       // phase.checking
inline constexpr const char* stopping = "Stopping…";                            // ui.generate.stopping
inline constexpr const char* announcement = "{phase}";                          // a11y.phase
} // namespace phase

namespace settings
{
inline constexpr const char* reduceMotion = "Reduce motion & effects"; // ui.settings.reduceMotion
} // namespace settings
} // namespace sideman::strings
