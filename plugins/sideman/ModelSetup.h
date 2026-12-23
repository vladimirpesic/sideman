#pragma once

#include "SidemanCore.h"

#include <juce_events/juce_events.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sideman
{
// The sound engine's files for this computer (plan §8.6, §8.7; UX_SPEC §5.2, §6.1; task P7.1): which components the
// engine chose for this computer, whether they are on disk, and their download with pause, resume and checking. The
// download runs in the engine, so every Sideman window shows the same one and it goes on while windows are closed.
// The processor owns it; message thread only; every change is announced through changes().
class ModelSetup final
    : private juce::ChangeListener
    , private juce::Timer
{
public:
    static constexpr int pollMs = 500; // while a download is running

    enum class State
    {
        unknown,     // the engine has not answered yet
        missing,     // the welcome card
        postponed,   // "Not now": the strip offers the download
        downloading, // the strip shows the progress
        paused,
        checking,
        ready,
        failed, // the error banner, with its fix
    };

    // One component (a model set of GET /v1/models).
    struct Component
    {
        std::string id;
        std::string name; // Core, Arranger, Performer, Sketch performer
        std::string status;
        std::int64_t sizeBytes = 0;
        std::int64_t onDiskBytes = 0;
        std::optional<std::string> downloadJob;

        [[nodiscard]] bool ready() const { return status == "ready"; }
    };

    // GET /v1/system and GET /v1/models, read together.
    struct Report
    {
        bool onGraphicsCard = false;
        std::string deviceName;
        std::string defaultQuality;
        bool lowMemory = false;
        std::int64_t memoryBytes = 0;
        std::string folder;
        std::int64_t freeBytes = 0;
        std::int64_t totalOnDiskBytes = 0;
        std::vector<Component> needed; // Core, Arranger and Performer for this computer
        std::optional<Component> sketch;

        [[nodiscard]] bool ready() const;
        [[nodiscard]] std::int64_t neededBytes() const;  // all of the needed components
        [[nodiscard]] std::int64_t missingBytes() const; // what is still to download of them
        // Some of them were partly downloaded by a download that is no longer running (the DAW was closed).
        [[nodiscard]] bool partlyDownloaded() const;
        // A download working on a needed component, or on the sketch performer.
        [[nodiscard]] std::optional<std::string> downloadJob() const;
    };

    static Result<Report> parse(std::string_view systemJson, std::string_view modelsJson);

    struct Progress
    {
        std::string phase; // "download" or "checking"
        std::int64_t done = 0;
        std::int64_t total = 0;
        double bytesPerSecond = 0.0;
        std::optional<double> etaSeconds;

        [[nodiscard]] double fraction() const
        {
            return total > 0 ? static_cast<double>(done) / static_cast<double>(total) : 0.0;
        }
    };

    struct Completion
    {
        std::int64_t bytes = 0;
        std::string folder;
    };

    explicit ModelSetup(SidemanCore& sidemanCore);
    ~ModelSetup() override;

    ModelSetup(const ModelSetup&) = delete;
    ModelSetup& operator=(const ModelSetup&) = delete;
    ModelSetup(ModelSetup&&) = delete;
    ModelSetup& operator=(ModelSetup&&) = delete;

    [[nodiscard]] juce::ChangeBroadcaster& changes() noexcept { return broadcaster; }

    [[nodiscard]] State state() const noexcept { return current; }

    [[nodiscard]] const std::optional<Report>& report() const noexcept { return known; }

    [[nodiscard]] const Progress& progress() const noexcept { return transfer; }

    // The failed download's error code (State::failed).
    [[nodiscard]] const std::string& error() const noexcept { return failure; }

    // Asks the engine again (after a restart, or when a window opens).
    void refresh();
    // Downloads the needed components (continuing partial files).
    void download();
    // Downloads the sketch performer, then runs `then` (Download and generate, UX_SPEC §6.8).
    void downloadSketch(std::function<void()> then);
    // Settings: downloads or repairs one component.
    void downloadComponent(const std::string& id);
    // Settings: deletes a ready component's files (POST /v1/models/delete), then reads the components again. `done`
    // receives the bytes freed, or the error ("jobs_running" while a part is being written), on the message thread.
    void deleteComponent(const std::string& id, std::function<void(Result<std::int64_t>)> done);
    void pause();
    void resume();
    // "Not now" on the welcome card.
    void postpone();
    // The download that has just finished, once (for the toast).
    std::optional<Completion> takeCompletion();

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void timerCallback() override;
    void startDownload(const std::vector<std::string>& sets);
    void follow(std::string jobId);
    void onJobStatus(const std::string& body);
    void settle();
    void setState(State next);

    SidemanCore& core;
    juce::ChangeBroadcaster broadcaster;
    State current = State::unknown;
    std::optional<Report> known;
    Progress transfer;
    std::string failure;
    std::string jobId;
    bool postponedByUser = false;
    bool polling = false;
    std::optional<Completion> finished;
    std::function<void()> afterSketch;
    double lastSampleMs = 0.0;
    std::int64_t lastSampleBytes = 0;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};
} // namespace sideman
