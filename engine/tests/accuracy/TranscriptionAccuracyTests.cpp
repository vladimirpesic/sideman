// T3a accuracy of the transcriber (task P8.3, plan §10.3): every pitched fixture stem through the shipped pipeline
// (the 48 kHz stem mixed to mono and resampled, the activation maps, note events with the instrument's profile, the
// single-line cleanup) scored against the fixture's exact notes; each stem's F1 must reach the reference's F1 − 0.01.
// Prints one line per stem and the mean F1 per instrument (recorded in the ADR when the profiles change).

#include "audio/Resampler.h"
#include "audio/WavFile.h"
#include "common/Json.h"
#include "transcribe/NoteCreation.h"
#include "transcribe/TakeNotes.h"
#include "transcribe/Transcriber.h"
#include "transcribe/Weights.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_core/juce_core.h>

#include <cstdio>
#include <map>
#include <utility>

using namespace sideman::engine;
using namespace sideman::engine::transcribe;

namespace
{
std::vector<ScoredNote> truthNotes(const juce::File& truthFile, const std::string& track)
{
    const auto document = sideman::json::Document::parse(truthFile.loadFileAsString().toStdString());
    REQUIRE(document.ok());
    const auto instruments = document.value().root()["instruments"];
    std::vector<ScoredNote> notes;
    for (std::size_t i = 0; i < instruments.size(); ++i)
    {
        if (instruments.at(i)["track"].asString() != track)
            continue;
        const auto list = instruments.at(i)["notes"];
        for (std::size_t n = 0; n < list.size(); ++n)
        {
            notes.push_back({.onsetSeconds = list.at(n)["onset"].asNumber().value_or(0.0),
                             .pitch = static_cast<int>(list.at(n)["pitch"].asInt64().value_or(0))});
        }
    }
    return notes;
}

std::vector<float> monoAt22050(const juce::File& stem)
{
    const auto audio = readWav(stem);
    REQUIRE(audio.ok());
    AudioBuffer mono{.sampleRate = audio.value().sampleRate, .channels = 1, .samples = {}};
    const auto channels = static_cast<std::size_t>(audio.value().channels);
    const auto frames = audio.value().samples.size() / channels;
    mono.samples.reserve(frames);
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        float sum = 0.0f;
        for (std::size_t c = 0; c < channels; ++c)
            sum += audio.value().samples[(frame * channels) + c];
        mono.samples.push_back(sum / static_cast<float>(channels));
    }
    auto resampled = resample(mono, 22'050, ResampleQuality::audio);
    REQUIRE(resampled.ok());
    return std::move(resampled).value().samples;
}

struct StemScore
{
    std::string track;
    double f1 = 0.0;
    double referenceF1 = 0.0;
};

// One stem ("song/track") through the shipped pipeline, scored against the fixture's notes.
StemScore scoreStem(const std::string& stem, double referenceF1)
{
    const juce::File songs(SIDEMAN_TEST_FIXTURES_DIRECTORY "/songs");
    const auto slash = stem.find('/');
    REQUIRE(slash != std::string::npos);
    const auto song = songs.getChildFile(stem.substr(0, slash));
    const auto track = stem.substr(slash + 1);
    const auto& weights = builtInWeights();
    REQUIRE(weights.ok());
    const auto& profiles = builtInProfiles();
    REQUIRE(profiles.ok());
    const auto* profile = profiles.value().find(track);
    REQUIRE(profile != nullptr);

    const auto audio = monoAt22050(song.getChildFile("stems").getChildFile(track + ".wav"));
    const auto maps = computeActivations(audio, weights.value(), {});
    REQUIRE(maps.ok());
    const auto notes = takeNotes(createNotes(maps.value(), settingsFor(*profile)), *profile);
    std::vector<ScoredNote> estimated;
    estimated.reserve(notes.played.size());
    for (const auto& note : notes.played)
        estimated.push_back({.onsetSeconds = note.startSeconds, .pitch = note.pitch});
    const auto score = scoreNotes(truthNotes(song.getChildFile("truth.json"), track), estimated);
    return {.track = track, .f1 = score.f1, .referenceF1 = referenceF1};
}
} // namespace

TEST_CASE("Every pitched fixture stem is transcribed at least as well as by the reference", "[accuracy]")
{
    const juce::File references(SIDEMAN_TEST_DATA_DIRECTORY "/basic_pitch/notes");
    auto files = references.findChildFiles(juce::File::findFiles, false, "*.json");
    files.sort();
    REQUIRE(files.size() == 63);
    std::map<std::string, std::pair<double, int>> byInstrument; // sum of F1, stems
    for (const auto& file : files)
    {
        const auto reference = sideman::json::Document::parse(file.loadFileAsString().toStdString());
        REQUIRE(reference.ok());
        const auto stem = reference.value().root()["stem"].asString().value_or("");
        const auto score = scoreStem(stem, reference.value().root()["f1"].asNumber().value_or(0.0));
        std::printf("%-22s F1 %.3f (reference %.3f)\n", stem.c_str(), score.f1, score.referenceF1);
        INFO(stem);
        CHECK(score.f1 >= score.referenceF1 - 0.01);
        auto& [sum, count] = byInstrument[score.track];
        sum += score.f1;
        ++count;
    }
    for (const auto& [instrument, total] : byInstrument)
        std::printf("%-10s mean F1 %.3f over %d stems\n", instrument.c_str(), total.first / total.second, total.second);
}
