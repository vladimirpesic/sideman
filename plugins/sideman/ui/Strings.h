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
inline constexpr const char* readyOn = "Engine ready · {device}";                           // ui.engine.readyOn
inline constexpr const char* cpu = "CPU";                                                   // ui.engine.cpu
inline constexpr const char* gpu = "GPU";                                                   // ui.engine.gpu
inline constexpr const char* stopped = "Sound engine stopped";                              // ui.engine.stopped
inline constexpr const char* runsOnCpu = "Runs on this computer's processor ({name}).";     // ui.engine.runsOnCpu
inline constexpr const char* runsOnGpu = "Runs on this computer's graphics card ({name})."; // ui.engine.runsOnGpu
inline constexpr const char* openSettings = "Sound engine settings";                        // ui.engine.openSettings
inline constexpr const char* filesNeeded = "Engine files needed";                           // ui.engine.filesNeeded
inline constexpr const char* downloading = "Downloading · {percent}";                       // ui.engine.downloading
} // namespace engine

// First run and the download of the sound engine's files (UX_SPEC §5.2, §6.1).
namespace welcome
{
inline constexpr const char* title = "Welcome to Sideman"; // ui.welcome.title
inline constexpr const char* body =
    "Sideman listens to your song and plays a new part for this track: drums, bass, guitar, keys and more, in time "
    "and in key."; // ui.welcome.body
inline constexpr const char* downloadNeeded =
    "Sideman needs a one-time download to start playing."; // ui.welcome.downloadNeeded
inline constexpr const char* tier =
    "Chosen for this computer: runs on the {device}, default quality {quality}."; // ui.welcome.tier
inline constexpr const char* processor = "processor";
inline constexpr const char* graphicsCard = "graphics card ({name})";
inline constexpr const char* sizeAndFolder = "Download size: {size}. Saved to {path}"; // ui.welcome.sizeAndFolder
inline constexpr const char* freeSpace = "{free} free on this disk.";                  // ui.welcome.freeSpace
inline constexpr const char* notEnoughSpace = "Not enough space: {free} free, {needed} needed. Free up space on this "
                                              "disk, then download."; // ui.welcome.notEnoughSpace
inline constexpr const char* lowMemory =
    "This computer has {memory} of memory, so Sideman works with songs up to 60 seconds and quality "
    "Draft.";                                                       // ui.welcome.lowMemory
inline constexpr const char* included = "What's included";          // ui.welcome.included
inline constexpr const char* componentRow = "{component} · {size}"; // ui.welcome.componentRow
inline constexpr const char* sketchLater = "The Sketch performer ({size}) is downloaded later, the first time you "
                                           "generate without a song.";                 // ui.welcome.sketchLater
inline constexpr const char* keepWorking = "You can keep working while it downloads."; // ui.welcome.keepWorking
inline constexpr const char* download = "Download {size}";                             // ui.welcome.download
inline constexpr const char* notNow = "Not now";                                       // ui.welcome.notNow
} // namespace welcome

namespace download
{
inline constexpr const char* progress =
    "Downloading the sound engine · {percent} · {speed} · {eta} left";    // ui.download.progress
inline constexpr const char* starting = "Downloading the sound engine";   // phase.download, before the first figures
inline constexpr const char* paused = "Download paused at {percent}.";    // ui.download.paused
inline constexpr const char* checking = "Checking the downloaded files…"; // ui.download.checking
inline constexpr const char* postponed =
    "The sound engine needs a one-time download ({size}).";                         // ui.download.postponed
inline constexpr const char* pause = "Pause";                                       // ui.download.pause
inline constexpr const char* resume = "Resume";                                     // ui.download.resume
inline constexpr const char* start = "Download";                                    // ui.download.start
inline constexpr const char* done = "The sound engine is ready: {size} in {path}."; // msg.engine.downloadDone
inline constexpr const char* sketchNeeded =
    "To play without a song, Sideman needs the Sketch performer: {size}.";  // ui.generate.sketchNeeded
inline constexpr const char* downloadAndGenerate = "Download and generate"; // ui.generate.downloadAndGenerate
inline constexpr const char* downloadAndGenerateBody =
    "Downloads the Sketch performer ({size}), then writes the part."; // tip.generate.downloadAndGenerate
} // namespace download

// Shared controls (UX_SPEC §8) and folder actions per OS (UX_SPEC §1.1).
namespace common
{
inline constexpr const char* close = "Close"; // tip.panel.close (slide-overs, banners)
#if defined(__APPLE__)
inline constexpr const char* showInFolder = "Show in Finder"; // ui.common.showInFinder
#elif defined(_WIN32)
inline constexpr const char* showInFolder = "Show in Explorer"; // ui.common.showInExplorer
#else
inline constexpr const char* showInFolder = "Show in Files"; // ui.common.showInFiles
#endif
inline constexpr const char* openFolder = "Open folder"; // ui.common.openFolder
} // namespace common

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
inline constexpr const char* search = "Search ideas";            // ui.guide.search
inline constexpr const char* addSound = "+ Sound";               // ui.describe.addSound
inline constexpr const char* addPlaying = "+ Playing";           // ui.describe.addPlaying
inline constexpr const char* addFeel = "+ Feel";                 // ui.describe.addFeel
inline constexpr const char* addStyle = "+ Style";               // ui.describe.addStyle
// The "How to describe a part" guide (UX_SPEC §7.5).
inline constexpr const char* title = "How to describe a part";                 // ui.guide.title, ui.settings.guide
inline constexpr const char* openBody = "Tips and examples for {instrument}."; // tip.describe.guide
inline constexpr const char* settingsBody = "Tips and examples for the selected instrument."; // tip.settings.guide
inline constexpr const char* intro =
    "A good description covers four things. Each lit dot under the description shows one of them."; // ui.guide.intro
