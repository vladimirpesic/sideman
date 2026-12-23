#include "ace/AceAdapter.h"

#include <model-store.h>
#include <pipeline-lm.h>
#include <pipeline-synth.h>
#include <pipeline-understand.h>
#include <request.h>
#include <task-types.h>

#include <algorithm>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr int maxTakes = 3;             // plan §8.6: takes 1–3; also the arranger's batch, shared with listening
constexpr double memoryHeadroom = 1.25; // working buffers beside the weights when every model stays loaded

// Counts acestep.cpp's cancel checks, which it makes once per step (arranger token, performer step, decoder tile),
// and reports them as progress within a phase.
struct StepCounter
{
    StepCounter(AceSteering& owner, AcePhase before, AcePhase during, std::int64_t steps)
        : steering(&owner)
        , phase(before)
        , stepPhase(during)
        , total(steps)
    {
    }

    AceSteering* steering;
    AcePhase phase;     // reported until the first check
    AcePhase stepPhase; // the phase the steps belong to, entered at the first check
    std::int64_t total; // 0 when unknown
    std::int64_t checks = 0;
    std::chrono::steady_clock::time_point firstCheck;
};

bool checkStep(void* data)
{
    auto& counter = *static_cast<StepCounter*>(data);
    if (counter.checks == 0)
    {
        counter.phase = counter.stepPhase;
        counter.firstCheck = std::chrono::steady_clock::now();
    }
    // The check comes before each step, so `checks - 1` steps are done when it is made.
    counter.steering->progress(counter.phase, counter.checks, counter.total);
    ++counter.checks;
    return counter.steering->cancelled();
}

Error failure(const AceSteering& steering, const std::string& what)
{
    if (steering.cancelled())
        return makeError("cancelled", "The task was cancelled.");
    return makeError("model_failed", what + " failed; the engine log has the details.");
}

std::string pathOf(const juce::File& file)
{
    return file.getFullPathName().toStdString();
}

std::uint64_t sizeOf(const std::set<std::string>& paths)
{
    std::uint64_t total = 0;
    for (const auto& path : paths)
        total += static_cast<std::uint64_t>(std::max<juce::int64>(juce::File(juce::String(path)).getSize(), 0));
    return total;
}

// A request with Sideman's fixed values (plan §6.7, Appendix A): instrumental, no language, no rewriting.
AceRequest baseRequest()
{
    AceRequest request;
    request_init(&request);
    request.lyrics = "[Instrumental]";
    request.vocal_language = "unknown";
    request.use_cot_caption = false;
    request.lm_batch_size = 1;
    request.synth_batch_size = 1;
    return request;
}

double secondsSince(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Frees an acestep.cpp context at the end of a scope.
template <typename Context, void (*Free)(Context*)>
class ContextGuard
{
public:
    explicit ContextGuard(Context* owned)
        : context(owned)
    {
    }

    ~ContextGuard()
    {
        if (context != nullptr)
            Free(context);
    }

    ContextGuard(const ContextGuard&) = delete;
    ContextGuard& operator=(const ContextGuard&) = delete;
    ContextGuard(ContextGuard&&) = delete;
    ContextGuard& operator=(ContextGuard&&) = delete;

    [[nodiscard]] Context* get() const noexcept { return context; }

private:
    Context* context;
};

using SynthGuard = ContextGuard<AceSynth, ace_synth_free>;
using JobGuard = ContextGuard<AceSynthJob, ace_synth_job_free>;
using LmGuard = ContextGuard<AceLm, ace_lm_free>;
using UnderstandGuard = ContextGuard<AceUnderstand, ace_understand_free>;

AceLmParams arrangerParams(const std::string& path)
{
    AceLmParams params{};
    ace_lm_default_params(&params);
    params.model_path = path.c_str();
    params.max_batch = maxTakes; // the same key as listening, so both share one arranger in memory
    return params;
}
} // namespace

