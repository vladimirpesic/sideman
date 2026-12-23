// T1 tests of alignment and tempo (tasks P4.2, P4.3) on the fixture recordings: a stem moved by known offsets is found
// again within 5 ms against its song, and loops stretched by ±3 % are measured and brought back within 0.2 %.

#include "audio/Loudness.h"
#include "audio/Onsets.h"
#include "audio/PostProcess.h"
#include "audio/Tempo.h"
#include "audio/WavFile.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
// The first `seconds` of a recording.
AudioBuffer excerpt(AudioBuffer audio, double seconds)
{
    const auto samples =
        static_cast<std::size_t>(seconds * audio.sampleRate) * static_cast<std::size_t>(audio.channels);
    audio.samples.resize(std::min(audio.samples.size(), samples));
    return audio;
}

AudioBuffer fixture(const std::string& song, const std::string& file)
{
    const auto path =
        juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("songs").getChildFile(song).getChildFile(file);
    auto audio = readWav(path);
    REQUIRE(audio.ok());
    return std::move(audio).value();
}

// Moves `recording` by `delaySeconds` and checks that the move is found against `reference` within `tolerance`.
void checkFound(const OnsetEnvelope& reference, const AudioBuffer& recording, double delaySeconds, double tolerance)
{
    INFO("moved by " << delaySeconds * 1000.0 << " ms");
    auto moved = recording;
    shiftInTime(moved, delaySeconds);
    const auto alignment = alignEnvelopes(reference, onsetEnvelope(moved));
    REQUIRE(alignment.has_value());
    CHECK(std::abs(alignment.value_or(Alignment{}).delaySeconds - delaySeconds) <= tolerance);
}

// At the target loudness, or quieter with its true peak at the ceiling (a take with sharp peaks).
void checkLoudness(const PostProcessReport& report, const PostProcessTarget& target)
{
    REQUIRE(report.loudnessLufs.has_value());
    REQUIRE(report.truePeakDbtp.has_value());
    const double loudness = report.loudnessLufs.value_or(0.0);
    const double peak = report.truePeakDbtp.value_or(0.0);
    INFO(loudness << " LUFS, " << peak << " dBTP");
    CHECK(peak <= target.ceilingDbtp + 0.01);
    CHECK((std::abs(loudness - target.targetLufs) <= 0.2
           || (loudness < target.targetLufs && std::abs(peak - target.ceilingDbtp) <= 0.01)));
}

double relativeError(double measured, double expected)
{
    return std::abs((measured / expected) - 1.0);
}

// A loop at `bpm` stretched by `ratio` is measured at bpm × ratio and fitted back to bpm.
void checkStretchedLoop(const AudioBuffer& loop, double bpm, double ratio)
{
    const auto stretched = changeTempo(loop, ratio);
    CHECK(std::abs(static_cast<double>(stretched.frames()) - (static_cast<double>(loop.frames()) / ratio)) <= 1.0);
    const auto measured = measureTempo(stretched, bpm);
    REQUIRE(measured.has_value());
    CHECK(relativeError(measured.value_or(0.0), bpm * ratio) <= 0.002);
    CHECK(needsTempoFit(measured.value_or(0.0), bpm));
    const auto after = measureTempo(changeTempo(stretched, bpm / measured.value_or(bpm)), bpm);
    REQUIRE(after.has_value());
    CHECK(relativeError(after.value_or(0.0), bpm) <= 0.002);
}
} // namespace

TEST_CASE("A recording moved in time is found again within 5 ms", "[timing]")
{
    const std::vector<std::pair<std::string, std::string>> recordings{
        {"blues_01", "mix.wav"}, {"funk_01", "stems/bass.wav"}, {"rock_01", "stems/guitar.wav"}};
    for (const auto& [song, file] : recordings)
    {
        INFO(song << " " << file);
        const auto recording = fixture(song, file);
        const auto reference = onsetEnvelope(recording);
        // Up to half a beat (208 ms at the fastest of these songs, 144 BPM): further away, music that repeats every
        // beat fits a beat earlier just as well, and the aligner takes the smaller offset.
        for (const double delay : {0.0011, 0.0373, -0.1204, 0.1853})
            checkFound(reference, recording, delay, 0.005);
    }
}

TEST_CASE("A part is placed against a song holding other instruments within their onset differences", "[timing]")
{
    // A stem against its whole mix: different instruments' onsets register a few milliseconds apart (a bass about
    // 7 ms, a guitar about 25 ms on these songs), which is why the post-processing corrects only larger offsets.
    for (const auto& [song, file] : std::vector<std::pair<std::string, std::string>>{{"blues_01", "stems/bass.wav"},
                                                                                     {"funk_01", "stems/bass.wav"},
                                                                                     {"rock_01", "stems/guitar.wav"},
                                                                                     {"funk_01", "stems/drums.wav"}})
    {
        INFO(song << " " << file);
        const auto mix = onsetEnvelope(fixture(song, "mix.wav"));
        const auto stem = fixture(song, file);
        for (const double delay : {0.0, 0.0373, -0.0373})
            checkFound(mix, stem, delay, 0.030);
    }
}

TEST_CASE("Takes are searched within half a sixteenth note of the song", "[timing]")
{
    CHECK(std::abs(alignmentWindowSeconds(144.0) - (60.0 / 144.0 / 8.0)) < 1e-12);
    CHECK(std::abs(alignmentWindowSeconds(60.0) - 0.125) < 1e-12);
    CHECK(alignmentWindowSeconds(30.0) == 0.25); // at most 250 ms (plan §8.5)
    CHECK(alignmentWindowSeconds(0.0) == 0.25);
}

