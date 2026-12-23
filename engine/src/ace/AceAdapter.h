#pragma once

#include "audio/WavFile.h"
#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

struct ModelStore;

namespace sideman::engine
{
// The phases a model task goes through, named as UX_SPEC §9.2 names them (`phase.<name>`).
enum class AcePhase
{
    preparing, // loading the models (and checking them)
    reading,   // encoding the song
    writing,   // the arranger's tokens or the performer's steps
    rendering, // decoding the audio
    listening, // understanding a song
    polishing, // rewriting a description
};

std::string_view toString(AcePhase phase) noexcept;

// What a running model task reports to, and asks, its job.
class AceSteering
{
public:
    virtual ~AceSteering() = default;
    AceSteering() = default;
    AceSteering(const AceSteering&) = delete;
    AceSteering& operator=(const AceSteering&) = delete;
    AceSteering(AceSteering&&) = delete;
    AceSteering& operator=(AceSteering&&) = delete;

    [[nodiscard]] virtual bool cancelled() const = 0;
    // `total` is 0 when the number of steps is not known in advance (the arranger stops when it is done).
    virtual void progress(AcePhase phase, std::int64_t step, std::int64_t total) = 0;
};

// Verified model files (ModelManager::readyFile) for one task; a task uses only those it needs.
struct AceModelFiles
{
    juce::File textEncoder; // ace-core
    juce::File vae;         // ace-core
    juce::File arranger;    // ace-lm-*
    juce::File performer;   // ace-dit-*
};

// What a song sounded like to the arranger (plan §6.4): its caption and the encoded song, which later generations
// reuse instead of encoding the song again. The tempo, key and metre it heard are logged, never used (plan §4).
struct AceUnderstanding
{
    std::string caption;
    int bpm = 0;
    std::string keyscale;
    std::string timeSignature;  // the numerator, as the model reports it ("4")
    std::vector<float> latents; // [frames × 64]
    int latentFrames = 0;
};

// A performer request (plan Appendix A). The caption is sent verbatim; `lyrics` is always "[Instrumental]" and the
// vocal language "unknown".
struct AcePerformRequest
{
    std::string task;  // "lego", "text2music" or "extract"
    std::string track; // the part for lego and extract (plan §6.7)
    std::string caption;
    int bpm = 0;
    std::string keyscale;      // empty when unknown
    std::string timeSignature; // numerator string
    double durationSeconds = 0.0;
    int steps = 0;
    double guidanceScale = 1.0;
    double shift = 1.0;
    std::vector<std::int64_t> seeds;     // one take per seed (1–3)
    std::vector<std::string> audioCodes; // per take, from arrange() (text2music); empty otherwise
    // The song: encoded latents (from understand()) win over audio when both are given.
    std::vector<float> songLatents;
    int songLatentFrames = 0;
    std::vector<float> songStereo; // interleaved stereo at 48 kHz
};

struct AcePerformance
{
    std::vector<AudioBuffer> takes; // 48 kHz stereo, one per seed
    int latentFrames = 0;
    double readingSeconds = 0.0; // until the first performer step
    double secondsPerStep = 0.0; // performer steps, all takes at once
    double secondsPerTile = 0.0; // decoder tiles, one take
    std::int64_t tilesPerTake = 0;
};

// An arranger request for a song without a song (no-song mode, plan §8.5): metadata and caption → audio codes.
struct AceArrangeRequest
{
    std::string caption;
    int bpm = 0;
    std::string keyscale;
    std::string timeSignature;
    double durationSeconds = 0.0;
    double temperature = 0.85;
    double cfgScale = 2.0;
    double topP = 0.9;
    std::vector<std::int64_t> seeds;
    std::string negativePrompt; // what the arranger avoids (empty: nothing; the settings study, plan §6.11)
    bool useCotCaption = false; // the arranger rewrites the caption (only the settings study turns it on)
};

// What the arranger wrote: audio codes per seed, and the caption it used for each (its rewrite when useCotCaption).
struct AceArrangement
{
    std::vector<std::string> codes;
    std::vector<std::string> captions;
};

// Runs acestep.cpp in the engine's process (plan §8.1, task P3.2), mirroring tools/ace-server.cpp: it owns the model
// store, loads models onto the chosen device, runs one model task at a time (the store keeps at most one module on
// the device unless the memory budget holds them all), maps acestep.cpp's per-step cancel checks onto progress and
// cancellation, and unloads every model after five idle minutes (plan §8.4). acestep.cpp writes its diagnostics to
// standard error (see StandardErrorCapture).
class AceAdapter
{
public:
    static constexpr auto defaultIdleUnload = std::chrono::minutes(5);
    static constexpr int sampleRate = 48'000;
    static constexpr int latentRate = 25; // latent frames per second (1920 samples at 48 kHz)