std::string_view toString(AcePhase phase) noexcept
{
    switch (phase)
    {
    case AcePhase::preparing:
        return "preparing";
    case AcePhase::reading:
        return "reading";
    case AcePhase::writing:
        return "writing";
    case AcePhase::rendering:
        return "rendering";
    case AcePhase::listening:
        return "listening";
    case AcePhase::polishing:
        return "polishing";
    }
    return "preparing";
}

AceAdapter::AceAdapter(std::chrono::milliseconds idleUnload)
    : idleTimeout(idleUnload)
    , lastUse(std::chrono::steady_clock::now())
    , idler([this] { idleLoop(); })
{
}

AceAdapter::~AceAdapter()
{
    {
        const std::scoped_lock lock(stateMutex);
        stopping = true;
    }
    wake.notify_all();
    idler.join();
    const std::scoped_lock task(taskMutex);
    releaseStore();
    g_backend_device = nullptr;
}

AceAdapter::TaskScope::TaskScope(AceAdapter& owner, AceSteering& steering, const std::set<std::string>& paths)
    : adapter(owner)
    , lock(owner.taskMutex)
{
    steering.progress(AcePhase::preparing, 0, 0);
    adapter.prepareStore(paths, sizeOf(paths));
}

AceAdapter::TaskScope::~TaskScope()
{
    adapter.finishTask();
}

void AceAdapter::configure(std::string deviceName, std::uint64_t memoryBudgetBytes)
{
    const std::scoped_lock lock(stateMutex);
    requestedDevice = std::move(deviceName);
    requestedBudget = memoryBudgetBytes;
}

bool AceAdapter::modelsLoaded() const
{
    const std::scoped_lock lock(stateMutex);
    return store != nullptr;
}

std::optional<std::string> AceAdapter::activeDevice() const
{
    const std::scoped_lock lock(stateMutex);
    return store != nullptr ? std::optional<std::string>(loadedDevice) : std::nullopt;
}

void AceAdapter::unloadModels()
{
    const std::scoped_lock task(taskMutex);
    releaseStore();
}

void AceAdapter::releaseStore()
{
    ModelStore* freed = nullptr;
    {
        const std::scoped_lock lock(stateMutex);
        freed = std::exchange(store, nullptr);
        storePaths.clear();
    }
    if (freed != nullptr)
        store_free(freed); // unloads every model; the device is chosen again by the next task
}

void AceAdapter::prepareStore(const std::set<std::string>& paths, std::uint64_t bytesNeeded)
{
    std::string device;
    std::uint64_t budget = 0;
    bool keepsAll = false;
    {
        const std::scoped_lock lock(stateMutex);
        running = true;
        device = requestedDevice;
        budget = requestedBudget;
        keepsAll = static_cast<double>(bytesNeeded) * memoryHeadroom <= static_cast<double>(budget);
        // A store that keeps every model holds only what the budget was measured for; a strict store swaps models.
        const bool fits = !keepsAll || std::ranges::includes(storePaths, paths);
        if (store != nullptr && device == loadedDevice && keepsAll == storeKeepsAll && fits)
        {
            storePaths.insert(paths.begin(), paths.end());
            return;
        }
    }
    releaseStore();
    // acestep.cpp creates its device backends from this name when the first model loads; nothing is loaded now.
    backendDevice = device;
    g_backend_device = backendDevice.c_str();
    ModelStore* created = store_create(keepsAll ? EVICT_NEVER : EVICT_STRICT);
    const std::scoped_lock lock(stateMutex);
    store = created;
    storeKeepsAll = keepsAll;
    storePaths = paths;
    loadedDevice = device;
}

void AceAdapter::finishTask()
{
    {
        const std::scoped_lock lock(stateMutex);
        running = false;
        lastUse = std::chrono::steady_clock::now();
    }
    wake.notify_all();
}

