#pragma once

#include "common/Result.h"
#include "common/TempoMap.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sideman
{
// A track of the REAPER project.
struct ReaperTrack
{
    void* handle = nullptr; // REAPER's MediaTrack*
    int number = 0;         // 1 for the first track
    std::string name;
    bool muted = false;
    bool own = false; // the track Sideman is on
    std::string guid; // REAPER's lasting name for the track ("{…}"), kept with the project's choices
};

// The part of the project Grab from project reads (plan §8.5): the time selection, else the loop range, else from the
// project start for at most the given length.
struct ReaperSection
{
    enum class Source
    {
        timeSelection,
        loop,
        projectStart,
    };

    double startSeconds = 0.0;
    double endSeconds = 0.0;
    Source source = Source::projectStart;
};

// A MIDI note of a grabbed track, in seconds from the section's start (notes.json of plan §8.5).
struct ReaperNote
{
    int pitch = 60;
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    int velocity = 100;
};

// Tracks mixed down by REAPER's audio accessors: interleaved, at the asked sample rate.
struct GrabbedAudio
{
    int sampleRate = 48'000;
    int channels = 2;
    std::vector<float> samples;
};

// What this REAPER offers Sideman (each a group of Appendix B functions, all found by name).
struct ReaperFeatures
{
    bool project = false;  // the project, its tracks and folder
    bool grab = false;     // audio accessors and the time selection
    bool notes = false;    // MIDI notes of items
    bool tempoMap = false; // tempo and time-signature markers
    bool undo = false;     // undo blocks
    bool place = false;    // media items from files (Place on track)
    bool placeNotes = false;
    bool transport = false; // play from a position
};

// REAPER's extension API for the plugin (task P6.2, plan Appendix B): found through IReaperHostApplication in the VST3
// version and the host extension "cockos.reaper_extension" in the CLAP version, each function by name; a missing
// function turns off only what needs it. Every call must come from the message thread (`onMessageThread` tells); errors
// "not_in_reaper", "not_message_thread", "reaper_function_missing", "reaper_failed".
class ReaperBridge
{
public:
    explicit ReaperBridge(std::function<bool()> onMessageThread);
    ~ReaperBridge();

    ReaperBridge(const ReaperBridge&) = delete;
    ReaperBridge& operator=(const ReaperBridge&) = delete;
    ReaperBridge(ReaperBridge&&) = delete;
    ReaperBridge& operator=(ReaperBridge&&) = delete;

    // VST3: the host's application object (a Steinberg::FUnknown*) from VST3ClientExtensions::setIHostApplication.
    // Outside REAPER the bridge stays detached.
    void attachVst3Host(void* hostApplication);
    // CLAP: the host extension "cockos.reaper_extension" (REAPER's reaper_plugin_info_t, from the host's
    // get_extension) and the plugin's clap_host, which REAPER's clap_get_reaper_context needs to name the plugin's
    // track and project. Outside REAPER (no extension) the bridge stays detached.
    void attachClapHost(const void* reaperExtension, const void* clapHost);
    [[nodiscard]] bool attached() const noexcept;
    [[nodiscard]] ReaperFeatures features() const noexcept;

    [[nodiscard]] Result<std::vector<ReaperTrack>> tracks() const;
    [[nodiscard]] Result<ReaperSection> section(double longestSeconds) const;
    // The project's length in seconds (the song card's position bar), when REAPER reports it.
    [[nodiscard]] std::optional<double> projectLength() const;
    // The tracks mixed to stereo over the section (CreateTrackAudioAccessor, GetAudioAccessorSamples).
    [[nodiscard]] Result<GrabbedAudio> readTracks(const std::vector<ReaperTrack>& tracks, const ReaperSection& section,
                                                  int sampleRate) const;
    // The unmuted notes of the tracks' MIDI items that sound within the section, positioned through the project's
    // tempo map (MIDI_GetProjTimeFromPPQPos) and cut to the section; notes on MIDI channel 10 (drums) are left out.
    [[nodiscard]] Result<std::vector<ReaperNote>> notes(const std::vector<ReaperTrack>& tracks,
                                                        const ReaperSection& section) const;
    [[nodiscard]] Result<TempoMap> tempoMap() const;
    // The project's media folder (GetProjectPathEx).
    [[nodiscard]] Result<std::string> projectMediaPath() const;
    [[nodiscard]] Result<void> setTrackName(const ReaperTrack& track, const std::string& name) const;
    // Place on track (plan §5.6): copies `file` into the project's media folder as `itemName`.wav and inserts it as a
    // media item on Sideman's track at `startSeconds`, in one undo block; returns the copy's path.
    [[nodiscard]] Result<std::string> placeOnOwnTrack(const std::string& file, const std::string& itemName,
                                                      double startSeconds, double lengthSeconds) const;
    // Place notes on new track (UX_SPEC §6.12): inserts a track directly below Sideman's named `trackName` with a MIDI
    // item from `startSeconds` to `endSeconds` holding `notes` (project times, channel 1), in one undo block.
    [[nodiscard]] Result<void> placeNotesOnNewTrack(const std::string& trackName, double startSeconds,
                                                    double endSeconds, const std::vector<ReaperNote>& notes) const;
    // Moves the play cursor to `seconds` and starts playback (▶ on a take card).
    [[nodiscard]] Result<void> playFrom(double seconds) const;
    // Runs `edit` inside one undo block called `description` (Undo_BeginBlock2, Undo_EndBlock2).
    [[nodiscard]] Result<void> undoable(const std::string& description, const std::function<void()>& edit) const;

private:
    struct Api;

    [[nodiscard]] Result<void> usable(bool feature) const;

    std::function<bool()> onMessageThread;
    std::unique_ptr<Api> api;
};
} // namespace sideman