TEST_CASE("Moving audio keeps its length and fills with silence", "[timing]")
{
    const AudioBuffer audio{.sampleRate = 1000, .channels = 2, .samples = {1, 2, 3, 4, 5, 6, 7, 8}};
    auto later = audio;
    shiftInTime(later, 0.001); // one frame later
    CHECK(later.samples == std::vector<float>{0, 0, 1, 2, 3, 4, 5, 6});
    auto earlier = audio;
    shiftInTime(earlier, -0.002);
    CHECK(earlier.samples == std::vector<float>{5, 6, 7, 8, 0, 0, 0, 0});
    const AudioBuffer silence{.sampleRate = 48'000, .channels = 1, .samples = std::vector<float>(96'000, 0.0F)};
    CHECK_FALSE(alignTake(silence, silence).has_value());
    CHECK_FALSE(alignEnvelopes(onsetEnvelope(audio), onsetEnvelope(audio, 64)).has_value()); // different rates
}

TEST_CASE("A loop's tempo is measured near the host's", "[timing]")
{
    for (const auto& [song, bpm] : std::vector<std::pair<std::string, double>>{
             {"blues_01", 144.0}, {"funk_01", 100.0}, {"rock_01", 136.0}, {"electronic_01", 124.0}})
    {
        INFO(song);
        const auto measured = measureTempo(fixture(song, "mix.wav"), bpm);
        REQUIRE(measured.has_value());
        CHECK(relativeError(measured.value_or(0.0), bpm) <= 0.002);
        CHECK_FALSE(needsTempoFit(measured.value_or(0.0), bpm));
    }
}

TEST_CASE("Loops stretched by 3 % either way are measured and brought back to the host tempo within 0.2 %", "[timing]")
{
    for (const auto& [song, bpm] : std::vector<std::pair<std::string, double>>{{"funk_01", 100.0}, {"rock_01", 136.0}})
    {
        const auto mix = excerpt(fixture(song, "mix.wav"), 12.0);
        for (const double ratio : {1.03, 0.97})
        {
            INFO(song << " at " << ratio);
            checkStretchedLoop(mix, bpm, ratio);
        }
    }
}

TEST_CASE("Tempo fits only past half a percent, and unchanged takes stay as they are", "[timing]")
{
    CHECK_FALSE(needsTempoFit(100.4, 100.0));
    CHECK(needsTempoFit(100.6, 100.0));
    CHECK(needsTempoFit(99.4, 100.0));
    const AudioBuffer take{.sampleRate = 48'000, .channels = 1, .samples = std::vector<float>(1000, 0.25F)};
    CHECK(changeTempo(take, 1.0).samples == take.samples);
    CHECK(changeTempo(take, 1.03).samples == take.samples); // too short for the stretcher
    const AudioBuffer silence{.sampleRate = 48'000, .channels = 1, .samples = std::vector<float>(480'000, 0.0F)};
    CHECK_FALSE(measureTempo(silence, 120.0).has_value());
}

TEST_CASE("A take that is late and slow is locked to the song, cut to its length and brought to -18 LUFS", "[timing]")
{
    // The funk song's bass as a "take" that came out 2 % slow and 60 ms late (plan §8.5).
    const auto mix = fixture("funk_01", "mix.wav");
    auto take = changeTempo(fixture("funk_01", "stems/bass.wav"), 0.98);
    shiftInTime(take, 0.060);
    const auto songOnsets = onsetEnvelope(mix);
    const PostProcessTarget target{
        .bpm = 100.0, .durationSeconds = mix.seconds(), .targetLufs = -18.0, .ceilingDbtp = -1.0};
    const auto report = postProcess(take, &songOnsets, target);

    REQUIRE(report.measuredBpm.has_value());
    CHECK(relativeError(report.measuredBpm.value_or(0.0), 98.0) <= 0.002);
    CHECK(relativeError(report.stretchRatio, 100.0 / 98.0) <= 0.002);
    REQUIRE(report.measuredOffsetSeconds.has_value());
    CHECK(std::abs(report.appliedOffsetSeconds - 0.060) <= 0.015); // within the bass's onset difference (about 5 ms)
    CHECK(std::abs(take.seconds() - mix.seconds()) < 1e-3);
    checkLoudness(report, target);
    const auto residual = alignEnvelopes(songOnsets, onsetEnvelope(take));
    REQUIRE(residual.has_value());
    CHECK(std::abs(residual.value_or(Alignment{}).delaySeconds) <= 0.015);
}

TEST_CASE("Small offsets are left alone, and takes without a song are not moved", "[timing]")
{
    const auto mix = fixture("funk_01", "mix.wav");
    auto take = fixture("funk_01", "stems/bass.wav");
    shiftInTime(take, 0.008);
    const auto songOnsets = onsetEnvelope(mix);
    const PostProcessTarget target{.bpm = 100.0, .durationSeconds = 10.0, .targetLufs = -20.0, .ceilingDbtp = -1.0};
    const auto report = postProcess(take, &songOnsets, target);
    CHECK(report.measuredOffsetSeconds.has_value());
    CHECK(report.appliedOffsetSeconds == 0.0); // below the 20 ms of instruments' onset differences
    CHECK(report.stretchRatio == 1.0);         // on tempo already
    CHECK(std::abs(take.seconds() - 10.0) < 1e-3);
    checkLoudness(report, target);

    auto alone = fixture("funk_01", "stems/bass.wav");
    const auto withoutSong = postProcess(alone, nullptr, target);
    CHECK_FALSE(withoutSong.measuredOffsetSeconds.has_value());
    CHECK(withoutSong.appliedOffsetSeconds == 0.0);
}