void AceAdapter::idleLoop()
{
    std::unique_lock lock(stateMutex);
    while (!stopping)
    {
        if (store == nullptr || running)
        {
            wake.wait(lock);
            continue;
        }
        const auto unloadAt = lastUse + idleTimeout;
        if (std::chrono::steady_clock::now() < unloadAt)
        {
            wake.wait_until(lock, unloadAt);
            continue;
        }
        lock.unlock();
        {
            // A task that starts meanwhile holds the task lock, and its store stays.
            const std::unique_lock task(taskMutex, std::try_to_lock);
            if (task.owns_lock())
            {
                bool idle = false;
                {
                    const std::scoped_lock state(stateMutex);
                    idle = !running && std::chrono::steady_clock::now() >= lastUse + idleTimeout;
                }
                if (idle)
                    releaseStore();
            }
        }
        lock.lock();
        if (store != nullptr)
            wake.wait_for(lock, std::chrono::milliseconds(100));
    }
}

Result<AceUnderstanding> AceAdapter::understand(const AceModelFiles& files, const std::vector<float>& stereo,
                                                std::int64_t seed, AceSteering& steering)
{
    const TaskScope task(*this, steering, {pathOf(files.arranger), pathOf(files.performer), pathOf(files.vae)});

    const auto arranger = pathOf(files.arranger);
    const auto performer = pathOf(files.performer);
    const auto vae = pathOf(files.vae);
    AceUnderstandParams params{};
    ace_understand_default_params(&params);
    params.model_path = arranger.c_str();
    params.dit_path = performer.c_str();
    params.vae_path = vae.c_str();
    params.max_batch = maxTakes;
    const UnderstandGuard context(ace_understand_load(store, &params));
    if (context.get() == nullptr)
        return failure(steering, "Loading the models for listening");

    AceRequest request = baseRequest();
    request.seed = seed;
    request.lm_seed = seed;
    AceRequest heard;
    request_init(&heard);
    AceUnderstanding result;
    StepCounter counter(steering, AcePhase::listening, AcePhase::listening, 0);
    steering.progress(AcePhase::listening, 0, 0);
    const int frames = static_cast<int>(stereo.size() / 2);
    if (ace_understand_generate(context.get(), stereo.data(), frames, nullptr, 0, &request, &heard, &result.latents,
                                &result.latentFrames, checkStep, &counter)
        != 0)
        return failure(steering, "Listening to the song");
    result.caption = heard.caption;
    result.bpm = heard.bpm;
    result.keyscale = heard.keyscale;
    result.timeSignature = heard.timesignature;
    return result;
}

Result<std::string> AceAdapter::polish(const AceModelFiles& files, const std::string& caption,
                                       std::optional<double> songSeconds, std::int64_t seed, AceSteering& steering)
{
    const auto arranger = pathOf(files.arranger);
    const TaskScope task(*this, steering, {arranger});

    const auto params = arrangerParams(arranger);
    const LmGuard context(ace_lm_load(store, &params));
    if (context.get() == nullptr)
        return failure(steering, "Loading the arranger");
    AceRequest request = baseRequest();
    request.caption = caption;
    request.lm_seed = seed;
    request.seed = seed;
    // The format pass rewrites the caption only when the caption is the arranger's to write; with the lock that keeps
    // descriptions verbatim (§6.7) it returns the caption unchanged (acestep.cpp pipeline-lm.cpp, ADR-052).
    request.use_cot_caption = true;
    if (songSeconds)
        request.duration = static_cast<float>(*songSeconds);
    AceRequest out;
    request_init(&out);
    StepCounter counter(steering, AcePhase::polishing, AcePhase::polishing, 0);
    steering.progress(AcePhase::polishing, 0, 0);
    if (ace_lm_generate(context.get(), &request, 1, &out, nullptr, nullptr, checkStep, &counter, LM_MODE_FORMAT) != 0)
        return failure(steering, "Polishing the description");
    return out.caption;
}