inline constexpr const char* soundLine = "Sound: the instrument and its tone, e.g. {examples}."; // ui.guide.soundLine
inline constexpr const char* playingLine =
    "Playing: technique and role, including how it fits other parts, e.g. {examples}.";        // ui.guide.playingLine
inline constexpr const char* feelLine = "Feel: rhythm, groove and energy, e.g. {examples}.";   // ui.guide.feelLine
inline constexpr const char* styleLine = "Style: genre, era and production, e.g. {examples}."; // ui.guide.styleLine
inline constexpr const char* worksWell = "Works well";                                         // ui.guide.worksWell
inline constexpr const char* avoid = "Avoid";                                                  // ui.guide.avoid
inline constexpr const char* examples = "From vague to specific";                              // ui.guide.examples
inline constexpr const char* footer =
    "Tempo and time signature come from your project, and the key from your song."; // ui.guide.footer
inline constexpr const char* exampleTitle = "Use this example";                     // tip.guide.example
inline constexpr const char* exampleBody = "Loads it into the description.";
} // namespace guide

// The editor's regions (UX_SPEC §9.1).
namespace editor
{
inline constexpr const char* stepListen = "Listen";                 // ui.step.listen
inline constexpr const char* stepDescribe = "Describe";             // ui.step.describe
inline constexpr const char* stepGenerate = "Generate";             // ui.step.generate
inline constexpr const char* grab = "Grab from project";            // ui.listen.grab
inline constexpr const char* drop = "or drop a bounce";             // ui.listen.drop
inline constexpr const char* dropValid = "Drop to use as the song"; // ui.drop.valid
inline constexpr const char* dropInvalid =
    "{type} files can't be used. Use WAV, AIFF, FLAC, MP3 or OGG.";                           // ui.drop.invalidFormat
inline constexpr const char* positionTitle = "Where does this audio start?";                  // ui.drop.positionTitle
inline constexpr const char* atPlayhead = "At the playhead ({position})";                     // ui.drop.atPlayhead
inline constexpr const char* atPlayheadBody = "The audio begins where your playhead is.";     // tip.drop.atPlayhead
inline constexpr const char* atBarOne = "At bar 1";                                           // ui.drop.atBarOne
inline constexpr const char* atBarOneBody = "The audio begins at the start of your project."; // tip.drop.atBarOne
inline constexpr const char* positionBar = "bar {n}";
inline constexpr const char* dropLimit = "Sideman uses the first 4 minutes."; // msg.drop.limit
inline constexpr const char* listen = "Listen while playing";                 // ui.listen.listen
inline constexpr const char* listenBody =
    "Records the song from Sideman's sidechain input the next time you press Play."; // tip.listen.listen
inline constexpr const char* listenTip =
    "Send your mix or a bus to the sidechain first; the setup guide shows how for your DAW.";
inline constexpr const char* waiting = "Waiting for Play…"; // ui.listen.waiting
inline constexpr const char* waitingHint =
    "Press Play in your DAW. Sideman listens until you stop, the loop ends or 4 minutes pass."; // ui.listen.waitingHint
inline constexpr const char* howToSetUp = "How to set it up"; // the setup guide's link (ui.listen.silentHint)
inline constexpr const char* howToSetUpBody =
    "Opens the guide to sending your song to Sideman's Song input in your DAW.";
inline constexpr const char* setupGuideName = "the DAW setup guide";
inline constexpr const char* silentHint = "Nothing is reaching Sideman's Song input yet."; // ui.listen.silentHint
inline constexpr const char* stop = "Stop";                                                // ui.listen.stop
inline constexpr const char* stopTitle = "Stop listening";                                 // tip.listen.stop
inline constexpr const char* stopBody = "Keeps what Sideman has heard so far.";
inline constexpr const char* cancelBody = "Stops without changing your song.";         // tip.listen.cancel
inline constexpr const char* listenLimit = "Sideman listened to the first 4 minutes."; // msg.listen.limit
inline constexpr const char* listenAgain = "Listen again";
inline constexpr const char* readingTracks = "Reading your tracks…"; // ui.listen.readingTracks
inline constexpr const char* readingFile = "Reading the file…";      // ui.listen.readingFile
inline constexpr const char* cancel = "Cancel";                      // ui.common.cancel
inline constexpr const char* tryAgain = "Try again";                 // ui.common.tryAgain
inline constexpr const char* replace = "Replace";                    // ui.song.replace
inline constexpr const char* keyUnknown = "Key ?";                   // ui.song.keyUnknown
inline constexpr const char* cancelReplace = "Cancel";               // ui.song.cancelReplace
inline constexpr const char* cancelReplaceBody = "Keeps the song you have.";
inline constexpr const char* songReplaced = "New song ready. Your takes are kept."; // msg.song.replaced
inline constexpr const char* keyChanges = "{key} · changes key";                    // ui.song.keyChanges
inline constexpr const char* keyChangesTip =
    "The song changes key: {keys}. Sideman plays the part in {key}. For a part of the song in another key, select it "
    "in your DAW and generate it on its own.";   // tip.song.keyChanges
inline constexpr const char* keyMajor = "Major"; // ui.song.keyMajor
inline constexpr const char* keyMinor = "Minor"; // ui.song.keyMinor
inline constexpr const char* keyModalTip =
    "For modal songs, choose the closest major or minor key.";                           // ui.song.keyModalTip
inline constexpr const char* keyChoiceBody = "Sideman plays the part in {key}.";         // tip.song.keyChoice
inline constexpr const char* heardTitle = "What Sideman heard";                          // ui.song.heardTitle
inline constexpr const char* heardNote = "These words shape the suggestions.";           // ui.song.heardNote
inline constexpr const char* pickerTitle = "Tracks Sideman hears";                       // ui.grab.pickerTitle
inline constexpr const char* trackMuted = "(muted)";                                     // ui.grab.muted
inline constexpr const char* allTracks = "All";                                          // ui.grab.all
inline constexpr const char* noTracks = "None";                                          // ui.grab.none
inline constexpr const char* usesSelection = "Uses the time selection ({start}–{end})."; // ui.grab.usesSelection
inline constexpr const char* usesLoop = "Uses the loop ({start}–{end}).";                // ui.grab.usesLoop
inline constexpr const char* usesFirstMinutes = "Uses the first 4 minutes.";             // ui.grab.usesFirstMinutes
inline constexpr const char* usesProject = "Uses the whole project ({length}).";         // ui.grab.usesProject
inline constexpr const char* songRange = "{start}–{end}";                                // ui.song.range
inline constexpr const char* counter = "{count} / 400";                                  // ui.describe.counter
inline constexpr const char* quality = "Quality";                                        // ui.generate.quality
#if defined(__APPLE__)
inline constexpr const char* generateShortcut = "⌘↩"; // Generate's shortcut (UX_SPEC §1.1, §10)
#else
inline constexpr const char* generateShortcut = "Ctrl+Enter"; // Generate's shortcut (UX_SPEC §1.1, §10)
#endif
inline constexpr const char* draft = "Draft";                       // ui.generate.draft
inline constexpr const char* good = "Good";                         // ui.generate.good
inline constexpr const char* best = "Best";                         // ui.generate.best
inline constexpr const char* takes = "Takes";                       // ui.generate.takes
inline constexpr const char* generate = "Generate";                 // ui.generate.generate
inline constexpr const char* stopping = "Stopping…";                // ui.generate.stopping
inline constexpr const char* etaLeft = "{eta} left";                // ui.generate.etaLeft
inline constexpr const char* etaUnderMinute = "Less than a minute"; // UX_SPEC §1.1, estimated times
inline constexpr const char* etaMinutes = "About {n} min";
inline constexpr const char* etaHours = "About {h} h {m} min";
inline constexpr const char* noSong = "No song yet: Sideman plays the part on its own."; // ui.generate.noSong
inline constexpr const char* etaPerTake = "{eta} per take";                              // msg.generate.etaPerTake
inline constexpr const char* etaUnknown = "Timing appears after the first take";         // msg.generate.etaUnknown
inline constexpr const char* length = "Length";                                          // ui.generate.length
inline constexpr std::array<const char*, 4> lengthChoices{"15 s", "30 s", "1 min", "2 min"};
inline constexpr const char* lengthFromSelection =
    "Length: time selection, {length} (bars {first}–{last})"; // ui.generate.lengthFromSelection
inline constexpr const char* lengthFromLoop =
    "Length: loop, {length} (bars {first}–{last})";                                    // ui.generate.lengthFromLoop
inline constexpr const char* reasonNoInstrument = "Choose an instrument first.";       // ui.generate.reasonNoInstrument
inline constexpr const char* reasonEmpty = "Describe the part, or pick a suggestion."; // ui.generate.reasonEmpty
inline constexpr const char* reasonEngineNotReady = "Waiting for the sound engine…"; // ui.generate.reasonEngineNotReady
inline constexpr const char* reasonNoEngineFiles =
    "Download the sound engine to start.";                 // ui.generate.reasonNoEngineFiles
inline constexpr const char* moreOptions = "More options"; // ui.generate.moreOptions
inline constexpr const char* moreOptionsBody =
    "Finer control over how Sideman follows your description."; // tip.generate.moreOptions
inline constexpr const char* performance = "Performance";       // ui.options.performance
inline constexpr const char* performanceBody =
    "“New each time” gives fresh takes; “Keep” reuses one performance so you hear exactly what a description change "
    "does."; // tip.generate.performance
inline constexpr const char* newEachTime = "New each time";
inline constexpr const char* keepSeed = "Keep #{seed}"; // ui.options.keepSeed
inline constexpr const char* keep = "Keep";
inline constexpr const char* resetOptions = "Reset to defaults";                            // ui.options.reset
inline constexpr const char* resetOptionsBody = "Sets the options back to their defaults."; // tip.generate.reset
inline constexpr const char* reasonLowMemory = "This computer has too little memory for songs over 60 seconds. Capture "
                                               "a shorter section.";       // ui.generate.reasonLowMemory
inline constexpr const char* takesEmpty = "Your takes appear here.";       // ui.takes.empty
inline constexpr const char* take = "Take {n}";                            // ui.takes.take
inline constexpr const char* withSong = "With song";                       // ui.takes.withSong
inline constexpr const char* alone = "Alone";                              // ui.takes.alone
inline constexpr const char* takeLevel = "Take level";                     // ui.takes.level
inline constexpr const char* exportAudio = "Export audio…";                // ui.takes.menuExportAudio
inline constexpr const char* deleteTake = "Delete";                        // ui.takes.menuDelete
inline constexpr const char* playFromStart = "Play from the take's start"; // ui.takes.playFromStart
inline constexpr const char* playFromStartBody =
    "Moves REAPER's play cursor to where this take starts and plays it with your song."; // tip.takes.playFromStart
inline constexpr const char* place = "Place on track";                                   // ui.takes.place
inline constexpr const char* placeBody = "Puts the take on this track at the right position."; // tip.takes.place
inline constexpr const char* placeTip = "Undo in REAPER with Ctrl/Cmd+Z.";
inline constexpr const char* dragHint = "Drag a take onto any track to place it.";            // ui.takes.dragHint
inline constexpr const char* audioMissing = "Audio missing";                                  // ui.takes.audioMissing
inline constexpr const char* menuCopy = "Copy description";                                   // ui.takes.menuCopy
inline constexpr const char* compare = "Compare";                                             // ui.takes.compare
inline constexpr const char* compareBody = "Switch between two takes in time with the song."; // tip.takes.compare
inline constexpr const char* trashZone = "Drop here to delete";                               // ui.takes.trashZone
inline constexpr const char* badgeTempo = "Tempo changed";                                    // ui.takes.badgeTempo
inline constexpr const char* badgeTempoTitle = "Fit to new tempo";                            // tip.takes.tempoBadge
inline constexpr const char* badgeTempoBody =
    "Your project tempo changed since this take was made; Sideman stretches it to match.";
inline constexpr const char* menuFit = "Fit to new tempo";    // ui.takes.menuFit
inline constexpr const char* fitAll = "Fit all to {bpm} BPM"; // ui.takes.fitAll
inline constexpr const char* fitAllBody =
    "Stretches every take marked Tempo changed to the project tempo."; // tip.takes.fitAll
inline constexpr const char* menuRefine = "Refine this take";          // ui.takes.menuRefine
inline constexpr const char* refineBody =
    "Loads this take's description and keeps its performance, so only your changes are heard."; // tip.takes.refine
inline constexpr const char* refineTip = "Also the way to render a Draft idea in Best.";
inline constexpr const char* menuDetails = "Details";                             // ui.takes.menuDetails
inline constexpr const char* menuShow = "Show in folder";                         // ui.takes.menuShow
inline constexpr const char* moreActions = "More actions";                        // tip.takes.menu (⋯)
inline constexpr const char* menuRemove = "Remove";                               // ui.takes.menuRemove
inline constexpr const char* detailsTitle = "Take {n} · {Instrument}";            // ui.takes.detailsTitle
inline constexpr const char* detailsDescription = "Description: {description}";   // ui.takes.detailsDescription
inline constexpr const char* detailsQuality = "Quality: {quality}";               // ui.takes.detailsQuality
inline constexpr const char* detailsSeed = "Performance: #{seed}";                // ui.takes.detailsSeed
inline constexpr const char* detailsMadeAt = "Made at {bpm} BPM, {metre}, {key}"; // ui.takes.detailsMadeAt
inline constexpr const char* detailsWhen = "Made {date and time}";                // ui.takes.detailsWhen
inline constexpr const char* keyNone = "no key";
inline constexpr const char* undo = "Undo";                     // ui.common.undo
inline constexpr const char* takeDeleted = "Take {n} deleted."; // msg.takes.deleted
inline constexpr const char* pressPlay =
    "Press Play in your DAW to hear Take {n} with your song.";          // msg.takes.pressPlay
inline constexpr const char* descriptionCopied = "Description copied."; // msg.takes.copied
inline constexpr const char* takePlaced =
    "Take {n} placed on this track. Undo in REAPER with Ctrl/Cmd+Z.";                   // msg.takes.placed
inline constexpr const char* exportSaved = "Saved {file name}.";                        // msg.export.saved
inline constexpr const char* exportMidi = "Export MIDI…";                               // ui.takes.menuExportMidi
inline constexpr const char* exportMidiBody = "Saves the take's notes as a MIDI file."; // tip.takes.exportMidi
inline constexpr const char* exportScore = "Export score (MusicXML)…";                  // ui.takes.menuExportScore
inline constexpr const char* exportScoreBody =
    "Saves the take's notes as a score for notation apps.";                              // tip.takes.exportScore
inline constexpr const char* menuNotesAgain = "Write out notes again";                   // ui.takes.menuNotesAgain
inline constexpr const char* notesAgainBody = "Writes out this take's notes once more."; // tip.takes.writeNotesAgain
inline constexpr const char* menuPlaceNotes = "Place notes on new track";                // ui.takes.menuPlaceNotes
inline constexpr const char* placeNotesBody = "Adds a MIDI track below with this take's notes."; // tip.takes.placeNotes
inline constexpr const char* placeNotesTip = "Add an instrument to the new track to hear them.";
inline constexpr const char* notesPlaced =
    "Notes placed. Add an instrument to the new track to hear them."; // msg.notes.placed
inline constexpr const char* reasonNotesFailed =
    "The notes for this take aren't written out. Use Write out notes again."; // ui.takes.reasonNotesFailed
inline constexpr const char* generationCancelled =
    "Generation cancelled. Finished takes are kept."; // msg.generate.cancelled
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
inline constexpr const char* listenSilent =
    "Sideman heard only silence: nothing reached its Song input. Send your mix or a bus to Sideman's sidechain, then "
    "listen again."; // err.listenSilent
inline constexpr const char* analysisFailed =
    "Sideman couldn't finish listening to the song: the sound engine reported a problem. Suggestions stay general, and "
    "you can still generate."; // err.analysisFailed
inline constexpr const char* generateFailed =
    "Sideman couldn't finish the {part}: the sound engine reported a problem. Try again; if it keeps happening, copy "
    "the diagnostics for support."; // err.generateFailed
inline constexpr const char* engineStoppedDuringJob =
    "Sideman stopped working on this: the sound engine closed unexpectedly. Restart the engine, then try "
    "again."; // err.engineStoppedDuringJob
inline constexpr const char* downloadOffline =
    "The download stopped: Sideman can't reach the download server. Check your internet connection, then resume; "
    "Sideman continues where it stopped."; // err.downloadOffline
inline constexpr const char* downloadServer =
    "The download stopped: the download server didn't respond as expected. Try again in a few "
    "minutes."; // err.downloadServer
inline constexpr const char* diskFull =
    "Not enough disk space: {free} free, {needed} needed. Free up space on this disk, then try again."; // err.diskFull
inline constexpr const char* folderReadOnly =
    "Sideman can't save files in {path}: the folder is read-only. Check the folder's permissions, then try "
    "again."; // err.folderReadOnly
inline constexpr const char* fileDamaged =
    "A downloaded file was damaged, so Sideman removed it. Download it again to continue."; // err.fileDamaged
inline constexpr const char* downloadAgain = "Download again";
inline constexpr const char* unknown =
    "Something went wrong in the sound engine, and Sideman saved the details for support. Try again; if it keeps "
    "happening, copy the diagnostics."; // err.unknown
inline constexpr const char* fitFailed =
    "Sideman couldn't fit Take {n} to {bpm} BPM: the sound engine reported a problem. The take still plays at its old "
    "tempo."; // err.fitFailed
inline constexpr const char* placeFailed =
    "Sideman couldn't place the take: REAPER didn't accept the new item. Check that the project's media folder can be "
    "written to, then try again."; // err.placeFailed
inline constexpr const char* takeAudioMissing =
    "Audio missing: Sideman can't find this take's file. It may have been moved or deleted."; // err.takeAudioMissing
inline constexpr const char* exportFailed =
    "Sideman couldn't save {file name}: {reason}. Choose another folder, then try again."; // err.exportFailed
inline constexpr const char* exportReason = "the folder can't be written to";
inline constexpr const char* notesFailed =
    "Sideman couldn't write out the notes for Take {n}. The audio take is fine."; // err.notesFailed
inline constexpr const char* placeNotesFailed =
    "Sideman couldn't place the notes: REAPER didn't accept the new track. Try again."; // err.placeNotesFailed
inline constexpr const char* polishFailed = "Sideman couldn't polish this description: the sound engine is busy or "
                                            "reported a problem. Your text is unchanged."; // err.polishFailed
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
inline constexpr const char* suggestionsTitle = "Suggestions";                 // the carousel's name for screen readers
inline constexpr const char* polish = "Polish";                                // ui.describe.polish
inline constexpr const char* polishUse = "Use this";                           // ui.describe.polishUse
inline constexpr const char* polishKeep = "Keep mine";                         // ui.describe.polishKeep
inline constexpr const char* reasonPolishEmpty = "Write a description first."; // ui.describe.reasonPolishEmpty
inline constexpr const char* reasonPolishEngine = "Waiting for the sound engine…"; // ui.describe.reasonPolishEngine
inline constexpr const char* chooseInstrument =
    "Choose the instrument Sideman should play.";                               // ui.describe.chooseInstrument
inline constexpr const char* ghostNoInstrument = "Choose an instrument first."; // ui.describe.ghostNoInstrument
inline constexpr const char* variationsTitle = "Variations";                    // ui.describe.variations
inline constexpr const char* variationsNeedChips =
    "Variations need a description with chips. Pick a suggestion first."; // ui.describe.variationsNeedChips
} // namespace describe

