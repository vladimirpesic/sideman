// T1 tests of the energy share behind instrument dominance (task P5.6, ADR-060): a part matches itself at any level,
// accounts for its share of a mixture, and scores near zero where the mixture has no energy; silence gives nothing.

#include "audio/Dominance.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using namespace sideman::engine;

namespace
{
constexpr int rate = 48000;

// `seconds` of a sine at `hz` with `amplitude`, stereo.
AudioBuffer tone(double hz, float amplitude, double seconds = 2.0)
{
    AudioBuffer audio{.sampleRate = rate, .channels = 2, .samples = {}};
    const auto frames = static_cast<std::size_t>(seconds * rate);
    audio.samples.resize(frames * 2);
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        const auto value =
            amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(frame) / rate));
        audio.samples[frame * 2] = value;
        audio.samples[(frame * 2) + 1] = value;
    }
    return audio;
}

AudioBuffer sum(const AudioBuffer& a, const AudioBuffer& b)
{
    auto mixed = a;
    for (std::size_t i = 0; i < mixed.samples.size(); ++i)
        mixed.samples[i] += b.samples[i];
    return mixed;
}
} // namespace

TEST_CASE("A part matches itself at any level", "[dominance]")
{
    const auto part = tone(220.0, 0.5F);
    CHECK(energyShare(part, part).value_or(0.0) == Catch::Approx(1.0).margin(1e-9));
    CHECK(energyShare(part, tone(220.0, 0.05F)).value_or(0.0) == Catch::Approx(1.0).margin(1e-6));
}

TEST_CASE("A part accounts for its share of a mixture", "[dominance]")
{
    // Equal amplitudes: the 220 Hz part carries half the mixture's energy.
    const auto part = tone(220.0, 0.4F);
    const auto mixture = sum(part, tone(3000.0, 0.4F));
    CHECK(energyShare(mixture, part).value_or(0.0) == Catch::Approx(0.5).margin(0.05));
    // Three times the amplitude: 90 % of the energy.
    const auto loud = sum(tone(220.0, 0.6F), tone(3000.0, 0.2F));
    CHECK(energyShare(loud, part).value_or(0.0) == Catch::Approx(0.9).margin(0.05));
}

TEST_CASE("A part where the mixture has no energy scores near zero; silence gives nothing", "[dominance]")
{
    CHECK(energyShare(tone(220.0, 0.4F), tone(6000.0, 0.4F)).value_or(1.0) < 0.05);
    const AudioBuffer silence{
        .sampleRate = rate, .channels = 2, .samples = std::vector<float>(static_cast<std::size_t>(rate) * 4, 0.0F)};
    CHECK_FALSE(energyShare(silence, tone(220.0, 0.4F)).has_value());
    CHECK_FALSE(energyShare(tone(220.0, 0.4F), tone(220.0, 0.4F, 0.05)).has_value()); // shorter than a frame
}
