#include "jobs/AudioJobs.h"

#include "ace/AceAdapter.h"
#include "app/Log.h"
#include "audio/Dominance.h"
#include "audio/KeyEstimator.h"
#include "audio/Onsets.h"
#include "audio/PostProcess.h"
#include "audio/Resampler.h"
#include "audio/Tempo.h"
#include "audio/WavFile.h"
#include "common/AtomicFile.h"
#include "common/Json.h"
#include "http/Schemas.h"
#include "jobs/GenerationRequest.h"
#include "jobs/Scheduler.h"
#include "models/ModelManager.h"
#include "prompts/Guidance.h"
#include "prompts/PolishFilter.h"
#include "prompts/Suggestions.h"
#include "prompts/Vocabulary.h"
#include "storage/CacheStore.h"
#include "storage/PathGuard.h"
#include "system/Settings.h"
#include "system/Tiers.h"
#include "system/Timings.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <random>
#include <thread>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr auto backendPoll = std::chrono::milliseconds(100);
constexpr int sketchSteps = 8;      // the sketch performer's own setting (plan Appendix A: turbo, 8 steps)
constexpr double sketchShift = 3.0; // acestep.cpp's turbo default
constexpr double defaultGuidance = 1.0;
constexpr double defaultTemperature = 0.85; // acestep.cpp's arranger default, until the settings study (P5.6)
constexpr int latentChannels = 64;
constexpr std::int64_t listeningSeed = 42; // listening is reproducible: the same song gives the same caption
constexpr double decoderChunk = 1024.0;    // latent frames the decoder takes in one pass (about 41 s)
constexpr double decoderStride = 896.0;    // latent frames per tile beyond that (64 overlap on each side)

Error cancelledError()
{
    return makeError("cancelled", "The job was cancelled.");
}