// Screen-reader announcements and read-aloud values (UX_SPEC §9.5, §11).
namespace a11y
{
inline constexpr const char* analysisDone =
    "Sideman finished listening: {bpm} BPM, {metre}, {key}.";     // a11y.analysisDone
inline constexpr const char* takesReady = "{count} takes ready."; // a11y.takesReady
inline constexpr const char* takeReady = "Take ready.";
inline constexpr const char* notesReady = "Notes ready for Take {n}.";                       // a11y.notesReady
inline constexpr const char* downloadDone = "The sound engine is ready.";                    // a11y.downloadDone
inline constexpr const char* placed = "Take {n} placed on this track.";                      // a11y.placed
inline constexpr const char* deleted = "Take {n} deleted. Press Ctrl/Cmd+Z to undo.";        // a11y.deleted
inline constexpr const char* song = "Song from {start} to {end}, {bpm} BPM, {metre}, {key}"; // the song card's value
inline constexpr const char* card = "{instrument}, quality {quality}, {length}, {notes}, {selected}"; // a take card's
inline constexpr const char* selected = "selected";
inline constexpr const char* notSelected = "not selected";
inline constexpr const char* notesReadyState = "notes ready";
inline constexpr const char* notesWritingState = "notes being written";
inline constexpr const char* notesFailedState = "notes failed";
inline constexpr const char* noNotesState = "no notes";
} // namespace a11y

