#pragma once

#include <array>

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
inline constexpr const char* readyOn = "Engine ready · {device}"; // ui.engine.readyOn
inline constexpr const char* cpu = "CPU";                         // ui.engine.cpu
inline constexpr const char* gpu = "GPU";                         // ui.engine.gpu
inline constexpr const char* stopped = "Sound engine stopped";    // ui.engine.stopped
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

// The editor's regions (UX_SPEC §9.1).
namespace editor
{
inline constexpr const char* stepListen = "Listen";                                    // ui.step.listen
inline constexpr const char* stepDescribe = "Describe";                                // ui.step.describe
inline constexpr const char* stepGenerate = "Generate";                                // ui.step.generate
inline constexpr const char* grab = "Grab from project";                               // ui.listen.grab
inline constexpr const char* drop = "or drop a bounce";                                // ui.listen.drop
inline constexpr const char* readingTracks = "Reading your tracks…";                   // ui.listen.readingTracks
inline constexpr const char* readingFile = "Reading the file…";                        // ui.listen.readingFile
inline constexpr const char* cancel = "Cancel";                                        // ui.common.cancel
inline constexpr const char* tryAgain = "Try again";                                   // ui.common.tryAgain
inline constexpr const char* replace = "Replace";                                      // ui.song.replace
inline constexpr const char* keyUnknown = "Key ?";                                     // ui.song.keyUnknown
inline constexpr const char* counter = "{count} / 400";                                // ui.describe.counter
inline constexpr const char* quality = "Quality";                                      // ui.generate.quality
inline constexpr const char* draft = "Draft";                                          // ui.generate.draft
inline constexpr const char* good = "Good";                                            // ui.generate.good
inline constexpr const char* best = "Best";                                            // ui.generate.best
inline constexpr const char* takes = "Takes";                                          // ui.generate.takes
inline constexpr const char* generate = "Generate";                                    // ui.generate.generate
inline constexpr const char* stopping = "Stopping…";                                   // ui.generate.stopping
inline constexpr const char* etaLeft = "{eta} left";                                   // ui.generate.etaLeft
inline constexpr const char* reasonEmpty = "Describe the part, or pick a suggestion."; // ui.generate.reasonEmpty
inline constexpr const char* reasonEngineNotReady = "Waiting for the sound engine…"; // ui.generate.reasonEngineNotReady
inline constexpr const char* takesEmpty = "Your takes appear here.";                 // ui.takes.empty
inline constexpr const char* take = "Take {n}";                                      // ui.takes.take
inline constexpr const char* withSong = "With song";                                 // ui.takes.withSong
inline constexpr const char* alone = "Alone";                                        // ui.takes.alone
inline constexpr const char* takeLevel = "Take level";                               // ui.takes.level
inline constexpr const char* exportAudio = "Export audio…";                          // ui.takes.menuExportAudio
inline constexpr const char* deleteTake = "Delete";                                  // ui.takes.menuDelete
} // namespace editor

// Errors shown in banners (UX_SPEC §9.4).
namespace errors
{
inline constexpr const char* songTooShort =
    "That's only {seconds} seconds of song. Sideman needs at least 10 seconds to play along. Capture a longer "
    "section."; // err.songTooShort
inline constexpr const char* grabNothing =
    "There's nothing for Sideman to hear: the other tracks are muted or left out. Choose the tracks to hear, then "
    "grab again."; // err.grabNothing
inline constexpr const char* grabFailed =
    "Sideman couldn't read your tracks: REAPER didn't hand over their audio. Try again, or use Listen while "
    "playing."; // err.grabFailed
inline constexpr const char* dropUnreadable =
    "Sideman couldn't read {file name}: the file may be damaged or use an unusual format. Export it again as WAV and "
    "drop it here."; // err.dropUnreadable
inline constexpr const char* analysisFailed =
    "Sideman couldn't finish listening to the song: the sound engine reported a problem. Suggestions stay general, and "
    "you can still generate."; // err.analysisFailed
inline constexpr const char* generateFailed =
    "Sideman couldn't finish the {part}: the sound engine reported a problem. Try again; if it keeps happening, copy "
    "the diagnostics for support."; // err.generateFailed
inline constexpr const char* engineStoppedDuringJob =
    "Sideman stopped working on this: the sound engine closed unexpectedly. Restart the engine, then try "
    "again."; // err.engineStoppedDuringJob
} // namespace errors

// Instrument names (UX_SPEC §1.1): the request's track, the tile label, the full name and the part phrase.
struct InstrumentName
{
    const char* track;
    const char* tile;
    const char* full;
    const char* part;
};

inline constexpr std::array<InstrumentName, 10> instruments{{
    {.track = "drums", .tile = "Drums", .full = "Drums", .part = "drum part"},
    {.track = "bass", .tile = "Bass", .full = "Bass", .part = "bass part"},
    {.track = "guitar", .tile = "Guitar", .full = "Guitar", .part = "guitar part"},
    {.track = "keyboard", .tile = "Keys", .full = "Keys", .part = "keys part"},
    {.track = "strings", .tile = "Strings", .full = "Strings", .part = "string part"},
    {.track = "synth", .tile = "Synth", .full = "Synth", .part = "synth part"},
    {.track = "brass", .tile = "Brass", .full = "Brass", .part = "brass part"},
    {.track = "woodwinds", .tile = "Winds", .full = "Woodwinds", .part = "woodwind part"},
    {.track = "percussion", .tile = "Perc", .full = "Percussion", .part = "percussion part"},
    {.track = "fx", .tile = "FX", .full = "FX", .part = "effects part"},
}};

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
