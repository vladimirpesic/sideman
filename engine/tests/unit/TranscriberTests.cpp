// T1 tests of the transcriber (task P8.2, plan §8.10.3, §10.2): the built-in weights, parity with the Basic Pitch
// reference stage by stage (engine/tests/data/basic_pitch/stages, written by transcribe-reference.yml in P8.1), the
// joining of windows, cancellation and the time budget.

#include "common/Json.h"
#include "transcribe/FrontEnd.h"
#include "transcribe/Network.h"
#include "transcribe/Transcriber.h"
#include "transcribe/Weights.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <numbers>
#include <string>

using namespace sideman::engine::transcribe;

namespace
{
// Plan P8.2: 1e-4 for the front-end stages (tightened to 2e-5 after measurement) and 1e-3 for the activation maps
// (confirmed); ADR-063.
constexpr float frontEndTolerance = 2e-5f;
constexpr float mapTolerance = 1e-3f;

struct Stage
{
    std::vector<std::size_t> shape;
    std::vector<float> values;
};

using Stages = std::map<std::string, Stage, std::less<>>;

// A reference stage file: "SDMNSTG1", a little-endian uint32 index length, the JSON index, then float32 data.
Stages readStages(const juce::File& file)
{
    juce::MemoryBlock block;
    REQUIRE(file.loadFileAsData(block));
    REQUIRE(block.getSize() >= 12);
    std::vector<char> bytes(block.getSize());
    std::memcpy(bytes.data(), block.getData(), bytes.size());
    REQUIRE(std::string_view(bytes.data(), 8) == "SDMNSTG1");
    std::uint32_t length = 0;
    std::memcpy(&length, bytes.data() + 8, sizeof length);
    REQUIRE(12 + std::size_t{length} <= bytes.size());
    const auto document = sideman::json::Document::parse(std::string_view(bytes.data() + 12, length));
    REQUIRE(document.ok());
    const auto index = document.value().root();
    const std::size_t dataStart = 12 + std::size_t{length};
    Stages stages;
    for (std::size_t i = 0; i < index.size(); ++i)
    {
        const auto entry = index.at(i);
        const auto offset = static_cast<std::size_t>(entry["offset"].asInt64().value_or(-1));
        const auto count = static_cast<std::size_t>(entry["count"].asInt64().value_or(-1));
        REQUIRE(dataStart + offset + (count * sizeof(float)) <= bytes.size());
        Stage stage;
        for (std::size_t d = 0; d < entry["shape"].size(); ++d)
            stage.shape.push_back(static_cast<std::size_t>(entry["shape"].at(d).asInt64().value_or(0)));
        stage.values.resize(count);
        if (count > 0)
            std::memcpy(stage.values.data(), bytes.data() + dataStart + offset, count * sizeof(float));
        stages.emplace(entry["name"].asString().value_or(""), std::move(stage));
    }
    return stages;
}

std::vector<juce::File> stageFiles()
{
    const juce::File folder(SIDEMAN_TEST_DATA_DIRECTORY "/basic_pitch/stages");
    const auto found = folder.findChildFiles(juce::File::findFiles, false, "*.bin");
    std::vector<juce::File> files(found.begin(), found.end());
    std::ranges::sort(files,
                      [](const juce::File& a, const juce::File& b) { return a.getFileName() < b.getFileName(); });
    return files;
}

float largestDifference(std::span<const float> a, std::span<const float> b)
{
    REQUIRE(a.size() == b.size());
    float largest = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i)
        largest = std::max(largest, std::abs(a[i] - b[i]));
    return largest;
}

// The reference lays the harmonic stack out as frame × bin × harmonic; the port as harmonic × frame × bin.
std::vector<float> channelFirst(const std::vector<float>& stack)
{
    std::vector<float> reordered(stack.size());
    for (std::size_t c = 0; c < harmonicCount; ++c)
        for (std::size_t t = 0; t < windowFrames; ++t)
            for (std::size_t b = 0; b < stackedBins; ++b)
                reordered[(((c * windowFrames) + t) * stackedBins) + b] =
                    stack[(((t * stackedBins) + b) * harmonicCount) + c];
    return reordered;
}

const ModelWeights& weights()
{
    const auto& loaded = builtInWeights();
    REQUIRE(loaded.ok());
    return loaded.value();
}