// Tooltips of the catalogue (UX_SPEC §8): a title, a body and, for some, a tip line. Every interactive control has one,
// also used as its accessible description.
struct Tooltip
{
    const char* title = "";
    const char* body = "";
    const char* hint = nullptr;
};

namespace tips
{
inline constexpr Tooltip engine{.title = "Sound engine",
                                .body =
                                    "Shows whether Sideman is ready and where it runs: this computer's processor or "
                                    "graphics card.",
                                .hint = "Click for details and to restart it."}; // tip.header.engine
inline constexpr Tooltip settings{
    .title = "Settings",
    .body = "Sound engine files, performance, notes, takes, appearance and help."}; // tip.header.settings
inline constexpr Tooltip restart{
    .title = "Restart engine",
    .body = "Stops the sound engine and starts it again. Unfinished work is cancelled."}; // tip.engine.restart
inline constexpr Tooltip welcomeDownload{
    .title = "Download",
    .body =
        "Starts the one-time download of the sound engine. You can pause it and keep working."}; // tip.welcome.download
inline constexpr Tooltip welcomeNotNow{
    .title = "Not now", .body = "Look around first. You can start the download any time."}; // tip.welcome.notNow
inline constexpr Tooltip welcomeIncluded{
    .title = "What's included", .body = "The parts of the sound engine and their sizes."}; // tip.welcome.included
inline constexpr Tooltip downloadPause{.title = "Pause download",
                                       .body = "Stops the download for now."}; // tip.download.pause
inline constexpr Tooltip downloadResume{.title = "Resume download",
                                        .body = "Continues where it stopped."}; // tip.download.resume
inline constexpr Tooltip grab{.title = "Grab from project",
                              .body =
                                  "Reads your other tracks instantly, without playing them. Uses the time selection, "
                                  "else the loop, else up to 4 minutes from the start.",
                              .hint = "Mute tracks you don't want Sideman to hear."}; // tip.listen.grab
inline constexpr Tooltip drop{.title = "Drop a bounce",
                              .body = "Drop an audio file of your song: WAV, AIFF, FLAC, MP3 or OGG.",
                              .hint =
                                  "Use at least 10 seconds; 30 seconds or more gives the best fit."}; // tip.listen.drop
inline constexpr Tooltip trackPicker{.title = "Tracks Sideman hears",
                                     .body = "Choose which tracks Grab from project reads. Muted tracks are left out "
                                             "unless you tick them."}; // tip.listen.trackPicker
inline constexpr const char* tempoMapped = "Your project runs at {bpm} BPM. Sideman plays the part at {generated} BPM "
                                           "and fits it to your tempo."; // tip.song.tempoMapped
inline constexpr const char* metreMapped = "Sideman plays {metre} as {played}, which may not match your bars exactly. "
                                           "2/4, 3/4, 4/4 and 6/8 work best."; // tip.song.metreMapped
inline constexpr Tooltip songWaveform{.title = "Your song",
                                      .body = "{length} of your song, {source}."}; // tip.song.waveform
inline constexpr const char* sourceGrab = "grabbed from {tracks}"; // how the song was captured (UX_SPEC §6.5)
inline constexpr const char* sourceListen = "listened while playing";
inline constexpr const char* sourceDrop = "dropped file {name}";
inline constexpr Tooltip replace{
    .title = "Replace the song",
    .body = "Capture a different section of your song. Your takes are kept."}; // tip.song.replace
inline constexpr Tooltip tempo{.title = "Tempo",
                               .body = "From your project. The part is played at this tempo and locked to your grid.",
                               .hint = "No need to write the tempo in the description."}; // tip.song.tempo
inline constexpr Tooltip metre{.title = "Time signature",
                               .body = "From your project.",
                               .hint = "Sideman follows 2/4, 3/4, 4/4 and 6/8 most reliably."}; // tip.song.metre
inline constexpr Tooltip key{.title = "Key",
                             .body = "What Sideman heard in your song. Click to change it.",
                             .hint = "For modal songs, choose the closest major or minor key."}; // tip.song.key
inline constexpr Tooltip keyAuto{
    .title = "Let Sideman decide",
    .body = "No key is set; each take is played in the key that fits best and shows it."}; // tip.song.keyAuto
inline constexpr Tooltip style{
    .title = "What Sideman heard",
    .body = "Style words from listening to your song. They shape the suggestions."}; // tip.song.style
inline constexpr Tooltip editor{.title = "Description",
                                .body = "Tell Sideman how the part should sound and be played.",
                                .hint = "Specific beats vague: “warm fingerstyle bass, laid-back” works better than "
                                        "“nice bass”."};                       // tip.describe.editor
inline constexpr Tooltip previousSuggestions{.title = "Previous suggestions"}; // tip.describe.previous
inline constexpr Tooltip nextSuggestions{.title = "Next suggestions"};         // tip.describe.next
inline constexpr Tooltip moreSuggestions{.title = "More suggestions",
                                         .body = "Shows a new set of suggestions."}; // tip.describe.more
inline constexpr Tooltip counter{.title = "Description length",
                                 .body = "Descriptions can be up to 400 characters."}; // tip.describe.counter
inline constexpr Tooltip polish{.title = "Polish",
                                .body =
                                    "Rewrites your description in the phrasing Sideman understands best. You'll see "
                                    "the changes and can undo them.",
                                .hint = "Works best on short descriptions."}; // tip.describe.polish
inline constexpr Tooltip polishUse{
    .title = "Use this", .body = "Replaces your description with the polished one."}; // tip.describe.polishUse
inline constexpr Tooltip polishKeep{.title = "Keep mine",
                                    .body = "Discards the polished version."}; // tip.describe.polishKeep
inline constexpr Tooltip variations{
    .title = "Variations",
    .body = "Three versions of your description, each changing one or two ideas.",
    .hint = "Generate two variations to hear what a word changes."}; // tip.describe.variations
inline constexpr Tooltip addSound{
    .title = "Sound",
    .body = "The instrument's type and tone, e.g. “upright bass”, “warm”, “punchy”.",
    .hint = "Texture words like warm, crisp or airy also shape the mix."}; // tip.describe.addSound
inline constexpr Tooltip addPlaying{
    .title = "Playing",
    .body = "Technique and role, e.g. “walking”, “arpeggiated”, “locked to the kick”."}; // tip.describe.addPlaying
inline constexpr Tooltip addFeel{
    .title = "Feel",
    .body = "Rhythm, groove and energy, e.g. “laid-back”, “driving”, “half-time feel”."}; // tip.describe.addFeel
inline constexpr Tooltip addStyle{
    .title = "Style",
    .body = "Genre, era and production, e.g. “70s soul”, “modern trap”, “live recording”.",
    .hint = "Describe eras and genres rather than specific artists."}; // tip.describe.addStyle
inline constexpr Tooltip quality{.title = "Quality",
                                 .body = "Draft is quickest for trying ideas; Best is the most detailed.",
                                 .hint =
                                     "Find the right description in Draft, then use Refine this take to render it in "
                                     "Best."}; // tip.generate.quality
inline constexpr Tooltip takes{.title = "Takes",
                               .body = "How many versions to make. Each take is a different performance of the same "
                                       "description."}; // tip.generate.takes
inline constexpr Tooltip length{.title = "Length",
                                .body = "How long the part is while there's no song yet."}; // tip.generate.length
inline constexpr Tooltip generate{.title = "Generate",
                                  .body =
                                      "Sideman writes the part in the background; you can keep working or close the "
                                      "window."}; // tip.generate.generate
inline constexpr Tooltip cancelGenerate{
    .title = "Cancel", .body = "Stops writing the part. Finished takes are kept."}; // tip.generate.cancel
inline constexpr Tooltip card{.title = "Take {n}",
                              .body =
                                  "Click to choose it; you hear it with your song while your DAW plays. Drag it onto "
                                  "a track to place the audio."}; // tip.takes.card
inline constexpr Tooltip monitor{
    .title = "With song or alone",
    .body = "Hear the take with the rest of the song on this track, or on its own."}; // tip.takes.monitor
inline constexpr Tooltip level{.title = "Take level",
                               .body = "How loud the takes play, from −60 to +12 dB."}; // tip.takes.level
inline constexpr Tooltip muted{.title = "Takes muted",
                               .body =
                                   "Take playback is off, so the takes are silent. Click to turn it on; if your DAW "
                                   "automates it, the automation decides."}; // tip.takes.muted
inline constexpr const char* mutedBadge = "Takes muted";                     // ui.takes.mutedBadge
inline constexpr Tooltip notes{.title = "Notes",
                               .body = "Drag into your DAW as MIDI; click to show the notes.",
                               .hint = nullptr}; // tip.takes.notes (N)
inline constexpr Tooltip notesWriting{.title = "Writing out the notes…",
                                      .body = "The audio take is ready to use meanwhile.",
                                      .hint = nullptr}; // tip.takes.notesWriting
inline constexpr Tooltip notesFailed{.title = "Notes not written out",
                                     .body = "Sideman couldn't write out the notes for this take.",
                                     .hint = "Use Write out notes again in the take's menu."}; // tip.takes.notesFailed
inline constexpr Tooltip notesOff{.title = "Write out the notes",
                                  .body = "Writes out the notes for this take.",
                                  .hint = nullptr}; // tip.takes.notesOff
inline constexpr Tooltip notesUnavailable{.title = "Notes",
                                          .body = "Notes are written out for pitched instruments.",
                                          .hint = nullptr}; // tip.takes.notesUnavailable
} // namespace tips