double secondsSince(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// The device, sets and limits for this computer, once the compute backends have loaded.
Result<TierChoice> currentChoice(const AudioServices& services, JobContext& context)
{
    for (;;)
    {
        if (context.cancelled())
            return cancelledError();
        if (const auto hardware = services.hardware())
            return chooseTier(*hardware, services.settings->get());
        context.setProgress("preparing", 0, 0);
        std::this_thread::sleep_for(backendPoll);
    }
}

// Points the adapter at the choice's device and budget.
Result<void> configureAdapter(const AudioServices& services, const TierChoice& choice)
{
    const auto device =
        computeDeviceName(choice.device == TierChoice::DeviceKind::gpu ? std::string_view(choice.gpuId) : "");
    if (!device.ok())
        return device.error();
    services.ace->configure(device.value(), choice.memoryBudgetBytes);
    return {};
}

// The verified file of a set (checked by SHA-256 first when needed, .claude/rules/engine.md).
Result<juce::File> setFile(const AudioServices& services, const std::string& setId, std::string_view nameStart,
                           JobContext& context)
{
    const auto* set = services.models->manifest().find(setId);
    if (set == nullptr)
        return makeError("model_missing", "The model set " + setId + " is not in the manifest.");
    for (const auto& file : set->files)
    {
        if (nameStart.empty() || file.name.starts_with(nameStart))
            return services.models->readyFile(file, [&context] { return context.cancelled(); });
    }
    return makeError("model_missing", "The model set " + setId + " has no such file.");
}

struct ModelChoice
{
    std::string arranger;
    std::string performer;
};

Result<AceModelFiles> modelFiles(const AudioServices& services, const ModelChoice& sets, JobContext& context)
{
    context.setProgress("preparing", 0, 0);
    AceModelFiles files;
    auto vae = setFile(services, "ace-core", "vae", context);
    if (!vae.ok())
        return vae.error();
    files.vae = vae.value();
    auto encoder = setFile(services, "ace-core", "Qwen3-Embedding", context);
    if (!encoder.ok())
        return encoder.error();
    files.textEncoder = encoder.value();
    if (!sets.arranger.empty())
    {
        auto arranger = setFile(services, sets.arranger, "", context);
        if (!arranger.ok())
            return arranger.error();
        files.arranger = arranger.value();
    }
    if (!sets.performer.empty())
    {
        auto performer = setFile(services, sets.performer, "", context);
        if (!performer.ok())
            return performer.error();
        files.performer = performer.value();
    }
    return files;
}

// Time per unit of work measured earlier on this device, for the estimate of the time left.
struct TimeEstimates
{
    std::optional<double> secondsPerWritingStep; // all takes at once
    std::optional<double> renderingSeconds;      // the whole decoding
    std::optional<double> secondsPerTile;
};

// Reports a model task's progress on the job, with the phase names of UX_SPEC §9.2, and estimates the time left.
class JobSteering final : public AceSteering
{
public:
    explicit JobSteering(JobContext& job, std::optional<std::string> phaseOverride = std::nullopt,
                         TimeEstimates measured = {})
        : context(job)
        , renamed(std::move(phaseOverride))
        , estimates(measured)
    {
    }

    [[nodiscard]] bool cancelled() const override { return context.cancelled(); }

    void progress(AcePhase phase, std::int64_t step, std::int64_t total) override
    {
        context.setProgress(renamed.value_or(std::string(toString(phase))), step, total);
        if (phase == AcePhase::writing && estimates.secondsPerWritingStep && total > 0)
        {
            context.setEta((static_cast<double>(total - step) * *estimates.secondsPerWritingStep)
                           + estimates.renderingSeconds.value_or(0));
        }
        else if (phase == AcePhase::rendering && estimates.secondsPerTile && total > 0)
        {
            context.setEta(static_cast<double>(total - step) * *estimates.secondsPerTile);
        }
    }

private:
    JobContext& context;
    std::optional<std::string> renamed;
    TimeEstimates estimates;
};

// --- Song encodings kept for later generations (plan §6.4) -------------------------------------------------------

struct StoredAnalysis
{
    std::vector<float> latents;
    int latentFrames = 0;
};

Result<void> saveLatents(const juce::File& folder, const AceUnderstanding& heard)
{
    const juce::TemporaryFile temporary(folder.getChildFile("latents.f32"));
    {
        juce::FileOutputStream out(temporary.getFile());
        if (!out.openedOk() || !out.write(heard.latents.data(), heard.latents.size() * sizeof(float)))
            return makeError("write_failed", "Cannot write the song's encoding.");
        out.flush();
        if (out.getStatus().failed())
            return makeError("write_failed", "Cannot write the song's encoding.");
    }
    if (!temporary.overwriteTargetFileWithTemporary())
        return makeError("write_failed", "Cannot write the song's encoding.");
    return {};
}

// Keeps what an analysis found for later requests: the song's encoding when the arranger listened (reused by
// generations), and the caption with its tags (used by suggestions, plan §6.4).
Result<void> saveAnalysis(const juce::File& folder, const AceUnderstanding* heard, double durationSeconds,
                          const SongTags& tags)
{
    if (!folder.createDirectory())
        return makeError("write_failed", "Cannot create " + folder.getFullPathName().toStdString());
    if (heard != nullptr)
    {
        if (const auto saved = saveLatents(folder, *heard); !saved.ok())
            return saved;
    }
    const json::Writer writer;
    auto root = writer.root();
    root.set("format", 1)
        .set("latent_frames", heard != nullptr ? heard->latentFrames : 0)
        .set("duration_s", durationSeconds)
        .set("byte_order", "little");
    if (heard != nullptr)
        root.set("caption", heard->caption);
    else
        root.setNull("caption");
    const auto tagsDocument = json::Document::parse(tagsJson(tags));
    root.set("tags", tagsDocument.value().root());
    return writeFileAtomically(folder.getChildFile("analysis.json"), writer.toString());
}

Result<StoredAnalysis> loadAnalysis(const juce::File& folder)
{
    const auto notFound = makeError("analysis_not_found", "The song's analysis is no longer in the cache.");
    const auto document = json::Document::parse(folder.getChildFile("analysis.json").loadFileAsString().toStdString());
    if (!document.ok() || document.value().root()["format"].asInt64() != 1)
        return notFound;
    StoredAnalysis stored;
    stored.latentFrames = static_cast<int>(document.value().root()["latent_frames"].asInt64().value_or(0));
    if (stored.latentFrames == 0)
        return makeError("analysis_not_found",
                         "The song was analysed without the sound engine's files, so its analysis holds no encoding.");
    juce::MemoryBlock block;
    const auto expected = static_cast<std::size_t>(stored.latentFrames) * latentChannels * sizeof(float);
    if (stored.latentFrames <= 0 || !folder.getChildFile("latents.f32").loadFileAsData(block)
        || block.getSize() != expected)
        return notFound;
    stored.latents.resize(expected / sizeof(float));
    std::memcpy(stored.latents.data(), block.getData(), expected);
    return stored;
}

// --- Songs --------------------------------------------------------------------------------------------------------

Result<AudioBuffer> readSong(const AudioServices& services, const std::string& path)
{
    const auto resolved = services.paths->existingFile(path);
    if (!resolved.ok())
        return resolved.error();
    auto audio = readWav(resolved.value().file);
    if (!audio.ok())
        return audio.error();
    services.cache->touch(resolved.value().file);
    if (audio.value().sampleRate == AceAdapter::sampleRate)
        return audio;
    return resample(audio.value(), AceAdapter::sampleRate); // the models take 48 kHz
}

Result<void> checkPath(const AudioServices& services, const json::Value& params, const char* name)
{
    const auto path = params[name].asString();
    if (!path)
        return {};
    const auto resolved = services.paths->existingFile(*path);
    if (!resolved.ok())
        return resolved.error();
    return {};
}

// --- audio.analyze ------------------------------------------------------------------------------------------------

// The key phase of audio.analyze (plan §6.4, §8.11): no model files needed; published as a partial result at once.
Result<KeyEstimate> keyPhase(const AudioServices& services, const json::Value& params, const AudioBuffer& song,
                             JobContext& context)
{
    context.setProgress("key", 0, 1);
    std::vector<NoteEvent> notes;
    if (const auto notesPath = params["notes_path"].asString())
    {
        const auto resolved = services.paths->existingFile(*notesPath);
        if (!resolved.ok())
            return resolved.error();
        auto read = readNotesFile(resolved.value().file);
        if (!read.ok())
            return read.error();
        notes = std::move(read).value();
    }
    KeyContext keyContext;
    const auto bpm = params["bpm"].asNumber();
    const auto metre = params["time_signature"].asString();
    if (bpm && metre)
    {
        const auto slash = metre->find('/');
        keyContext.bpm = bpm;
        keyContext.quarterNotesPerBar = std::stod(metre->substr(0, slash)) * 4.0 / std::stod(metre->substr(slash + 1));
    }
    auto estimate = estimateKey(song, notes, keyContext);
    context.publishPartial(R"({"key":)" + estimate.toJson() + "}");
    context.setProgress("key", 1, 1);
    return estimate;
}

Result<std::string> runAnalyze(AudioServices& services, const json::Value& params, JobContext& context)
{
    const auto song = readSong(services, params["song_path"].asString().value_or(""));
    if (!song.ok())
        return song.error();
    const auto key = keyPhase(services, params, song.value(), context);
    if (!key.ok())
        return key.error();
    const auto analysisId = juce::Uuid().toDashedString().toLowerCase().toStdString();
    const json::Writer writer;
    auto root = writer.root();
    const auto keyDocument = json::Document::parse(key.value().toJson());
    root.set("analysis_id", analysisId)
        .set("duration_s", song.value().seconds())
        .set("key", keyDocument.value().root());

    const auto choice = currentChoice(services, context);
    if (!choice.ok())
        return choice.error();
    auto files =
        modelFiles(services, {.arranger = choice.value().arranger, .performer = choice.value().performer}, context);
    if (!files.ok())
    {
        if (files.error().code == "cancelled")
            return files.error();
        // Without the sound engine's files the job ends without listening (plan §6.4).
        services.log->info("Analysis without listening: " + files.error().message);
        const SongTags nothingHeard;
        if (const auto saved =
                saveAnalysis(services.cache->analysisFolder(analysisId), nullptr, song.value().seconds(), nothingHeard);
            !saved.ok())
            return saved.error();
        root.setNull("caption").set("tags", json::Document::parse(tagsJson(nothingHeard)).value().root());
        return writer.toString();
    }
    if (const auto configured = configureAdapter(services, choice.value()); !configured.ok())
        return configured.error();

    JobSteering steering(context);
    const auto started = std::chrono::steady_clock::now();
    const auto heard =
        services.ace->understand(files.value(), song.value().interleavedStereo(), listeningSeed, steering);
    if (!heard.ok())
        return heard.error();
    const auto seconds = secondsSince(started);
    if (song.value().seconds() > 0.0)
    {
        static_cast<void>(services.timings->record(choice.value().timingsKey(), "listening:" + choice.value().arranger,
                                                   seconds / song.value().seconds()));
    }
    // What the arranger heard of tempo, key and metre is logged, never used (plan §4, §6.4).
    services.log->info("Listening heard " + std::to_string(heard.value().bpm) + " BPM, key \"" + heard.value().keyscale
                       + "\", metre " + heard.value().timeSignature);
    const auto& vocabulary = Vocabulary::embedded();
    if (!vocabulary.ok())
        return vocabulary.error();
    const auto tags = tagsOf(vocabulary.value().read(heard.value().caption));
    if (const auto saved =
            saveAnalysis(services.cache->analysisFolder(analysisId), &heard.value(), song.value().seconds(), tags);
        !saved.ok())
        return saved.error();
    root.set("caption", heard.value().caption).set("tags", json::Document::parse(tagsJson(tags)).value().root());
    return writer.toString();
}

// --- audio.generate -----------------------------------------------------------------------------------------------

struct Timings
{
    std::vector<std::pair<std::string, double>> phases;

    void add(const std::string& phase, double seconds)
    {
        for (auto& [name, total] : phases)
        {
            if (name == phase)
            {
                total += seconds;
                return;
            }
        }
        phases.emplace_back(phase, seconds);
    }
};

// Writes the takes into the job's results folder.
Result<std::vector<std::string>> writeTakes(const AudioServices& services, const std::string& jobId,
                                            const std::vector<AudioBuffer>& takes)
{
    const auto folder = services.cache->resultsFolder(jobId);
    if (!folder.createDirectory())
        return makeError("write_failed", "Cannot create " + folder.getFullPathName().toStdString());
    std::vector<std::string> paths;
    for (std::size_t i = 0; i < takes.size(); ++i)
    {
        const auto target =
            services.paths->outputFile(folder.getChildFile("take" + juce::String(static_cast<int>(i + 1)) + ".wav")
                                           .getFullPathName()
                                           .toStdString());
        if (!target.ok())
            return target.error();
        if (const auto written = writeWavFloat(target.value(), takes[i]); !written.ok())
            return written.error();
        paths.push_back(target.value().getFullPathName().toStdString());
    }
    return paths;
}

} // namespace

