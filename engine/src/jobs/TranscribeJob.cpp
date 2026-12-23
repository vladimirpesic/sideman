#include "jobs/TranscribeJob.h"

#include "NotesJson.h"
#include "Quantiser.h"
#include "audio/Resampler.h"
#include "audio/WavFile.h"
#include "common/AtomicFile.h"
#include "common/Json.h"
#include "http/Schemas.h"
#include "jobs/AudioJobs.h"
#include "jobs/Scheduler.h"
#include "prompts/Vocabulary.h"
#include "storage/PathGuard.h"
#include "transcribe/NoteCreation.h"
#include "transcribe/TakeNotes.h"
#include "transcribe/Transcriber.h"
#include "transcribe/Weights.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <string>
#include <thread>

namespace sideman::engine
{
namespace
{
constexpr int transcriberRate = 22'050;

// The take mixed to mono (the mean of its channels) at 22 050 Hz.
Result<std::vector<float>> monoForTranscriber(const AudioBuffer& take)
{
    AudioBuffer mono{.sampleRate = take.sampleRate, .channels = 1, .samples = {}};
    const auto frames = static_cast<std::size_t>(take.frames());
    const auto channels = static_cast<std::size_t>(take.channels);
    mono.samples.resize(frames);
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        float sum = 0.0f;
        for (std::size_t channel = 0; channel < channels; ++channel)
            sum += take.samples[(frame * channels) + channel];
        mono.samples[frame] = sum / static_cast<float>(channels);
    }
    if (mono.sampleRate == transcriberRate)
        return std::move(mono.samples);
    auto resampled = resample(mono, transcriberRate, ResampleQuality::audio);
    if (!resampled.ok())
        return resampled.error();
    return std::move(resampled.value().samples);
}

// "6/8" → {6, 8}; the schema has checked the form.
notation::TimeSignature timeSignatureOf(std::string_view text)
{
    notation::TimeSignature signature;
    const auto slash = text.find('/');
    if (slash == std::string_view::npos)
        return signature;
    const std::string numerator(text.substr(0, slash));
    const std::string denominator(text.substr(slash + 1));
    std::from_chars(numerator.c_str(), numerator.c_str() + numerator.size(), signature.numerator);
    std::from_chars(denominator.c_str(), denominator.c_str() + denominator.size(), signature.denominator);
    return signature;
}

// The score's header from the request, the instrument's profile and the take's notes.
notation::TakeHeader headerFor(const json::Value& params, const transcribe::InstrumentProfiles& profiles,
                               const transcribe::TakeNotes& notes)
{
    const auto instrument = params["instrument"].asString().value_or("");
    const auto caption = params["caption_used"].asString().value_or("");
    const auto& vocabulary = Vocabulary::embedded();
    const int program = vocabulary.ok() ? vocabulary.value().gmProgram(instrument, caption).value_or(0) : 0;
    notation::TakeHeader header{.takeId = params["take_id"].asString().value_or(""),
                                .instrument = instrument,
                                .partName = profiles.partName(program, instrument),
                                .gmProgram = program,
                                .bpm = params["bpm"].asNumber().value_or(120.0),
                                .timeSignature = timeSignatureOf(params["time_signature"].asString().value_or("4/4")),
                                .key = std::nullopt,
                                .keySource = "none",
                                .startBar = static_cast<int>(params["start_bar"].asInt64().value_or(1)),
                                .startBeatOffset = params["start_beat_offset"].asNumber().value_or(0.0),
                                .singleLine = notes.singleLine};
    if (const auto requested = notation::parseKey(params["keyscale"].asString().value_or("")))
    {
        header.key = requested;
        header.keySource = "request";
    }
    else if (const auto heard = transcribe::keyOfNotes(notes.played))
    {
        header.key = heard;
        header.keySource = "notes";
    }
    return header;
}

Result<std::string> runTranscribe(AudioServices& services, const json::Value& params, JobContext& context)
{
    const auto started = std::chrono::steady_clock::now();
    const auto resolved = services.paths->existingFile(params["take_path"].asString().value_or(""));
    if (!resolved.ok())
        return resolved.error();
    const auto& weights = transcribe::builtInWeights();
    if (!weights.ok())
        return weights.error();
    const auto& profiles = transcribe::builtInProfiles();
    if (!profiles.ok())
        return profiles.error();
    const auto* profile = profiles.value().find(params["instrument"].asString().value_or(""));
    if (profile == nullptr)
        return makeError("invalid_params", "This instrument has no notes.");

    context.setProgress("reading", 0, 1);
    const auto take = readWav(resolved.value().file);
    if (!take.ok())
        return take.error();
    const auto audio = monoForTranscriber(take.value());
    if (!audio.ok())
        return audio.error();

    context.setProgress("transcribing", 0, 1);
    const unsigned threads = std::max(1U, std::thread::hardware_concurrency() / 2);
    const auto activations = transcribe::computeActivations(
        audio.value(), weights.value(), [&context] { return context.cancelled(); }, threads);
    if (!activations.ok())
        return activations.error();
    const auto events = transcribe::createNotes(activations.value(), transcribe::settingsFor(*profile));
    const auto notes = transcribe::takeNotes(events, *profile);

    notation::Notes document;
    document.header = headerFor(params, profiles.value(), notes);
    document.played = notes.played;
    document.notation = notation::quantise(document.header, document.played);
    document.stats = notation::statsOf(document.played);
    if (context.cancelled())
        return makeError("cancelled", "The job was cancelled.");

    const auto& file = resolved.value().file;
    const auto name = file.getFileNameWithoutExtension() + ".notes.json";
    const auto target = services.paths->outputFile(file.getSiblingFile(name).getFullPathName().toStdString());
    if (!target.ok())
        return target.error();
    if (const auto written = writeFileAtomically(target.value(), notation::toJson(document)); !written.ok())
        return written.error();
    context.setProgress("transcribing", 1, 1);

    const json::Writer writer;
    auto root = writer.root();
    root.set("notes_path", target.value().getFullPathName().toStdString())
        .set("single_line", notes.singleLine)
        .set("key_source", document.header.keySource);
    root.setObject("stats")
        .set("note_count", document.stats.noteCount)
        .set("pitch_min", document.stats.pitchMin)
        .set("pitch_max", document.stats.pitchMax)
        .set("polyphony_max", document.stats.polyphonyMax)
        .set("notes_per_second", document.stats.notesPerSecond);
    root.setObject("timings").set("total_s",
                                  std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
    return writer.toString();
}
} // namespace

Result<void> registerTranscribeJob(Scheduler& scheduler, AudioServices& services)
{
    const auto schema = embeddedSchema("audio-transcribe.json");
    if (!schema.ok())
        return schema.error();
    return scheduler.registerType(JobType{.name = "audio.transcribe",
                                          .worker = Worker::light,
                                          .pausable = false,
                                          .params = *schema.value(),
                                          .run = [&services](json::Value params, JobContext& context)
                                          { return runTranscribe(services, params, context); },
                                          .check = [&services](const json::Value& params) -> Result<void>
                                          {
                                              const auto resolved = services.paths->existingFile(
                                                  params["take_path"].asString().value_or(""));
                                              if (!resolved.ok())
                                                  return resolved.error();
                                              return {};
                                          }});
}
} // namespace sideman::engine