// The first-session tour (UX_SPEC §6.16).
namespace tour
{
inline constexpr const char* title = "Tour";
inline constexpr const char* next = "Next"; // ui.tour.next
inline constexpr const char* skip = "Skip"; // ui.tour.skip
inline constexpr const char* done = "Done"; // ui.tour.done
inline constexpr const char* listenReaper = "Start here: let Sideman hear your song. Grab it from your project, listen "
                                            "while it plays, or drop a bounce."; // ui.tour.listenReaper
inline constexpr const char* listen =
    "Start here: let Sideman hear your song. Listen while it plays, or drop a bounce."; // ui.tour.listen
inline constexpr const char* describe =
    "Pick the instrument and a suggestion, or describe the part in your own words."; // ui.tour.describe
inline constexpr const char* generateReaper =
    "Generate takes, hear them with your song, and place the best one on this track."; // ui.tour.generateReaper
inline constexpr const char* generate =
    "Generate takes, hear them with your song, and drag the best one onto a track."; // ui.tour.generate
} // namespace tour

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
inline constexpr const char* reduceMotionBody =
    "Shortens or turns off animations and blur.";                         // tip.settings.reduceMotion
inline constexpr const char* title = "Settings";                          // ui.settings.title
inline constexpr const char* open = "Settings";                           // the header's button
inline constexpr const char* sectionEngine = "Sound engine";              // ui.settings.sectionEngine
inline constexpr const char* sectionPerformance = "Performance";          // ui.settings.sectionPerformance
inline constexpr const char* sectionNotes = "Notes";                      // ui.settings.sectionNotes
inline constexpr const char* sectionTakes = "Takes";                      // ui.settings.sectionTakes
inline constexpr const char* notesAuto = "Write out notes automatically"; // ui.settings.notesAuto
inline constexpr const char* notesAutoBody =
    "Notes for pitched takes are ready as soon as the take is."; // tip.settings.notesAuto