    explicit AceAdapter(std::chrono::milliseconds idleUnload = defaultIdleUnload);
    ~AceAdapter();

    AceAdapter(const AceAdapter&) = delete;
    AceAdapter& operator=(const AceAdapter&) = delete;
    AceAdapter(AceAdapter&&) = delete;
    AceAdapter& operator=(AceAdapter&&) = delete;

    // The compute device by ggml name ("CPU", "Vulkan0", "MTL0"; computeDeviceName) and the memory budget (ADR-040).
    // Applied when the next task starts; loaded models move to a new device then.
    void configure(std::string deviceName, std::uint64_t memoryBudgetBytes);

    // Understands a song (interleaved stereo at 48 kHz). Errors: "cancelled", "model_failed".
    Result<AceUnderstanding> understand(const AceModelFiles& files, const std::vector<float>& stereo, std::int64_t seed,
                                        AceSteering& steering);

    // Rewrites a description with the arranger's format mode (plan §6.3, ADR-052): text only, no audio codes. The
    // song's length, when known, is given so that the arranger does not invent one.
    Result<std::string> polish(const AceModelFiles& files, const std::string& caption,
                               std::optional<double> songSeconds, std::int64_t seed, AceSteering& steering);

    // Audio codes per seed (and the caption the arranger used) for a song without a song.
    Result<AceArrangement> arrange(const AceModelFiles& files, const AceArrangeRequest& request, AceSteering& steering);

    // Runs the performer and the decoder: one take per seed.
    Result<AcePerformance> perform(const AceModelFiles& files, const AcePerformRequest& request, AceSteering& steering);

    // Unloads every model now, after the running model task if there is one (before a model set is deleted).
    void unloadModels();

    // True while models are loaded (for health's active device and tests of the idle unload).
    [[nodiscard]] bool modelsLoaded() const;
    [[nodiscard]] std::optional<std::string> activeDevice() const;

private:
    // One model task: holds the task lock, prepares the store for `paths` and marks the end of the task.
    class TaskScope
    {
    public:
        TaskScope(AceAdapter& owner, AceSteering& steering, const std::set<std::string>& paths);
        ~TaskScope();
        TaskScope(const TaskScope&) = delete;
        TaskScope& operator=(const TaskScope&) = delete;
        TaskScope(TaskScope&&) = delete;
        TaskScope& operator=(TaskScope&&) = delete;

    private:
        AceAdapter& adapter;
        std::scoped_lock<std::mutex> lock;
    };

    // Prepares the store for a task using `paths` (the caller holds `taskMutex`).
    void prepareStore(const std::set<std::string>& paths, std::uint64_t bytesNeeded);
    void releaseStore(); // the caller holds `taskMutex`
    void finishTask();
    void idleLoop();

    std::chrono::milliseconds idleTimeout;
    std::mutex taskMutex; // one model task at a time

    mutable std::mutex stateMutex; // guards everything below
    std::string requestedDevice = "CPU";
    std::uint64_t requestedBudget = 0;
    std::string loadedDevice;  // the device the current store's models run on
    std::string backendDevice; // the name acestep.cpp reads (g_backend_device) while models are loaded
    ModelStore* store = nullptr;
    bool storeKeepsAll = false;
    std::set<std::string> storePaths;
    bool running = false;
    std::chrono::steady_clock::time_point lastUse;
    bool stopping = false;
    std::condition_variable wake;
    std::thread idler; // last
};
} // namespace sideman::engine
