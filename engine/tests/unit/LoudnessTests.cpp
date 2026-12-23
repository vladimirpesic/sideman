// T1 tests of the loudness meter (task P4.4): the EBU Tech 3341 minimum-requirement signals for integrated loudness
// (cases 1–5, stereo 1 kHz sines at 48 kHz, within ±0.1 LU) and true-peak signals whose sample peaks miss the true
// peak, within the +0.2/−0.4 dB tolerance of Tech 3341; normalisation to −18 LUFS with a −1 dBTP ceiling (plan §8.5).

#include "audio/Loudness.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

using namespace sideman::engine;

namespace
{
constexpr int rate = 48'000;

// Stereo 1 kHz sine segments: (level in dBFS per channel, seconds).
AudioBuffer segments(const std::vector<std::pair<double, double>>& parts, double frequency = 1000.0)
{
    AudioBuffer audio{.sampleRate = rate, .channels = 2, .samples = {}};
    std::size_t frame = 0;
    for (const auto& [level, seconds] : parts)
    {
        const double amplitude = std::pow(10.0, level / 20.0);
        const auto frames = static_cast<std::size_t>(std::lround(seconds * rate));
        for (std::size_t i = 0; i < frames; ++i, ++frame)
        {
            const auto value = static_cast<float>(
                amplitude * std::sin(2.0 * std::numbers::pi * frequency * static_cast<double>(frame) / rate));
            audio.samples.push_back(value);
            audio.samples.push_back(value);
        }
    }
    return audio;
}

// A stereo sine at `frequency` with a starting phase, so that its samples miss its crests.
AudioBuffer phasedSine(double frequency, double phaseDegrees, double peakDbfs, double seconds)
{
    AudioBuffer audio{.sampleRate = rate, .channels = 2, .samples = {}};
    const double amplitude = std::pow(10.0, peakDbfs / 20.0);
    const double phase = phaseDegrees * std::numbers::pi / 180.0;
    const auto frames = static_cast<std::size_t>(seconds * rate);
    for (std::size_t i = 0; i < frames; ++i)
    {
        const auto value = static_cast<float>(
            amplitude * std::sin((2.0 * std::numbers::pi * frequency * static_cast<double>(i) / rate) + phase));
        audio.samples.push_back(value);
        audio.samples.push_back(value);
    }
    return audio;
}

void checkIntegrated(const std::vector<std::pair<double, double>>& parts, double expected)
{
    const auto measured = measureLoudness(segments(parts));
    REQUIRE(measured.integratedLufs.has_value());
    CHECK(std::abs(measured.integratedLufs.value_or(0.0) - expected) <= 0.1);
}
} // namespace

TEST_CASE("Integrated loudness meets the EBU Tech 3341 minimum requirements", "[loudness]")
{
    SECTION("case 1: −23 dBFS for 20 s reads −23 LUFS")
    {
        checkIntegrated({{-23.0, 20.0}}, -23.0);
    }
    SECTION("case 2: −33 dBFS for 20 s reads −33 LUFS")
    {
        checkIntegrated({{-33.0, 20.0}}, -33.0);
    }
    SECTION("case 3: quiet parts below the relative gate do not count")
    {
        checkIntegrated({{-36.0, 10.0}, {-23.0, 60.0}, {-36.0, 10.0}}, -23.0);
    }
    SECTION("case 4: parts below the absolute gate do not count either")
    {
        checkIntegrated({{-72.0, 10.0}, {-36.0, 10.0}, {-23.0, 60.0}, {-36.0, 10.0}, {-72.0, 10.0}}, -23.0);
    }
    SECTION("case 5: louder and quieter parts above the gates average to −23 LUFS")
    {
        checkIntegrated({{-26.0, 20.0}, {-20.0, 20.1}, {-26.0, 20.0}}, -23.0);
    }
}

TEST_CASE("True peak finds the crests between samples", "[loudness]")
{
    // A quarter of the sample rate with a 45° phase: every sample is 3 dB below the crest.
    const std::vector<std::pair<double, double>> shapes{
        {12'000.0, 45.0}, {8'000.0, 30.0}, {6'000.0, 22.5}, {997.0, 0.0}};
    for (const auto& [frequency, phase] : shapes)
    {
        INFO(frequency << " Hz, " << phase << "°");
        const auto measured = measureLoudness(phasedSine(frequency, phase, -6.0, 1.0));
        REQUIRE(measured.truePeakDbtp.has_value());
        const double error = measured.truePeakDbtp.value_or(0.0) - -6.0;
        CHECK(error <= 0.2);
        CHECK(error >= -0.4);
    }
    // Sample peak of the first shape is 3 dB below the true peak; the meter must not report it.
    const auto first = phasedSine(12'000.0, 45.0, -6.0, 1.0);
    float samplePeak = 0.0F;
    for (const float sample : first.samples)
        samplePeak = std::max(samplePeak, std::abs(sample));
    CHECK(20.0 * std::log10(static_cast<double>(samplePeak)) < -8.9);
}

TEST_CASE("Silence has no loudness and is left alone", "[loudness]")
{
    const AudioBuffer silence{
        .sampleRate = rate, .channels = 2, .samples = std::vector<float>(std::size_t{rate} * 4, 0.0F)};
    const auto measured = measureLoudness(silence);
    CHECK_FALSE(measured.integratedLufs.has_value());
    CHECK_FALSE(measured.truePeakDbtp.has_value());
    CHECK(normalisationGainDb(measured, -18.0, -1.0) == 0.0);
    const AudioBuffer tooShort{.sampleRate = rate, .channels = 1, .samples = std::vector<float>(1000, 0.5F)};
    CHECK_FALSE(measureLoudness(tooShort).integratedLufs.has_value()); // shorter than one 400 ms block
}

TEST_CASE("Takes are brought to −18 LUFS unless their true peak would pass −1 dBTP", "[loudness]")
{
    // A −30 dBFS sine reads −30 LUFS (stereo 1 kHz): +12 dB brings it to −18 LUFS, its peak to −12 + 3 dBTP.
    auto quiet = segments({{-30.0, 10.0}});
    const auto before = measureLoudness(quiet);
    const auto gain = normalisationGainDb(before, -18.0, -1.0);
    CHECK(std::abs(gain - 12.0) <= 0.1);
    applyGainDb(quiet, gain);
    CHECK(std::abs(measureLoudness(quiet).integratedLufs.value_or(0.0) - -18.0) <= 0.1);

    // A loud signal with sharp peaks: a crest factor of 20 dB cannot reach −18 LUFS under the ceiling.
    AudioBuffer peaky{.sampleRate = rate, .channels = 2, .samples = std::vector<float>(std::size_t{rate} * 20, 0.0F)};
    for (std::size_t frame = 0; frame < peaky.samples.size() / 2; frame += 4800)
    {
        peaky.samples[frame * 2] = 0.9F;
        peaky.samples[(frame * 2) + 1] = 0.9F;
    }
    const auto measured = measureLoudness(peaky);
    REQUIRE(measured.truePeakDbtp.has_value());
    const auto limited = normalisationGainDb(measured, -18.0, -1.0);
    CHECK(std::abs((measured.truePeakDbtp.value_or(0.0) + limited) - -1.0) < 1e-9);
}