inline constexpr const char* midiTiming = "MIDI timing";         // ui.settings.midiTiming
inline constexpr const char* midiTimingBody =
    "As played keeps the feel; Quantised snaps notes to the grid.";                        // tip.settings.midiTiming
inline constexpr const char* asPlayed = "As played";                                       // ui.settings.asPlayed
inline constexpr const char* quantised = "Quantised";                                      // ui.settings.quantised
inline constexpr const char* pitchBends = "Include pitch bends (single-line instruments)"; // ui.settings.pitchBends
inline constexpr const char* pitchBendsTitle = "Include pitch bends";                      // tip.settings.pitchBends
inline constexpr const char* pitchBendsBody = "Adds bends and slides to single-line parts.";
inline constexpr const char* sectionAppearance = "Appearance"; // ui.settings.sectionAppearance
inline constexpr const char* sectionAbout = "About";           // ui.settings.sectionAbout
inline constexpr const char* sectionHelp = "Help";             // ui.settings.sectionHelp
inline constexpr const char* tips = "Show tips and hints";     // ui.settings.tips
inline constexpr const char* tipsBody =
    "Tip lines, description tips and the tour. Warnings always show.";          // tip.settings.tips
inline constexpr const char* tour = "Show the tour again";                      // ui.settings.tour
inline constexpr const char* userGuide = "User guide";                          // ui.settings.userGuide
inline constexpr const char* userGuideBody = "Opens the Sideman user guide.";   // tip.settings.userGuide
inline constexpr const char* folder = "Folder: {path}";                         // ui.settings.folder
inline constexpr const char* showFolderBody = "Opens the sound engine folder."; // tip.settings.showFolder
inline constexpr const char* componentRow = "{component} · {size} · {status}";  // ui.settings.componentRow
inline constexpr const char* statusReady = "Ready";                             // ui.settings.statusReady
inline constexpr const char* statusMissing = "Not downloaded";                  // ui.settings.statusMissing
inline constexpr const char* statusDownloading = "Downloading {percent}";       // ui.settings.statusDownloading
inline constexpr const char* statusPaused = "Paused";                           // ui.settings.statusPaused
inline constexpr const char* statusChecking = "Checking…";                      // ui.settings.statusChecking
inline constexpr const char* statusDamaged = "Damaged";                         // ui.settings.statusDamaged
inline constexpr const char* componentDownload = "Download ({size})";           // ui.settings.componentDownload
inline constexpr const char* componentRepair = "Repair";                        // ui.settings.componentRepair
inline constexpr const char* componentDelete = "Delete";                        // ui.settings.componentDelete
inline constexpr const char* deleteTitle = "Delete {component}";                // tip.settings.delete
inline constexpr const char* deleteBody = "Frees {size}. Sideman downloads it again when it's needed.";
inline constexpr const char* deleteConfirm =
    "Delete {component} ({size})? Sideman downloads it again when it's needed.";      // ui.settings.deleteConfirm
