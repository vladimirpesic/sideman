// T3 real-model tests of the adapter (task P3.2, plan §10.2): acestep.cpp in the engine's process with the real
// model files on the fixture songs, on the processor (reproducible). The models come from SIDEMAN_TEST_MODELS_DIR or
// Sideman's models folder (python3 tools/models/fetch_models.py --set ace-core --set ace-lm-0.6B
// --set ace-dit-base-Q4_K_M --set ace-dit-turbo-Q4_K_M).

#include "ace/AceAdapter.h"
#include "app/Backends.h"
#include "audio/WavFile.h"
#include "common/StorageLocations.h"
#include "models/Manifest.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
using namespace std::chrono_literals;

// The engine loads the compute backends beside its executable before any model task (plan §8.3); the test program
// is elsewhere, so it loads them from the engine's folder once.
void loadBackends()
{
    static const auto loaded = loadComputeBackends(juce::File(SIDEMAN_TEST_ENGINE_DIRECTORY));
    REQUIRE(std::ranges::find(loaded, "CPU") != loaded.end());
}

juce::File modelsFolder()
{
    if (const auto configured = processEnvironment()("SIDEMAN_TEST_MODELS_DIR"))
        return {juce::String(*configured)};
    const auto locations = StorageLocations::resolve(processEnvironment());
    REQUIRE(locations.ok());
    return locations.value().models;
}

juce::File modelFile(const std::string& setId, std::size_t index = 0)
{
    const auto& manifest = Manifest::embedded();
    REQUIRE(manifest.ok());
    const auto* set = manifest.value().find(setId);
    REQUIRE(set != nullptr);
    const auto file = modelsFolder().getChildFile(juce::String(set->files.at(index).name));
    INFO("missing model file " << file.getFullPathName() << " (fetch_models.py --set " << setId << ")");
    REQUIRE(file.existsAsFile());
    return file;
}

AceModelFiles files(const std::string& performer)
{
    loadBackends();
    return {.textEncoder = modelFile("ace-core", 1),
            .vae = modelFile("ace-core", 0),
            .arranger = modelFile("ace-lm-0.6B"),
            .performer = modelFile(performer)};
}

// The first `seconds` of a fixture song's mix as interleaved stereo at 48 kHz.
std::vector<float> fixtureSong(const char* song, double seconds)
{
    const auto file =
        juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs").getChildFile(song).getChildFile("mix.wav");
    const auto audio = readWav(file);
    REQUIRE(audio.ok());
    REQUIRE(audio.value().sampleRate == AceAdapter::sampleRate);
    auto stereo = audio.value().interleavedStereo();
    stereo.resize(std::min(stereo.size(), static_cast<std::size_t>(seconds * AceAdapter::sampleRate) * 2));
    return stereo;
}

// Records what a task reports and cancels it at a chosen performer step.
class RecordingSteering final : public AceSteering
{
public:
    explicit RecordingSteering(std::int64_t cancelAtWritingStep = -1)
        : cancelAt(cancelAtWritingStep)
    {
    }

    [[nodiscard]] bool cancelled() const override { return cancel.load(); }

    void progress(AcePhase phase, std::int64_t step, std::int64_t total) override
    {
        const std::scoped_lock lock(mutex);
        if (phases.empty() || phases.back() != phase)
            phases.push_back(phase);
        if (phase == AcePhase::writing)
        {
            maxWriting = std::max(maxWriting, step);
            writingSteps = total;
            if (cancelAt >= 0 && step >= cancelAt)
                cancel = true;
        }
    }

    [[nodiscard]] bool passedThrough(AcePhase phase) const
    {
        const std::scoped_lock lock(mutex);
        return std::ranges::find(phases, phase) != phases.end();
    }

    [[nodiscard]] std::int64_t maxWritingStep() const
    {
        const std::scoped_lock lock(mutex);
        return maxWriting;
    }

    [[nodiscard]] std::int64_t writingTotal() const
    {
        const std::scoped_lock lock(mutex);
        return writingSteps;
    }

private:
    mutable std::mutex mutex;
    std::vector<AcePhase> phases;
    std::int64_t maxWriting = 0;
    std::int64_t writingSteps = 0;
    std::int64_t cancelAt;
    std::atomic<bool> cancel{false};
};