// A deterministic take: a line of harmonic tones, one per half second, gliding between pitches, with a soft chord.
std::vector<float> take(std::size_t samples)
{
    std::vector<float> audio(samples);
    constexpr double rate = 22'050.0;
    double phase = 0.0;
    for (std::size_t i = 0; i < samples; ++i)
    {
        const double t = static_cast<double>(i) / rate;
        const auto step = static_cast<int>(t * 2.0);
        const double midi = 40.0 + static_cast<double>((step * 7) % 24) + (0.3 * std::sin(t * 5.0));
        phase += 2.0 * std::numbers::pi * 440.0 * std::pow(2.0, (midi - 69.0) / 12.0) / rate;
        double value = 0.0;
        for (int h = 1; h <= 4; ++h)
            value += std::sin(phase * h) / (h * 2.0);
        value += (0.1 * std::sin(2.0 * std::numbers::pi * 261.63 * t))
                 + (0.1 * std::sin(2.0 * std::numbers::pi * 329.63 * t));
        audio[i] = static_cast<float>(0.3 * value);
    }
    return audio;
}

// basic-pitch's run_inference written out literally: every window of range(0, len(padded), hop), each window's
// maps without 15 frames on each side, joined, trimmed to floor(samples · 86 / 22 050).
Activations referenceJoin(std::span<const float> audio)
{
    constexpr std::size_t overlap = std::size_t{30} * 256;
    constexpr std::size_t step = windowSamples - overlap;
    std::vector<float> padded(overlap / 2, 0.0f);
    padded.insert(padded.end(), audio.begin(), audio.end());
    FrontEnd frontEnd(weights());
    Network network(weights());
    std::vector<float> harmonics(harmonicCount * windowFrames * stackedBins);
    WindowMaps maps;
    Activations joined;
    for (std::size_t start = 0; start < padded.size(); start += step)
    {
        std::vector<float> window(windowSamples, 0.0f);
        for (std::size_t i = 0; i < windowSamples && start + i < padded.size(); ++i)
            window[i] = padded[start + i];
        frontEnd.run(window, harmonics);
        network.run(harmonics, maps);
        for (std::size_t frame = 15; frame < windowFrames - 15; ++frame)
        {
            joined.note.insert(joined.note.end(), maps.note.begin() + static_cast<std::ptrdiff_t>(frame * pitchCount),
                               maps.note.begin() + static_cast<std::ptrdiff_t>((frame + 1) * pitchCount));
            joined.onset.insert(joined.onset.end(),
                                maps.onset.begin() + static_cast<std::ptrdiff_t>(frame * pitchCount),
                                maps.onset.begin() + static_cast<std::ptrdiff_t>((frame + 1) * pitchCount));
            joined.contour.insert(joined.contour.end(),
                                  maps.contour.begin() + static_cast<std::ptrdiff_t>(frame * contourBins),
                                  maps.contour.begin() + static_cast<std::ptrdiff_t>((frame + 1) * contourBins));
        }
    }
    joined.frames = static_cast<std::size_t>(std::floor(static_cast<double>(audio.size()) * (86.0 / 22'050.0)));
    joined.note.resize(joined.frames * pitchCount);
    joined.onset.resize(joined.frames * pitchCount);
    joined.contour.resize(joined.frames * contourBins);
    return joined;
}

#if defined(NDEBUG)
// Window `index` computed on its own from the zero-led take, compared with the frames it gives the joined maps.
void checkWindow(std::span<const float> audio, const Activations& joined, std::size_t index)
{
    constexpr std::size_t step = windowSamples - (std::size_t{30} * 256);
    std::vector<float> window(windowSamples, 0.0f);
    for (std::size_t i = 0; i < windowSamples; ++i)
    {
        const std::size_t position = (index * step) + i;
        if (position >= 3'840 && position - 3'840 < audio.size())
            window[i] = audio[position - 3'840];
    }
    FrontEnd frontEnd(weights());
    Network network(weights());
    std::vector<float> harmonics(harmonicCount * windowFrames * stackedBins);
    WindowMaps maps;
    frontEnd.run(window, harmonics);
    network.run(harmonics, maps);
    for (std::size_t k = 0; k < windowFrames - 30 && (index * 142) + k < joined.frames; ++k)
    {
        const std::size_t frame = (index * 142) + k;
        CHECK(std::equal(maps.note.begin() + static_cast<std::ptrdiff_t>((15 + k) * pitchCount),
                         maps.note.begin() + static_cast<std::ptrdiff_t>((16 + k) * pitchCount),
                         joined.note.begin() + static_cast<std::ptrdiff_t>(frame * pitchCount)));
    }
}
#endif

Activations transcribed(std::span<const float> audio, unsigned threads = 0)
{
    auto result = computeActivations(audio, weights(), {}, threads);
    REQUIRE(result.ok());
    return std::move(result).value();
}

// One stem's front-end stages; true when the file holds the detailed stages (octave signals, complex bins, stack).
bool checkFrontEnd(const Stages& reference, FrontEnd& frontEnd, std::vector<float>& harmonics)
{
    FrontEndStages stages;
    frontEnd.run(reference.at("input").values, harmonics, &stages);
    CHECK(largestDifference(stages.cqt, reference.at("cqt").values) <= frontEndTolerance);

    auto log = reference.at("cqt").values;
    normaliseLog(log, weights());
    CHECK(largestDifference(log, reference.at("log").values) <= frontEndTolerance);
    auto normalised = reference.at("log").values;
    batchNormalise(normalised, weights());
    CHECK(largestDifference(normalised, reference.at("batch_norm").values) <= frontEndTolerance);

    if (!reference.contains("harmonics"))
        return false;
    for (std::size_t octave = 1; octave < octaves; ++octave)
    {
        const auto& signal = reference.at("downsampled_" + std::to_string(octave)).values;
        CHECK(largestDifference(stages.downsampled[octave - 1], signal) <= frontEndTolerance);
    }
    CHECK(largestDifference(stages.cqtComplex, reference.at("cqt_complex").values) <= frontEndTolerance);
    stackHarmonics(reference.at("batch_norm").values, harmonics);
    CHECK(largestDifference(harmonics, channelFirst(reference.at("harmonics").values)) <= frontEndTolerance);
    return true;
}

void checkMaps(const WindowMaps& maps, const Stages& reference)
{
    CHECK(largestDifference(maps.contour, reference.at("contour").values) <= mapTolerance);
    CHECK(largestDifference(maps.note, reference.at("note").values) <= mapTolerance);
    CHECK(largestDifference(maps.onset, reference.at("onset").values) <= mapTolerance);
}
} // namespace

TEST_CASE("The built-in weights load and match the architecture", "[transcriber]")
{
    const auto& w = weights();
    CHECK(w.cqtReal.size() == binsPerOctave * cqtKernelLength);
    CHECK(w.lowpass.size() == cqtKernelLength);
    CHECK(w.binScale.size() == cqtBins);
    CHECK(w.contour.weights.size() == std::size_t{8} * 8 * 3 * 39);
    CHECK(w.onsetReduced.inputs == 33);
    CHECK(std::abs(w.logEpsilon - 1e-10f) < 1e-15f);
    CHECK(w.logFactor == 10.0f);
}

TEST_CASE("A weights file that does not match the architecture is refused", "[transcriber]")
{
    const auto parse = [](std::string_view text)
    {
        std::vector<std::byte> file(text.size());
        std::ranges::transform(text, file.begin(), [](char c) { return static_cast<std::byte>(c); });
        return parseWeights(file);
    };
    CHECK(parse("").error().code == "invalid_weights");
    CHECK(parse("NOTWEIGHTS--").error().code == "invalid_weights");

    const std::string index = R"({"nodes":[],"tensors":[]})";
    std::string file = "SDMNWTS1";
    const auto length = static_cast<std::uint32_t>(index.size());
    file.append(reinterpret_cast<const char*>(&length), sizeof length); // NOLINT: little-endian bytes of the length
    const auto empty = parse(file + index);
    REQUIRE_FALSE(empty.ok());
    CHECK(empty.error().code == "invalid_weights");
    CHECK(empty.error().message.find("model_1/cq_t2010v2_1/conv1d") != std::string::npos);
    CHECK(parse(file + index.substr(0, 10)).error().code == "invalid_weights");
}

TEST_CASE("The front end matches the reference stage by stage", "[transcriber]")
{
    // The transform runs from the window's samples; each later stage is fed the reference's previous stage, because
    // near the log's floor (power 1e-10) the reference's own float32 rounding of the magnitude (about 1e-6) moves the
    // normalised log by up to 3e-3 (ADR-063).
    const auto files = stageFiles();
    REQUIRE(files.size() == 8);
    FrontEnd frontEnd(weights());
    std::vector<float> harmonics(harmonicCount * windowFrames * stackedBins);
    std::size_t detailed = 0;
    for (const auto& file : files)
    {
        INFO(file.getFileNameWithoutExtension().toStdString());
        if (checkFrontEnd(readStages(file), frontEnd, harmonics))
            ++detailed;
    }
    CHECK(detailed == 2);
}

TEST_CASE("The activation maps match the reference", "[transcriber]")
{
    FrontEnd frontEnd(weights());
    Network network(weights());
    std::vector<float> harmonics(harmonicCount * windowFrames * stackedBins);
    WindowMaps maps;
    for (const auto& file : stageFiles())
    {
        INFO(file.getFileNameWithoutExtension().toStdString());
        const auto reference = readStages(file);
        frontEnd.run(reference.at("input").values, harmonics);
        network.run(harmonics, maps);
        checkMaps(maps, reference);
        if (reference.contains("harmonics"))
        {
            network.run(channelFirst(reference.at("harmonics").values), maps);
            checkMaps(maps, reference);
        }
    }
}

TEST_CASE("A whole stem's joined maps match the reference", "[transcriber]")
{
    std::size_t stems = 0;
    for (const auto& file : stageFiles())
    {
        const auto reference = readStages(file);
        if (!reference.contains("audio"))
            continue;
        ++stems;
        const auto maps = transcribed(reference.at("audio").values);
        const auto& note = reference.at("stitched_note");
        REQUIRE(note.shape.size() == 2);
        CHECK(maps.frames == note.shape[0]);
        CHECK(largestDifference(maps.note, note.values) <= mapTolerance);
        CHECK(largestDifference(maps.onset, reference.at("stitched_onset").values) <= mapTolerance);
    }
    CHECK(stems == 1);
}

TEST_CASE("Takes are joined from windows as the reference joins them", "[transcriber]")
{
    // One second, exactly one window of zero-led samples, one sample more, and silence.
    for (const std::size_t samples : {std::size_t{22'050}, std::size_t{40'004}, std::size_t{40'005}, std::size_t{100}})
    {
        {
            INFO(samples << " samples");
            const auto audio = take(samples);
            const auto maps = transcribed(audio);
            const auto expected = referenceJoin(audio);
            CHECK(maps.frames == expected.frames);
            CHECK(maps.note == expected.note);
            CHECK(maps.onset == expected.onset);
            CHECK(maps.contour == expected.contour);
        }
    }
    const auto none = transcribed({});
    CHECK(none.frames == 0);
    CHECK(none.note.empty());
}

TEST_CASE("The result does not depend on the number of threads", "[transcriber]")
{
    const auto audio = take(std::size_t{22'050} * 5);
    const auto one = transcribed(audio, 1);
    const auto several = transcribed(audio, 3);
    CHECK(one.frames == activationFrames(audio.size()));
    CHECK(one.note == several.note);
    CHECK(one.onset == several.onset);
    CHECK(one.contour == several.contour);
}

TEST_CASE("Cancelling ends the work between windows", "[transcriber]")
{
    const auto audio = take(std::size_t{22'050} * 6);
    std::atomic<int> checks{0};
    const auto result = computeActivations(audio, weights(), [&checks] { return checks.fetch_add(1) >= 1; }, 1);
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().code == "cancelled");
    CHECK(checks.load() == 2); // one window ran, the check before the second ended the work
}

#if defined(NDEBUG)
TEST_CASE("Three minutes are transcribed within the time budget", "[transcriber]")
{
    // Plan §10.4: at least 10× real time on one core of the CI Linux runner (optimised builds), so 3 minutes take at
    // most 18 s. The first, a middle and the last window are checked against windows computed on their own.
    const auto audio = take(std::size_t{22'050} * 180);
    const auto started = std::chrono::steady_clock::now();
    const auto maps = transcribed(audio, 1);
    const auto elapsed = std::chrono::steady_clock::now() - started;
    CHECK(maps.frames == activationFrames(audio.size()));
#if defined(__linux__)
    CHECK(elapsed <= std::chrono::seconds(18)); // the plan's budget, set for the CI Linux runner
#else
    CHECK(elapsed <= std::chrono::seconds(54)); // other runners: no gross regression
#endif
    for (const std::size_t window : {std::size_t{0}, std::size_t{37}, (maps.frames - 1) / 142})
        checkWindow(audio, maps, window);
}
#endif