Result<AceArrangement> AceAdapter::arrange(const AceModelFiles& files, const AceArrangeRequest& request,
                                           AceSteering& steering)
{
    if (request.seeds.empty() || request.seeds.size() > maxTakes)
        return makeError("invalid_request", "One to three takes can be arranged at a time.");
    const auto arranger = pathOf(files.arranger);
    const TaskScope task(*this, steering, {arranger});

    const auto params = arrangerParams(arranger);
    const LmGuard context(ace_lm_load(store, &params));
    if (context.get() == nullptr)
        return failure(steering, "Loading the arranger");
    std::vector<AceRequest> requests;
    for (const auto seed : request.seeds)
    {
        AceRequest one = baseRequest();
        one.caption = request.caption;
        one.bpm = request.bpm;
        one.keyscale = request.keyscale;
        one.timesignature = request.timeSignature;
        one.duration = static_cast<float>(request.durationSeconds);
        one.lm_temperature = static_cast<float>(request.temperature);
        one.lm_cfg_scale = static_cast<float>(request.cfgScale);
        one.lm_top_p = static_cast<float>(request.topP);
        one.lm_negative_prompt = request.negativePrompt;
        one.use_cot_caption = request.useCotCaption;
        one.lm_seed = seed;
        one.seed = seed;
        requests.push_back(std::move(one));
    }
    std::vector<AceRequest> out(requests.size());
    for (auto& entry : out)
        request_init(&entry);
    // Five audio codes per second of music, plus the metadata the arranger writes first.
    const auto expected = static_cast<std::int64_t>(request.durationSeconds * 5.0);
    StepCounter counter(steering, AcePhase::writing, AcePhase::writing, expected);
    if (ace_lm_generate(context.get(), requests.data(), static_cast<int>(requests.size()), out.data(), nullptr, nullptr,
                        checkStep, &counter, LM_MODE_GENERATE)
        != 0)
        return failure(steering, "Arranging the part");
    AceArrangement arrangement;
    for (const auto& entry : out)
    {
        if (entry.audio_codes.empty())
            return makeError("model_failed", "The arranger wrote no music for the part.");
        arrangement.codes.push_back(entry.audio_codes);
        arrangement.captions.push_back(entry.caption.empty() ? request.caption : entry.caption);
    }
    return arrangement;
}