inline constexpr const char* componentDeleted = "{component} deleted: {size} freed."; // msg.settings.componentDeleted
inline constexpr const char* deleteWhileWriting =
    "Sideman can delete {component} once it has finished writing the part. Try again then."; // err.deleteWhileWriting
inline constexpr const char* deleteFailed =
    "Sideman couldn't delete {component}: its files are in use or the folder is read-only. Close other programs "
    "using the sound engine folder, then try again.";                                     // err.componentDeleteFailed
inline constexpr const char* downloadBody = "Downloads it now ({size}).";                 // tip.settings.download
inline constexpr const char* repairBody = "Downloads a fresh copy of its damaged files."; // tip.settings.repair
inline constexpr const char* total = "Total on disk: {size}";                             // ui.settings.total
inline constexpr const char* device = "Device";                                           // ui.settings.device
inline constexpr const char* deviceBody =
    "Where the sound engine runs. A graphics card is faster when one is available."; // tip.settings.device
inline constexpr const char* deviceAuto = "Automatic (recommended)";                 // ui.settings.deviceAuto
inline constexpr const char* deviceCpu = "This computer's processor";                // ui.settings.deviceCpu
inline constexpr const char* deviceIntegrated = "{name} (integrated, slower)";       // ui.settings.deviceIntegrated
inline constexpr const char* defaultQuality = "Default quality";                     // ui.settings.defaultQuality
inline constexpr const char* defaultQualityBody =
    "The quality new Sideman windows start with."; // tip.settings.defaultQuality