double rms(const AudioBuffer& audio)
{
    double sum = 0.0;
    for (const float sample : audio.samples)
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    return audio.samples.empty() ? 0.0 : std::sqrt(sum / static_cast<double>(audio.samples.size()));
}

AcePerformRequest bassOverSong(int steps)
{
    return AcePerformRequest{.task = "lego",
                             .track = "bass",
                             .caption = "fingerstyle electric bass, funk, locked to the kick, warm round tone",
                             .bpm = 0,
                             .keyscale = "",
                             .timeSignature = "4",
                             .durationSeconds = 10.0,
                             .steps = steps,
                             .guidanceScale = 1.0,
                             .shift = 1.0,
                             .seeds = {1234},
                             .audioCodes = {},
                             .songLatents = {},
                             .songLatentFrames = 0,
                             .songStereo = {}};
}
} // namespace

TEST_CASE("The arranger listens to a song and keeps its encoding", "[realmodel][ace]")
{
    AceAdapter adapter;
    adapter.configure("CPU", 0);
    RecordingSteering steering;
    const auto heard = adapter.understand(files("ace-dit-base-Q4_K_M"), fixtureSong("blues_01", 20.0), 42, steering);
    REQUIRE(heard.ok());
    CHECK_FALSE(heard.value().caption.empty());
    CHECK(std::abs(heard.value().latentFrames - (20 * AceAdapter::latentRate)) <= 2);
    CHECK(heard.value().latents.size() == static_cast<std::size_t>(heard.value().latentFrames) * 64);
    CHECK(steering.passedThrough(AcePhase::preparing));
    CHECK(steering.passedThrough(AcePhase::listening));
    CHECK(adapter.modelsLoaded());
    CHECK(adapter.activeDevice() == "CPU");
}