Result<AcePerformance> AceAdapter::perform(const AceModelFiles& files, const AcePerformRequest& request,
                                           AceSteering& steering)
{
    if (request.seeds.empty() || request.seeds.size() > maxTakes)
        return makeError("invalid_request", "One to three takes can be performed at a time.");
    if (!request.audioCodes.empty() && request.audioCodes.size() != request.seeds.size())
        return makeError("invalid_request", "Each take needs its own audio codes.");
    const bool hasLatents = !request.songLatents.empty() && request.songLatentFrames > 0;
    const bool hasAudio = !request.songStereo.empty();
    if ((request.task == TASK_LEGO || request.task == TASK_EXTRACT) && !hasLatents && !hasAudio)
        return makeError("invalid_request", "This task needs the song.");

    const auto textEncoder = pathOf(files.textEncoder);
    const auto performer = pathOf(files.performer);
    const auto vae = pathOf(files.vae);
    const TaskScope task(*this, steering, {textEncoder, performer, vae});

    AceSynthParams params{};
    ace_synth_default_params(&params);
    params.text_encoder_path = textEncoder.c_str();
    params.dit_path = performer.c_str();
    params.vae_path = vae.c_str();
    const SynthGuard context(ace_synth_load(store, &params));
    if (context.get() == nullptr)
        return failure(steering, "Loading the performer");

    std::vector<AceRequest> requests;
    for (std::size_t take = 0; take < request.seeds.size(); ++take)
    {
        AceRequest one = baseRequest();
        one.task_type = request.task;
        one.track = request.track;
        one.caption = request.caption;
        one.bpm = request.bpm;
        one.keyscale = request.keyscale;
        one.timesignature = request.timeSignature;
        one.duration = static_cast<float>(request.durationSeconds);
        one.inference_steps = request.steps;
        one.guidance_scale = static_cast<float>(request.guidanceScale);
        one.shift = static_cast<float>(request.shift);
        one.seed = request.seeds[take];
        if (!request.audioCodes.empty())
            one.audio_codes = request.audioCodes[take];
        requests.push_back(std::move(one));
    }

    const auto started = std::chrono::steady_clock::now();
    const bool readsSong = hasAudio && !hasLatents && request.task != TASK_TEXT2MUSIC;
    steering.progress(readsSong ? AcePhase::reading : AcePhase::preparing, 0, 0);
    StepCounter steps(steering, readsSong ? AcePhase::reading : AcePhase::preparing, AcePhase::writing, request.steps);
    const float* songAudio = hasAudio && !hasLatents ? request.songStereo.data() : nullptr;
    const int songFrames = songAudio != nullptr ? static_cast<int>(request.songStereo.size() / 2) : 0;
    const JobGuard job(ace_synth_job_run_dit(context.get(), requests.data(), songAudio, songFrames,
                                             hasLatents ? request.songLatents.data() : nullptr,
                                             hasLatents ? request.songLatentFrames : 0, nullptr, 0, nullptr, 0,
                                             static_cast<int>(requests.size()), checkStep, &steps));
    if (job.get() == nullptr)
        return failure(steering, "Performing the part");
    AcePerformance performance;
    if (steps.checks > 0)
    {
        performance.readingSeconds = std::chrono::duration<double>(steps.firstCheck - started).count();
        performance.secondsPerStep = secondsSince(steps.firstCheck) / static_cast<double>(std::max(request.steps, 1));
    }
    int latentFrames = 0;
    static_cast<void>(ace_synth_job_get_latent(job.get(), 0, &latentFrames));
    performance.latentFrames = latentFrames;
    // The decoder takes a song of up to one chunk in a single pass (without step checks), longer ones in tiles.
    const int stride = params.vae_chunk - (2 * params.vae_overlap);
    performance.tilesPerTake = latentFrames <= params.vae_chunk ? 1 : (latentFrames + stride - 1) / stride;

    std::vector<AceAudio> audio(requests.size(), AceAudio{.samples = nullptr, .n_samples = 0, .sample_rate = 0});

    struct AudioGuard
    {
        explicit AudioGuard(std::vector<AceAudio>& buffers)
            : owned(buffers)
        {
        }

        std::vector<AceAudio>& owned;

        ~AudioGuard()
        {
            for (auto& item : owned)
                ace_audio_free(&item);
        }

        AudioGuard(const AudioGuard&) = delete;
        AudioGuard& operator=(const AudioGuard&) = delete;
        AudioGuard(AudioGuard&&) = delete;
        AudioGuard& operator=(AudioGuard&&) = delete;
    } const audioGuard(audio);

    StepCounter tiles(steering, AcePhase::rendering, AcePhase::rendering,
                      performance.tilesPerTake * static_cast<std::int64_t>(requests.size()));
    steering.progress(AcePhase::rendering, 0, tiles.total);
    const auto decodeStarted = std::chrono::steady_clock::now();
    if (ace_synth_job_run_vae(context.get(), job.get(), audio.data(), checkStep, &tiles) != 0)
        return failure(steering, "Rendering the audio");
    const auto tileCount = std::max<std::int64_t>(tiles.total, 1);
    performance.secondsPerTile = secondsSince(decodeStarted) / static_cast<double>(tileCount);
    for (const auto& item : audio)
    {
        if (item.samples == nullptr || item.n_samples <= 0)
            return makeError("model_failed", "The performer produced no audio.");
        performance.takes.push_back(AudioBuffer::fromPlanarStereo(item.samples, item.n_samples, sampleRate));
    }
    return performance;
}
} // namespace sideman::engine