inline constexpr const char* qualityRecommended =
    "{quality} (recommended for this computer)";       // ui.settings.qualityRecommended
inline constexpr const char* memory = "Memory budget"; // ui.settings.memory
inline constexpr const char* memoryBody =
    "How much memory the sound engine may use; lower values free memory sooner."; // tip.settings.memory
inline constexpr const char* memoryAuto = "Automatic";                            // ui.settings.memoryAuto
inline constexpr const char* autoSelect = "Hear the first take automatically";    // ui.settings.autoSelect
inline constexpr const char* autoSelectBody =
    "When takes are ready, the first one becomes the take you hear while your DAW plays."; // tip.settings.autoSelect
inline constexpr const char* embed = "Embed takes in this project";                        // ui.settings.embed
inline constexpr const char* embedBody =
    "Stores this project's takes inside the project, so it opens complete on another computer. Makes the project file "
    "larger.";                                                                                // tip.settings.embed
inline constexpr const char* theme = "Theme";                                                 // ui.settings.theme
inline constexpr const char* themeBody = "Dark, light, or the same as your system.";          // tip.settings.theme
inline constexpr const char* dark = "Dark";                                                   // ui.settings.dark
inline constexpr const char* light = "Light";                                                 // ui.settings.light
inline constexpr const char* matchSystem = "Match system";                                    // ui.settings.matchSystem
inline constexpr const char* on = "On";                                                       // ui.settings.on
inline constexpr const char* off = "Off";                                                     // ui.settings.off
inline constexpr const char* version = "Sideman {version}";                                   // ui.settings.version
inline constexpr const char* licences = "Open-source licences";                               // ui.settings.licences
inline constexpr const char* licencesBody = "Opens the licence notices in your text viewer."; // tip.settings.licences
inline constexpr const char* diagnosticsBody = "Copies technical details for support."; // tip.settings.diagnostics
inline constexpr const char* diagnostics = "Copy diagnostics";                          // ui.settings.diagnostics
inline constexpr const char* diagnosticsCopied =
    "Diagnostics copied. Paste them into your message to support."; // msg.settings.diagnosticsCopied
inline constexpr const char* licencesMissing =
    "Sideman couldn't open {document}: the file is missing from this installation. Reinstall Sideman to restore "
    "it."; // err.fileMissingFromInstall
} // namespace settings
} // namespace sideman::strings