std::optional<double> expectedTakeSeconds(const TimingsStore& timings, const TierChoice& choice, double durationSeconds,
                                          int steps)
{
    const auto device = choice.timingsKey();
    const auto perStep = timings.estimate(device, "performer_step:" + choice.performer);
    if (!perStep)
        return std::nullopt;
    double seconds = *perStep * durationSeconds * steps;
    if (const auto perTile = timings.estimate(device, "decoder_tile"))
    {
        const auto frames = durationSeconds * AceAdapter::latentRate;
        seconds += *perTile * (frames <= decoderChunk ? 1.0 : std::ceil(frames / decoderStride));
    }
    return seconds;
}

namespace
{
void recordPerformance(const AudioServices& services, const TierChoice& choice, const std::string& performer,
                       const AcePerformance& performance, std::size_t takes, double durationSeconds)
{
    const auto device = choice.timingsKey();
    const auto takeSeconds = static_cast<double>(takes) * durationSeconds;
    if (performance.secondsPerStep > 0.0 && takeSeconds > 0.0)
        static_cast<void>(
            services.timings->record(device, "performer_step:" + performer, performance.secondsPerStep / takeSeconds));
    if (performance.secondsPerTile > 0.0)
        static_cast<void>(services.timings->record(device, "decoder_tile", performance.secondsPerTile));
}

// ETA inputs from earlier measurements on this device.
TimeEstimates estimate(const AudioServices& services, const TierChoice& choice, const std::string& performer,
                       std::size_t takes, double durationSeconds)
{
    TimeEstimates estimates;
    const auto device = choice.timingsKey();
    if (const auto perStep = services.timings->estimate(device, "performer_step:" + performer))
        estimates.secondsPerWritingStep = *perStep * static_cast<double>(takes) * durationSeconds;
    if (const auto perTile = services.timings->estimate(device, "decoder_tile"))
    {
        estimates.secondsPerTile = perTile;
        const auto frames = durationSeconds * AceAdapter::latentRate;
        const auto tiles =
            static_cast<double>(takes) * (frames <= decoderChunk ? 1.0 : std::ceil(frames / decoderStride));
        estimates.renderingSeconds = *perTile * tiles;
    }
    return estimates;
}

AcePerformRequest performRequest(const GenerationRequest& request)
{
    AcePerformRequest perform;
    perform.task = "lego";
    perform.track = request.track;
    perform.caption = request.caption;
    perform.bpm = request.bpm;
    perform.keyscale = request.keyscale.value_or("");
    perform.timeSignature = request.timeSignature;
    perform.durationSeconds = request.durationSeconds;
    perform.steps = request.steps;
    perform.guidanceScale =
        request.study && request.study->guidanceScale ? *request.study->guidanceScale : defaultGuidance;
    perform.shift = request.shift;
    perform.seeds = request.seeds;
    return perform;
}

Result<std::vector<AudioBuffer>> generateOverSong(const AudioServices& services, const GenerationRequest& request,
                                                  const TierChoice& choice, JobContext& context, Timings& timings)
{
    auto files = modelFiles(services, {.arranger = "", .performer = choice.performer}, context);
    if (!files.ok())
        return files.error();
    auto perform = performRequest(request);
    // The song's encoding from its analysis is reused (plan §6.4); without it the song is encoded again.
    bool haveEncoding = false;
    if (request.analysisId)
    {
        const auto folder = services.cache->analysisFolder(*request.analysisId);
        auto stored = loadAnalysis(folder);
        if (stored.ok())
        {
            perform.songLatents = std::move(stored.value().latents);
            perform.songLatentFrames = stored.value().latentFrames;
            services.cache->touch(folder.getChildFile("analysis.json"));
            haveEncoding = true;
        }
        else if (!request.songPath)
        {
            return stored.error();
        }
    }
    if (!haveEncoding)
    {
        auto song = readSong(services, request.songPath.value_or(""));
        if (!song.ok())
            return song.error();
        perform.songStereo = song.value().interleavedStereo();
    }
    JobSteering steering(context, std::nullopt,
                         estimate(services, choice, choice.performer, request.seeds.size(), request.durationSeconds));
    const auto performed = services.ace->perform(files.value(), perform, steering);
    if (!performed.ok())
        return performed.error();
    recordPerformance(services, choice, choice.performer, performed.value(), request.seeds.size(),
                      request.durationSeconds);
    timings.add("reading", performed.value().readingSeconds);
    timings.add("writing", performed.value().secondsPerStep * request.steps);
    timings.add("rendering", performed.value().secondsPerTile * static_cast<double>(performed.value().tilesPerTake)
                                 * static_cast<double>(performed.value().takes.size()));
    return performed.value().takes;
}

Result<std::vector<AudioBuffer>> generateWithoutSong(const AudioServices& services, const GenerationRequest& request,
                                                     const TierChoice& choice, JobContext& context, Timings& timings,
                                                     std::vector<std::string>& arrangerCaptions)
{
    auto sketchFiles =
        modelFiles(services, {.arranger = choice.arranger, .performer = choice.sketchPerformer}, context);
    if (!sketchFiles.ok())
        return sketchFiles.error();
    auto baseFiles = modelFiles(services, {.arranger = "", .performer = choice.performer}, context);
    if (!baseFiles.ok())
        return baseFiles.error();

    // The arranger writes the music (default sampling until the settings study, P5.6, which varies it).
    const auto* study = request.study ? &*request.study : nullptr;
    const AceArrangeRequest arrangement{.caption = request.caption,
                                        .bpm = request.bpm,
                                        .keyscale = request.keyscale.value_or(""),
                                        .timeSignature = request.timeSignature,
                                        .durationSeconds = request.durationSeconds,
                                        .temperature = study != nullptr && study->lmTemperature ? *study->lmTemperature
                                                                                                : defaultTemperature,
                                        .cfgScale = 2.0,
                                        .topP = 0.9,
                                        .seeds = request.seeds,
                                        .negativePrompt = study != nullptr ? study->lmNegativePrompt.value_or("") : "",
                                        .useCotCaption = study != nullptr && study->useCotCaption};
    JobSteering arranging(context);
    auto started = std::chrono::steady_clock::now();
    const auto arranged = services.ace->arrange(sketchFiles.value(), arrangement, arranging);
    if (!arranged.ok())
        return arranged.error();
    arrangerCaptions = arranged.value().captions;
    timings.add("writing", secondsSince(started));

    // The sketch performer plays it; then the base performer picks out the part.
    auto sketch = performRequest(request);
    sketch.task = "text2music";
    sketch.track.clear();
    sketch.steps = sketchSteps;
    sketch.shift = sketchShift;
    sketch.audioCodes = arranged.value().codes;
    JobSteering sketching(context);
    const auto sketched = services.ace->perform(sketchFiles.value(), sketch, sketching);
    if (!sketched.ok())
        return sketched.error();
    timings.add("writing", sketched.value().secondsPerStep * sketchSteps);
    timings.add("rendering", sketched.value().secondsPerTile * static_cast<double>(sketched.value().tilesPerTake)
                                 * static_cast<double>(sketched.value().takes.size()));

    std::vector<AudioBuffer> takes;
    for (std::size_t take = 0; take < sketched.value().takes.size(); ++take)
    {
        auto extract = performRequest(request);
        extract.task = "extract";
        extract.seeds = {request.seeds[take]};
        extract.songStereo = sketched.value().takes[take].interleavedStereo();
        JobSteering pickingOut(context, std::string("pickingOut"));
        const auto picked = services.ace->perform(baseFiles.value(), extract, pickingOut);
        if (!picked.ok())
            return picked.error();
        timings.add("pickingOut",
                    picked.value().readingSeconds + (picked.value().secondsPerStep * request.steps)
                        + (picked.value().secondsPerTile * static_cast<double>(picked.value().tilesPerTake)));
        takes.push_back(picked.value().takes.at(0));
    }
    return takes;
}

// The share of a take's energy that the part, picked out of the take by the base performer, accounts for (plan §6.6:
// the requested instrument is dominant; energyShare): for the settings study (plan §6.11), with the study's extract
// steps.
Result<std::vector<std::optional<double>>> measureDominance(const AudioServices& services,
                                                            const GenerationRequest& request, const TierChoice& choice,
                                                            const std::vector<AudioBuffer>& takes, int steps,
                                                            JobContext& context, Timings& timings)
{
    auto files = modelFiles(services, {.arranger = "", .performer = choice.performer}, context);
    if (!files.ok())
        return files.error();
    std::vector<std::optional<double>> dominance;
    for (std::size_t take = 0; take < takes.size(); ++take)
    {
        auto extract = performRequest(request);
        extract.task = "extract";
        extract.steps = steps;
        extract.guidanceScale = defaultGuidance;
        extract.seeds = {request.seeds[take]};
        extract.songStereo = takes[take].interleavedStereo();
        JobSteering measuring(context, std::string("measuring"));
        const auto picked = services.ace->perform(files.value(), extract, measuring);
        if (!picked.ok())
            return picked.error();
        timings.add("measuring",
                    picked.value().readingSeconds + (picked.value().secondsPerStep * steps)
                        + (picked.value().secondsPerTile * static_cast<double>(picked.value().tilesPerTake)));
        // The picked-out part is decoded at its own level, so the share is measured independently of levels.
        dominance.push_back(energyShare(takes[take], picked.value().takes.at(0)));
    }
    return dominance;
}

void setOptional(json::Node& node, std::string_view name, const std::optional<double>& value)
{
    if (value)
        node.set(name, *value);
    else
        node.setNull(name);
}

// Locks every take to the song (plan §8.5, ADR-047): tempo, alignment (over a song only, with its audio), length,
// loudness.
Result<std::vector<PostProcessReport>> lockToSong(const AudioServices& services, const GenerationRequest& request,
                                                  std::vector<AudioBuffer>& takes, JobContext& context,
                                                  Timings& timings)
{
    const auto started = std::chrono::steady_clock::now();
    std::optional<OnsetEnvelope> songOnsets;
    if (request.mode == GenerationRequest::Mode::lego && request.songPath)
    {
        const auto song = readSong(services, *request.songPath);
        if (song.ok())
            songOnsets = onsetEnvelope(song.value());
    }
    const PostProcessTarget target{.bpm = static_cast<double>(request.bpm),
                                   .durationSeconds = request.durationSeconds,
                                   .targetLufs = request.targetLufs,
                                   .ceilingDbtp = -1.0};
    std::vector<PostProcessReport> reports;
    for (std::size_t i = 0; i < takes.size(); ++i)
    {
        if (context.cancelled())
            return cancelledError();
        context.setProgress("locking", static_cast<std::int64_t>(i), static_cast<std::int64_t>(takes.size()));
        reports.push_back(postProcess(takes[i], songOnsets ? &*songOnsets : nullptr, target));
    }
    timings.add("locking", secondsSince(started));
    return reports;
}

Result<std::string> runGenerate(AudioServices& services, const json::Value& params, JobContext& context)
{
    const auto started = std::chrono::steady_clock::now();
    const auto choice = currentChoice(services, context);
    if (!choice.ok())
        return choice.error();
    std::random_device random;
    const auto request =
        GenerationRequest::fromParams(params, random(), choice.value().maxSongSeconds, services.studyMode);
    if (!request.ok())
        return request.error();
    if (const auto configured = configureAdapter(services, choice.value()); !configured.ok())
        return configured.error();

    Timings timings;
    std::vector<std::string> arrangerCaptions;
    auto takes =
        request.value().mode == GenerationRequest::Mode::lego
            ? generateOverSong(services, request.value(), choice.value(), context, timings)
            : generateWithoutSong(services, request.value(), choice.value(), context, timings, arrangerCaptions);
    if (!takes.ok())
        return takes.error();
    std::vector<std::optional<double>> dominance(takes.value().size());
    if (request.value().study && request.value().study->dominanceSteps)
    {
        auto measured = measureDominance(services, request.value(), choice.value(), takes.value(),
                                         *request.value().study->dominanceSteps, context, timings);
        if (!measured.ok())
            return measured.error();
        dominance = std::move(measured).value();
    }
    const auto reports = lockToSong(services, request.value(), takes.value(), context, timings);
    if (!reports.ok())
        return reports.error();
    const auto paths = writeTakes(services, context.jobId(), takes.value());
    if (!paths.ok())
        return paths.error();
    static_cast<void>(services.cache->cleanUp(services.settings->get().cacheLimitBytes()));

    const auto& generated = request.value();
    const json::Writer writer;
    auto root = writer.root();
    root.set("mode", generated.mode == GenerationRequest::Mode::lego ? "lego" : "text_then_extract")
        .set("track", generated.track)
        .set("caption_used", generated.caption)
        .set("bpm", generated.bpm)
        .set("time_signature", generated.timeSignature)
        .set("metre_approximated", generated.metreApproximated);
    if (generated.keyscale)
        root.set("keyscale", *generated.keyscale);
    else
        root.setNull("keyscale");
    root.set("steps", generated.steps);
    auto list = root.setArray("takes");
    for (std::size_t i = 0; i < paths.value().size(); ++i)
    {
        const auto& report = reports.value()[i];
        auto take = list.appendObject();
        take.set("path", paths.value()[i])
            .set("seed", generated.seeds[i])
            .set("duration_s", takes.value()[i].seconds());
        setOptional(take, "measured_bpm", report.measuredBpm);
        take.set("stretch_ratio", report.stretchRatio);
        setOptional(take, "measured_offset_s", report.measuredOffsetSeconds);
        setOptional(take, "alignment_strength", report.alignmentStrength);
        take.set("offset_s", report.appliedOffsetSeconds).set("gain_db", report.gainDb);
        setOptional(take, "loudness_lufs", report.loudnessLufs);
        setOptional(take, "true_peak_dbtp", report.truePeakDbtp);
    }
    auto phaseTimes = root.setObject("timings");
    for (const auto& [phase, seconds] : timings.phases)
        phaseTimes.set(phase, seconds);
    phaseTimes.set("total", secondsSince(started));
    if (const auto& study = generated.study)
    {
        auto echo = root.setObject("study");
        echo.set("guidance_scale", study->guidanceScale.value_or(defaultGuidance));
        setOptional(echo, "lm_temperature", study->lmTemperature);
        if (study->lmNegativePrompt)
            echo.set("lm_negative_prompt", *study->lmNegativePrompt);
        else
            echo.setNull("lm_negative_prompt");
        echo.set("use_cot_caption", study->useCotCaption).set("instrumental_suffix", study->instrumentalSuffix);
        auto captions = echo.setArray("arranger_captions");
        for (const auto& caption : arrangerCaptions)
            captions.append(caption);
        auto shares = echo.setArray("dominance");
        for (const auto& share : dominance)
        {
            if (share)
                shares.appendNumber(*share);
            else
                shares.appendNull();
        }
    }
    return writer.toString();
}

// --- audio.fit_tempo ----------------------------------------------------------------------------------------------

// "100" or "99.5": a tempo as part of a file name.
std::string tempoText(double bpm)
{
    auto text = juce::String(bpm, 2);
    while (text.containsChar('.') && (text.endsWithChar('0') || text.endsWithChar('.')))
        text = text.dropLastCharacters(1);
    return text.toStdString();
}

Result<std::string> runFitTempo(AudioServices& services, const json::Value& params, JobContext& context)
{
    const auto resolved = services.paths->existingFile(params["take_path"].asString().value_or(""));
    if (!resolved.ok())
        return resolved.error();
    const auto take = readWav(resolved.value().file);
    if (!take.ok())
        return take.error();
    const auto from = params["from_bpm"].asNumber().value_or(0.0);
    const auto to = params["to_bpm"].asNumber().value_or(0.0);
    context.setProgress("fitting", 0, 1);
    const double ratio = to / from;
    const auto fitted = changeTempo(take.value(), ratio);
    if (context.cancelled())
        return cancelledError();

    // Beside a kept take (plan §8.6), else in the job's results folder.
    const auto name =
        resolved.value().file.getFileNameWithoutExtension() + "-" + juce::String(tempoText(to)) + "bpm.wav";
    juce::File folder = resolved.value().file.getParentDirectory();
    if (resolved.value().root != PathGuard::Root::takes)
    {
        folder = services.cache->resultsFolder(context.jobId());
        if (!folder.createDirectory())
            return makeError("write_failed", "Cannot create " + folder.getFullPathName().toStdString());
    }
    const auto target = services.paths->outputFile(folder.getChildFile(name).getFullPathName().toStdString());
    if (!target.ok())
        return target.error();
    if (const auto written = writeWavFloat(target.value(), fitted); !written.ok())
        return written.error();
    context.setProgress("fitting", 1, 1);
    const json::Writer writer;
    writer.root()
        .set("take_path", target.value().getFullPathName().toStdString())
        .set("ratio", ratio)
        .set("duration_s", fitted.seconds());
    return writer.toString();
}

Result<JobType> jobType(const char* name, Worker worker, const char* schemaName,
                        std::function<Result<std::string>(json::Value, JobContext&)> run,
                        std::function<Result<void>(const json::Value&)> check)
{
    const auto schema = embeddedSchema(schemaName);
    if (!schema.ok())
        return schema.error();
    return JobType{.name = name,
                   .worker = worker,
                   .pausable = false,
                   .params = *schema.value(),
                   .run = std::move(run),
                   .check = std::move(check)};
}

// --- prompt.polish ------------------------------------------------------------------------------------------------

// The song's length from its analysis, if the job names one that the cache still holds.
std::optional<double> analysedSeconds(const AudioServices& services, const json::Value& params)
{
    const auto analysisId = params["analysis_id"].asString();
    if (!analysisId)
        return std::nullopt;
    const auto file = services.cache->analysisFolder(*analysisId).getChildFile("analysis.json");
    const auto document = json::Document::parse(file.loadFileAsString().toStdString());
    if (!document.ok())
        return std::nullopt;
    services.cache->touch(file);
    return document.value().root()["duration_s"].asNumber();
}

// Rewrites a description with the arranger's format pass (plan §6.3 layer 3, ADR-052): text only, no audio codes.
Result<std::string> runPolish(AudioServices& services, const json::Value& params, JobContext& context)
{
    const auto choice = currentChoice(services, context);
    if (!choice.ok())
        return choice.error();
    context.setProgress("preparing", 0, 0);
    auto arranger = setFile(services, choice.value().arranger, "", context);
    if (!arranger.ok())
        return arranger.error();
    if (const auto configured = configureAdapter(services, choice.value()); !configured.ok())
        return configured.error();
    AceModelFiles files;
    files.arranger = arranger.value();
    std::random_device random;
    JobSteering steering(context);
    const auto& vocabulary = Vocabulary::embedded();
    const auto& guidance = Guidance::embedded();
    if (!vocabulary.ok())
        return vocabulary.error();
    if (!guidance.ok())
        return guidance.error();
    // Framed as one part of the instrument, and filtered to it (ADR-052): the format pass writes about a whole song.
    const auto instrument = params["instrument"].asString().value_or("");
    const auto polished = services.ace->polish(
        files,
        framePolishInput(params["caption"].asString().value_or(""), vocabulary.value().instrumentLabel(instrument)),
        analysedSeconds(services, params), random(), steering);
    if (!polished.ok())
        return polished.error();
    const auto caption = tidyPolishedCaption(keepPart(vocabulary.value(), polished.value(), instrument));
    if (caption.empty())
        return makeError("polish_failed", "The description could not be rewritten. Try again or edit it yourself.");
    // Re-checked before it is offered (plan §6.3).
    const auto checked = guidance.value().check(
        vocabulary.value(), {.instrument = instrument, .caption = caption, .hostBpm = params["host_bpm"].asNumber()});
    const json::Writer writer;
    writer.root().set("caption", caption).set("check", json::Document::parse(checkJson(checked)).value().root());
    return writer.toString();
}

} // namespace

