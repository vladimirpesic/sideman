#pragma once

#include "Notes.h"
#include "Preferences.h"
#include "SidemanCore.h"
#include "SongRecorder.h"
#include "TakePlayer.h"
#include "common/HostContext.h"
#include "common/Json.h"
#include "common/StateCodec.h"
#include "common/StorageLocations.h"
#include "common/TakeStore.h"
#include "reaper/ReaperBridge.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sideman
{
// The song, the description and the takes of one plugin instance, and the jobs that connect them (plan §5, §8.5;
// tasks P7.2–P7.6). The processor owns it, so a generation goes on while the editor is closed. Message thread only;
// every change is announced through changes().
class Session final
    : private juce::ChangeListener
    , private juce::Timer
{
public:
    static constexpr double longestSongSeconds = 240.0; // plan §6.7
    static constexpr double shortestSongSeconds = 10.0;
    // Without a song, the part's length when the host has no usable time selection or loop (UX_SPEC §6.8).
    static constexpr std::array<double, 4> partLengths{15.0, 30.0, 60.0, 120.0};
    static constexpr double defaultPartSeconds = 30.0;

    enum class SongState
    {
        none,
        analysing,
        ready,
        failed,
    };

    struct Song
    {
        juce::File file;              // the capture in the cache
        std::string source;           // "grab" or "file"
        std::string name;             // the dropped file's name, or the grabbed tracks
        double startSeconds = 0.0;    // where the song starts in the project
        double durationSeconds = 0.0; // as captured, at most longestSongSeconds
        double bpm = 120.0;           // the host's, at the song's start
        TimeSignature signature;
        std::optional<std::string> keyscale; // nothing until known, or when the estimate is unsure
        double keyConfidence = 0.0;
        bool keyPinned = false; // the user chose the key, or Let Sideman decide: the analysis leaves it
        // The song changes key (the main key covers less than 80 % of it), and its key timeline: seconds from the
        // song's start and the key of each part.
        bool changesKey = false;

        struct KeySegment
        {
            double startSeconds = 0.0;
            double endSeconds = 0.0;
            std::string keyscale;
        };

        std::vector<KeySegment> keySegments;
        std::string caption;             // what Sideman heard (style)
        std::vector<std::string> genres; // the style chip
        std::string analysisId;
        SongState state = SongState::none;
        std::string error;           // the failure's error code
        std::vector<float> overview; // peak per 1/100 s for the song card's waveform
        bool cutAtLimit = false;     // only its first four minutes are used (a long file, or listening that long)
    };

    enum class ListenState
    {
        idle,
        waiting,   // for Play
        listening, // recording the Song input
    };

    struct Generation
    {
        std::string jobId; // the tracker's id; empty when nothing is generating
        bool withSong = true;
        std::string phase;
        std::int64_t step = 0;
        std::int64_t total = 0;
        std::optional<double> etaSeconds;
        std::string error;
        double startSeconds = 0.0; // where the takes go in the project
        double bpm = 120.0;
        TimeSignature signature;
        std::string description; // as the user wrote it
        std::string instrument;  // the instrument it plays
        bool cancelled = false;  // the last generation was cancelled (for the toast), until the next one starts
        double startedMs = 0.0;  // when it was submitted (Time::getMillisecondCounterHiRes)
    };

    // A deleted take and where it was, for Undo.
    struct RemovedTake
    {
        TakeInfo take;
        std::size_t index = 0;
        bool wasActive = false;
    };

    // Where a part generated without a song goes: the time selection (REAPER) or the host's loop when it is 10 s to
    // 4 min long, else partLength() seconds from the start of the bar at the playhead (UX_SPEC §6.8).
    struct Span
    {
        enum class Source
        {
            timeSelection,
            loop,
            length,
        };

        Source source = Source::length;
        double startSeconds = 0.0;
        double lengthSeconds = defaultPartSeconds;
        int firstBar = 1;
        int lastBar = 1;
    };

    // `sampleRate` gives the host's rate (0 before playback was prepared); `save` stores the session state with the
    // project (the processor's setSession).
    // `songInputConnected` tells whether the host feeds the Song input (the sidechain bus is enabled).
    Session(SidemanCore& sidemanCore, ReaperBridge& reaperBridge, HostContext& hostContext, TakePlayer& takePlayer,
            SongRecorder& songRecorder, std::optional<StorageLocations> locations, std::function<double()> sampleRate,
            std::function<bool()> songInputConnected, std::function<void(const SessionState&)> saveState);
    ~Session() override;

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;

    [[nodiscard]] juce::ChangeBroadcaster& changes() noexcept { return broadcaster; }

    // A saved session (the processor's state), restored when the project opens.
    void restore(const SessionState& state);

    // --- the song (Listen) ---
    [[nodiscard]] const Song& song() const noexcept { return current; }

    // A dropped audio file, decoded and stored in the cache (its first four minutes), then analysed. Errors
    // "unreadable_audio", and "song_too_short" with the song's whole seconds as its message.
    // `startSeconds` is where the audio starts in the project (the playhead or bar 1, UX_SPEC §6.4).
    Result<void> useFile(const juce::File& file, double startSeconds = 0.0);
    // Whether a dropped file can be used (its extension is one Sideman reads).
    [[nodiscard]] bool canRead(const juce::File& file);

    // Where the playhead is: its time, and its bar when the host reports musical position.
    struct Playhead
    {
        double seconds = 0.0;
        std::optional<int> bar;
    };

    [[nodiscard]] Playhead playhead() const;
    // REAPER only: the unmuted tracks except Sideman's own over the time selection (else the loop, else the project
    // start), mixed by REAPER, with their MIDI notes for the key estimator; then analysed.
    Result<void> grabFromProject();
    [[nodiscard]] bool canGrab() const;

    // The tracks Grab from project reads (UX_SPEC §6.2): the ones the user ticked in the track picker, kept with the
    // project; until then every unmuted track but Sideman's own.
    struct GrabTrack
    {
        std::string guid;
        int number = 0;
        std::string name;
        bool muted = false;
        bool chosen = false;
    };

    [[nodiscard]] Result<std::vector<GrabTrack>> grabTracks() const;
    void setGrabChoice(std::vector<std::string> guids);
    // Whether Grab reads `track`, given the user's choice (none yet: every unmuted track but Sideman's own).
    [[nodiscard]] static bool grabbed(const ReaperTrack& track, const std::optional<std::vector<std::string>>& choice);

    // The section Grab from project would read now (REAPER), for the caption under it (UX_SPEC §6.2).
    [[nodiscard]] std::optional<ReaperSection> grabSection() const;
    // Grab reads at most this much of a project (the first 4 minutes).
    static constexpr double grabLongestSeconds = 240.0;
    // Listen while playing (UX_SPEC §6.3): waits for Play, then records the Song input until the host stops, the loop
    // ends or four minutes pass; the song is then analysed like a dropped one.
    void startListening();
    // Keeps what has been heard so far.
    void stopListening();
    void cancelListening();
    [[nodiscard]] ListenState listenState() const;
    [[nodiscard]] double listenedSeconds() const;
    // Nothing reaches the Song input: it is not connected, or 3 s of listening brought only silence.
    [[nodiscard]] bool songInputQuiet() const;
    [[nodiscard]] std::vector<float> livePeaks() const;
    // A listen that ended without a song ("listen_silent", or "song_too_short" with the seconds), once.
    std::optional<Error> takeListenError();
    void setKey(std::optional<std::string> keyscale);
    // Replace: back to the ways in; the takes stay.
    void clearSong();

    // --- the description (Describe) ---
    // The instrument Sideman plays; empty in a new Sideman until one is chosen (UX_SPEC §5.4 "No instrument chosen").
    [[nodiscard]] const std::string& instrument() const noexcept { return part; }

    void setInstrument(std::string track);
    // A new Sideman's instrument from its track's name (UX_SPEC §6.6): chosen only while there is none, so renaming
    // the track later changes nothing. Returns whether the name chose it.
    bool nameTrack(std::string_view trackName);

    [[nodiscard]] const std::string& description() const noexcept { return text; }

    void setDescription(std::string description);

    // Polish (UX_SPEC §6.7, ADR-052): the description rewritten by the engine and filtered to the part, offered as a
    // change the user takes or leaves.
    struct Polish
    {
        std::string jobId;     // the tracker's id while it runs
        std::string source;    // the description it rewrites
        std::string result;    // the rewrite, once ready
        std::string checkJson; // the description check of the rewrite (prompts-check-result.json)
        std::string error;     // the error code when it failed
    };

    [[nodiscard]] const Polish& polishing() const noexcept { return polishState; }

    Result<void> polish();
    // Typing while it runs cancels it; Use this and Keep mine clear it.
    void cancelPolish();
    void clearPolish();

    // A chip of the description (UX_SPEC §6.7): its phrase, on (in the text) or off (dimmed, out of the text), the
    // phrases its menu offers instead, and where it goes back in when turned on again (its phrase number).
    struct Chip
    {
        std::string phrase;
        std::string dimension; // sound, playing, feel or style
        bool on = true;
        std::vector<std::string> alternatives;
        int slot = -1; // -1: at the end
    };

    // The description's chips, kept while the plugin is loaded (the description itself is kept with the project).
    [[nodiscard]] const std::vector<Chip>& chips() const noexcept { return chipList; }

    void setChips(std::vector<Chip> chips) { chipList = std::move(chips); }

    // --- generating (Generate) ---
    [[nodiscard]] std::string quality() const { return qualityName; }

    void setQuality(std::string quality);

    [[nodiscard]] int takeCount() const noexcept { return count; }

    void setTakeCount(int takes);

    // More options → Performance (UX_SPEC §7.7): New each time (nothing) or Keep #seed, which every take then uses.
    [[nodiscard]] std::optional<std::int64_t> keptPerformance() const noexcept { return keptSeed; }

    // Keep: the selected take's performance, else the last take's, else a new number.
    void keepPerformance();
    void newPerformanceEachTime();
    // Refine this take (UX_SPEC §6.9): its description, instrument and quality, keeping its performance.
    void refineTake(const std::string& id);

    // The computer's defaults (plan §8.7: the tier's quality; 1 take on the processor, 2 on a graphics card), for a
    // project that has not chosen its own.
    void applyDefaults(const std::string& quality, int takes);

    [[nodiscard]] const Generation& generation() const noexcept { return running; }

    // The generation waits in the engine behind another Sideman's (UX_SPEC §6.15): still queued there a moment after
    // it was submitted. Generations are the only jobs of the engine's heavy worker, one per instance at a time.
    [[nodiscard]] bool generationWaiting() const;

    [[nodiscard]] Span songlessSpan() const;

    [[nodiscard]] double partLength() const noexcept { return lengthSeconds; }

    void setPartLength(double seconds);

    // Why Generate is not possible now (empty when it is).
    [[nodiscard]] std::string generateBlocker() const;
    Result<void> generate();
    void cancelGeneration();

    // --- takes (Takes) ---
    [[nodiscard]] const std::vector<TakeInfo>& takes() const noexcept { return store.all(); }

    // The project's length in seconds, from REAPER (the song card's position bar).
    [[nodiscard]] std::optional<double> projectLength() const { return reaper.projectLength(); }

    // The tray's "Press Play" hint (UX_SPEC §5.6): shown while there are takes and the DAW has not played since the
    // first ones, once per session.
    [[nodiscard]] bool pressPlayHint();

    [[nodiscard]] const std::string& activeTake() const noexcept { return active; }

    void setActiveTake(const std::string& id);
    // Returns what Undo needs to put the take back.
    std::optional<RemovedTake> deleteTake(const std::string& id);
    void restoreTake(const RemovedTake& removed);
    // Reorder (UX_SPEC §6.9): the take moves to `index` in the tray.
    void moveTake(const std::string& id, std::size_t index);
    // REAPER: Place on track (UX_SPEC §6.10) and ▶ Play from the take's start (§6.9).
    [[nodiscard]] bool canPlace() const;
    [[nodiscard]] bool canPlayFrom() const;
    Result<void> placeTake(const std::string& id);
    Result<void> playFromTake(const std::string& id);
    // The take's file name for drags and exports: "Sideman {Instrument} {bpm}bpm {key} take{n}" (UX_SPEC §6.10).
    [[nodiscard]] std::string exportName(const std::string& id) const;
    // Fit to new tempo (UX_SPEC §6.11): the project's tempo at a take's start differs from the tempo it was made at by
    // more than 0.5 %. The take keeps playing at its old tempo until the fitted one is ready.
    [[nodiscard]] std::optional<double> projectTempoAt(double seconds) const;
    [[nodiscard]] bool tempoChanged(const std::string& id) const;
    [[nodiscard]] bool fitting(const std::string& id) const;
    void fitTake(const std::string& id);
    // A fit that failed: the take's id, once.
    std::optional<std::string> takeFitFailure();
    // The take's waveform for its card: overviewPeaks peaks (0–1, scaled to the loudest), read in the background on
    // the first request; empty until then (changes() announces when it arrives).
    static constexpr std::size_t overviewPeaks = 256;
    [[nodiscard]] const std::vector<float>& takeOverview(const std::string& id);
    // Whether the take's audio is still there (a project opened on another computer may miss it).
    [[nodiscard]] bool takeAudioPresent(const std::string& id) const;
    // Where exports go (<app data>/exports, plan §8.9).
    [[nodiscard]] juce::File exportsFolder() const;
    // The project is being saved: takes still in the cache move into the kept takes (plan §8.9).
    void keepTakes();

    // Embed takes in this project (UX_SPEC §6.13): the takes' audio travels inside the project state.
    [[nodiscard]] bool embedsTakes() const noexcept { return saved.embedTakes; }

    void setEmbedTakes(bool embed);
    // The take as a WAV at the host's rate, 24-bit: in the exports folder under exportName() (drag-out), or at `target`
    // (Export audio…). Errors "take_missing", "write_failed" with the file's name.
    Result<juce::File> exportTake(const std::string& id, const juce::File& target = {});

    // --- notes (UX_SPEC §5.7, §6.12; plan §8.10; task P8.7) ---
    enum class NotesState
    {
        unavailable, // an instrument without notes (drums, percussion, fx)
        notWritten,  // not written out yet (automatic notes were off): a click writes them out
        writing,
        ready,
        failed,
    };

    // Whether takes of `instrument` get notes (the pitched instruments).
    [[nodiscard]] static bool hasNotes(std::string_view instrument);
    [[nodiscard]] NotesState notesState(const std::string& id) const;
    // Writes out the take's notes: audio.transcribe with its tempo, metre, key and bar, into <take>.notes.json. New
    // takes and fitted takes are written out automatically when the setting is on.
    void writeNotes(const std::string& id);
    // A transcription that failed: the take's id, once (the Takes banner, err.notesFailed).
    std::optional<std::string> takeNotesFailure();
    // The take's notes as written out; error "notes_missing".
    [[nodiscard]] Result<notation::Notes> notes(const std::string& id) const;
    // The notes as a Standard MIDI File, timed per the MIDI timing setting with pitch bends when that is on: in the
    // exports folder under exportName() (drag-out), or at `target` (Export MIDI…). Errors "notes_missing",
    // "write_failed".
    Result<juce::File> exportMidi(const std::string& id, const juce::File& target = {});
    // The notes as a MusicXML score at `target` (Export score…). Errors "notes_missing", "write_failed".
    Result<juce::File> exportScore(const std::string& id, const juce::File& target);
    // REAPER: Place notes on new track (UX_SPEC §6.12): a track below Sideman's, "{Instrument} notes (Sideman)", with
    // the notes as a MIDI item at the take's start, in one undo step.
    [[nodiscard]] bool canPlaceNotes() const;
    Result<void> placeNotes(const std::string& id);

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void timerCallback() override;
    Result<void> analyse(Song song, const juce::AudioBuffer<float>& audio, double sampleRate,
                         const std::vector<ReaperNote>& notes);
    void onAnalysisJob(const TrackedJob& job);
    void onGenerationJob(const TrackedJob& job);
    void loadActiveTake();
    // A take's audio at the host's rate for the player; nothing when the file cannot be read. Any thread.
    [[nodiscard]] static std::unique_ptr<TakePlayer::Take> readTake(const juce::File& file, double startSeconds,
                                                                    double hostRate);
    // overviewPeaks peaks of a take's file, scaled to the loudest; silence when it cannot be read. Any thread.
    [[nodiscard]] static std::vector<float> readOverview(const juce::File& file);
    void finishListening();
    void onFitJob(const std::string& takeId, const TrackedJob& job);
    void onNotesJob(const std::string& takeId, const TrackedJob& job);
    void setNotes(const std::string& takeId, const std::string& state);
    // Writes out the notes of every pitched take that has none (and whose audio is there) when the setting is on.
    void writeMissingNotes();
    [[nodiscard]] int takeNumber(const std::string& id) const;
    [[nodiscard]] std::string tempoState() const;
    // Keeps the embedded audio in step with the takes while embedding is on.
    void refreshEmbedded();
    void persist();
    [[nodiscard]] juce::File newInputFolder() const;
    [[nodiscard]] HostPosition hostNow() const;
    void restoreSong(const json::Value& root);
    void onPolishJob(const TrackedJob& job);
    // A key timeline in the form of the analysis's key object: changes_key and segments.
    void readKeyTimeline(const json::Value& key);
    void announce();

    SidemanCore& core;
    ReaperBridge& reaper;
    HostContext& host;
    TakePlayer& player;
    SongRecorder& recorder;
    std::optional<StorageLocations> storage;
    std::function<double()> hostRate;
    std::function<bool()> inputConnected;
    ListenState lastListenState = ListenState::idle;
    std::optional<Error> listenProblem;
    std::function<void(const SessionState&)> save;
    juce::ChangeBroadcaster broadcaster;
    juce::AudioFormatManager formats;

    Song current;
    std::string analysisJob;
    std::string part;
    std::string text;
    std::vector<Chip> chipList;
    Polish polishState;
    std::optional<std::vector<std::string>> grabChoice; // the tracks ticked in the track picker (their GUIDs)
    bool takesHeard = false;                            // the DAW has played while there were takes
    std::string qualityName = "good";
    int count = 2;
    bool settingsChosen = false; // quality and takes come from the project or the user, not the defaults
    std::optional<std::int64_t> keptSeed;
    std::map<std::string, std::string> fits; // take id → the fit's tracker job
    std::optional<std::string> fitFailure;
    std::map<std::string, std::string> transcriptions; // take id → its audio.transcribe tracker job
    std::optional<std::string> notesFailure;
    std::string lastTempoState;
    double lengthSeconds = defaultPartSeconds;
    Generation running;
    std::string projectId;
    TakeStore store;
    std::string active;
    double loadedRate = 0.0; // the host rate when the active take was loaded (0: the host had none yet)
    // The active take is read and resampled on this thread, then swapped in on the message thread (a long take takes a
    // moment, and the window stays responsive meanwhile); a load overtaken by a newer one is dropped.
    juce::ThreadPool loader{juce::ThreadPoolOptions{}.withThreadName("Sideman take loader").withNumberOfThreads(1)};
    std::uint64_t loadGeneration = 0;
    std::map<std::string, std::vector<float>> overviews; // take id → its card's waveform
    std::set<std::string> overviewsPending;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    SessionState saved; // what the project holds
    juce::SharedResourcePointer<Preferences> preferences;
};
} // namespace sideman