TEST_CASE("A part over a song is the same from the song's audio or its encoding, and reproducible", "[realmodel][ace]")
{
    AceAdapter adapter;
    adapter.configure("CPU", 0);
    const auto song = fixtureSong("funk_01", 10.0);
    const auto models = files("ace-dit-base-Q4_K_M");

    auto fromAudio = bassOverSong(8);
    fromAudio.songStereo = song;
    RecordingSteering audioSteering;
    const auto first = adapter.perform(models, fromAudio, audioSteering);
    REQUIRE(first.ok());
    REQUIRE(first.value().takes.size() == 1);
    const auto& take = first.value().takes[0];
    CHECK(take.sampleRate == 48'000);
    CHECK(take.channels == 2);
    CHECK(std::abs(take.seconds() - 10.0) < 0.1);
    CHECK(rms(take) > 1e-3); // not silence
    CHECK(audioSteering.passedThrough(AcePhase::reading));
    CHECK(audioSteering.passedThrough(AcePhase::writing));
    CHECK(audioSteering.passedThrough(AcePhase::rendering));
    CHECK(audioSteering.writingTotal() == 8);
    CHECK(audioSteering.maxWritingStep() == 7); // checked before each of the eight steps
    CHECK(first.value().secondsPerStep > 0.0);
    CHECK(first.value().tilesPerTake >= 1);

    RecordingSteering listening;
    const auto heard = adapter.understand(files("ace-dit-base-Q4_K_M"), song, 42, listening);
    REQUIRE(heard.ok());
    auto fromLatents = bassOverSong(8);
    fromLatents.songLatents = heard.value().latents;
    fromLatents.songLatentFrames = heard.value().latentFrames;
    RecordingSteering latentSteering;
    const auto second = adapter.perform(models, fromLatents, latentSteering);
    REQUIRE(second.ok());
    CHECK_FALSE(latentSteering.passedThrough(AcePhase::reading)); // the song is not encoded again
    CHECK(second.value().takes.at(0).samples == take.samples);    // bit-identical on the processor
}

TEST_CASE("Two takes come from consecutive seeds in one batch", "[realmodel][ace]")
{
    AceAdapter adapter;
    adapter.configure("CPU", 0);
    auto request = bassOverSong(8);
    request.songStereo = fixtureSong("funk_01", 10.0);
    request.seeds = {77, 78};
    RecordingSteering steering;
    const auto performed = adapter.perform(files("ace-dit-base-Q4_K_M"), request, steering);
    REQUIRE(performed.ok());
    REQUIRE(performed.value().takes.size() == 2);
    CHECK(performed.value().takes[0].samples != performed.value().takes[1].samples);
    CHECK(performed.value().tilesPerTake == 1); // 10 s fit in one decoder pass
    CHECK(steering.passedThrough(AcePhase::rendering));
}

TEST_CASE("Cancelling stops the performer between steps", "[realmodel][ace]")
{
    AceAdapter adapter;
    adapter.configure("CPU", 0);
    auto request = bassOverSong(32);
    request.songStereo = fixtureSong("funk_01", 10.0);
    RecordingSteering steering(2);
    const auto started = std::chrono::steady_clock::now();
    const auto performed = adapter.perform(files("ace-dit-base-Q4_K_M"), request, steering);
    REQUIRE_FALSE(performed.ok());
    CHECK(performed.error().code == "cancelled");
    CHECK(steering.maxWritingStep() == 2);
    CHECK_FALSE(steering.passedThrough(AcePhase::rendering));
    CHECK(std::chrono::steady_clock::now() - started < 5min);
}

TEST_CASE("Without a song the arranger writes the part and the performer picks out the instrument", "[realmodel][ace]")
{
    AceAdapter adapter;
    adapter.configure("CPU", 0);
    const AceArrangeRequest arrangement{.caption = "fingerstyle electric bass, funk, warm round tone",
                                        .bpm = 96,
                                        .keyscale = "D minor",
                                        .timeSignature = "4",
                                        .durationSeconds = 10.0,
                                        .temperature = 0.85,
                                        .cfgScale = 2.0,
                                        .topP = 0.9,
                                        .seeds = {5},
                                        .negativePrompt = "",
                                        .useCotCaption = false};
    RecordingSteering arranging;
    const auto arranged = adapter.arrange(files("ace-dit-turbo-Q4_K_M"), arrangement, arranging);
    REQUIRE(arranged.ok());
    const auto& codes = arranged.value().codes;
    REQUIRE(codes.size() == 1);
    CHECK_FALSE(codes[0].empty());
    CHECK(arranged.value().captions == std::vector<std::string>{arrangement.caption}); // not rewritten
    CHECK(arranging.passedThrough(AcePhase::writing));

    const AcePerformRequest sketch{.task = "text2music",
                                   .track = "",
                                   .caption = arrangement.caption,
                                   .bpm = 96,
                                   .keyscale = "D minor",
                                   .timeSignature = "4",
                                   .durationSeconds = 10.0,
                                   .steps = 8,
                                   .guidanceScale = 1.0,
                                   .shift = 3.0,
                                   .seeds = {5},
                                   .audioCodes = codes,
                                   .songLatents = {},
                                   .songLatentFrames = 0,
                                   .songStereo = {}};
    RecordingSteering sketching;
    const auto sketched = adapter.perform(files("ace-dit-turbo-Q4_K_M"), sketch, sketching);
    REQUIRE(sketched.ok());
    CHECK(rms(sketched.value().takes.at(0)) > 1e-3);

    auto extract = bassOverSong(8);
    extract.task = "extract";
    extract.songStereo = sketched.value().takes.at(0).interleavedStereo();
    RecordingSteering extracting;
    const auto extracted = adapter.perform(files("ace-dit-base-Q4_K_M"), extract, extracting);
    REQUIRE(extracted.ok());
    // The performer rounds the length to its own frames; the post-processing (P4.5) trims takes to the song.
    CHECK(std::abs(extracted.value().takes.at(0).seconds() - 10.0) < 0.25);
}

TEST_CASE("Polish rewrites a description, and idle models are unloaded", "[realmodel][ace]")
{
    AceAdapter adapter(300ms);
    adapter.configure("CPU", 0);
    RecordingSteering steering;
    const auto polished = adapter.polish(files("ace-dit-base-Q4_K_M"), "funky bass", std::nullopt, 9, steering);
    REQUIRE(polished.ok());
    INFO("polished: " << polished.value());
    CHECK_FALSE(polished.value().empty());
    CHECK(polished.value() != "funky bass"); // the format pass rewrites the description (ADR-052)
    CHECK(steering.passedThrough(AcePhase::polishing));
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (adapter.modelsLoaded() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(50ms);
    CHECK_FALSE(adapter.modelsLoaded());
    CHECK_FALSE(adapter.activeDevice().has_value());
}