Result<void> registerAudioJobs(Scheduler& scheduler, AudioServices& services)
{
    auto analyze = jobType(
        "audio.analyze", Worker::light, "audio-analyze.json",
        [&services](json::Value params, JobContext& context) { return runAnalyze(services, params, context); },
        [&services](const json::Value& params) -> Result<void>
        {
            if (const auto song = checkPath(services, params, "song_path"); !song.ok())
                return song;
            return checkPath(services, params, "notes_path");
        });
    if (!analyze.ok())
        return analyze.error();
    if (const auto added = scheduler.registerType(std::move(analyze).value()); !added.ok())
        return added;

    auto generate = jobType(
        "audio.generate", Worker::heavy, "audio-generate.json",
        [&services](json::Value params, JobContext& context) { return runGenerate(services, params, context); },
        [&services](const json::Value& params) -> Result<void>
        {
            // The settings study's settings are refused when submitted unless the engine runs with --study.
            if (params["study"].exists() && !services.studyMode)
            {
                return makeError("invalid_params",
                                 "Study settings are accepted only by an engine started with --study.");
            }
            return checkPath(services, params, "song_path");
        });
    if (!generate.ok())
        return generate.error();
    if (const auto added = scheduler.registerType(std::move(generate).value()); !added.ok())
        return added;

    auto fitTempo = jobType(
        "audio.fit_tempo", Worker::light, "audio-fit-tempo.json",
        [&services](json::Value params, JobContext& context) { return runFitTempo(services, params, context); },
        [&services](const json::Value& params) { return checkPath(services, params, "take_path"); });
    if (!fitTempo.ok())
        return fitTempo.error();
    if (const auto added = scheduler.registerType(std::move(fitTempo).value()); !added.ok())
        return added;

    auto polish = jobType(
        "prompt.polish", Worker::light, "prompt-polish.json",
        [&services](json::Value params, JobContext& context) { return runPolish(services, params, context); },
        [](const json::Value& /*params*/) -> Result<void> { return {}; });
    if (!polish.ok())
        return polish.error();
    return scheduler.registerType(std::move(polish).value());
}
} // namespace sideman::engine
