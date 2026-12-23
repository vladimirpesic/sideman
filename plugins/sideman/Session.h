#pragma once

#include "SidemanCore.h"
#include "TakePlayer.h"
#include "common/HostContext.h"
#include "common/StateCodec.h"
#include "common/StorageLocations.h"
#include "common/TakeStore.h"
#include "reaper/ReaperBridge.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <functional>
#include <optional>
#include <string>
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
        std::string caption;             // what Sideman heard (style)
        std::vector<std::string> genres; // the style chip
        std::string analysisId;
        SongState state = SongState::none;
        std::string error;           // the failure's error code
        std::vector<float> overview; // peak per 1/100 s for the song card's waveform
    };

    struct Generation
    {
        std::string jobId; // the tracker's id; empty when nothing is generating
        std::string phase;
        std::int64_t step = 0;
        std::int64_t total = 0;
        std::optional<double> etaSeconds;
        std::string error;
    };

    // `sampleRate` gives the host's rate (0 before playback was prepared); `save` stores the session state with the
    // project (the processor's setSession).
    Session(SidemanCore& sidemanCore, ReaperBridge& reaperBridge, HostContext& hostContext, TakePlayer& takePlayer,
            std::optional<StorageLocations> locations, std::function<double()> sampleRate,
            std::function<void(const SessionState&)> saveState);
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
    Result<void> useFile(const juce::File& file);
    // REAPER only: the unmuted tracks except Sideman's own over the time selection (else the loop, else the project
    // start), mixed by REAPER, with their MIDI notes for the key estimator; then analysed.
    Result<void> grabFromProject();
    [[nodiscard]] bool canGrab() const;
    void setKey(std::optional<std::string> keyscale);
    // Replace: back to the ways in; the takes stay.
    void clearSong();

    // --- the description (Describe) ---
    [[nodiscard]] const std::string& instrument() const noexcept { return part; }

    void setInstrument(std::string track);

    [[nodiscard]] const std::string& description() const noexcept { return text; }

    void setDescription(std::string description);

    // --- generating (Generate) ---
    [[nodiscard]] std::string quality() const { return qualityName; }

    void setQuality(std::string quality);

    [[nodiscard]] int takeCount() const noexcept { return count; }

    void setTakeCount(int takes);

    [[nodiscard]] const Generation& generation() const noexcept { return running; }

    // Why Generate is not possible now (empty when it is).
    [[nodiscard]] std::string generateBlocker() const;
    Result<void> generate();
    void cancelGeneration();

    // --- takes (Takes) ---
    [[nodiscard]] const std::vector<TakeInfo>& takes() const noexcept { return store.all(); }

    [[nodiscard]] const std::string& activeTake() const noexcept { return active; }

    void setActiveTake(const std::string& id);
    void deleteTake(const std::string& id);
    // A copy of the take in the exports folder (for drag-out and Export audio…).
    Result<juce::File> exportTake(const std::string& id) const;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void timerCallback() override;
    Result<void> analyse(Song song, const juce::AudioBuffer<float>& audio, double sampleRate,
                         const std::vector<ReaperNote>& notes);
    void onAnalysisJob(const TrackedJob& job);
    void onGenerationJob(const TrackedJob& job);
    void loadActiveTake();
    void persist();
    [[nodiscard]] juce::File newInputFolder() const;
    [[nodiscard]] HostPosition hostNow() const;
    void announce();

    SidemanCore& core;
    ReaperBridge& reaper;
    HostContext& host;
    TakePlayer& player;
    std::optional<StorageLocations> storage;
    std::function<double()> hostRate;
    std::function<void(const SessionState&)> save;
    juce::ChangeBroadcaster broadcaster;
    juce::AudioFormatManager formats;

    Song current;
    std::string analysisJob;
    std::string part = "bass";
    std::string text;
    std::string qualityName = "good";
    int count = 2;
    Generation running;
    std::string projectId;
    TakeStore store;
    std::string active;
    SessionState saved; // what the project holds, including what the session does not manage (embedded takes)
};
} // namespace sideman
