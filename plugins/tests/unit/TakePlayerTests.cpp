// T1 tests of take playback (task P7.6, plan §8.5): the take sounds at its place in the project while the host plays,
// at the take's gain, on both sides from one channel, not while stopped; takes swapped out are freed only after the
// audio thread has moved on; takes are converted to the host's rate.

#include "TakePlayer.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace sideman;

namespace
{
// A one-channel take of `frames` samples counting up (0.001, 0.002, …), starting at `start` seconds, at 1 kHz.
std::unique_ptr<TakePlayer::Take> ramp(int frames, double start)
{
    auto take = std::make_unique<TakePlayer::Take>();
    take->startSeconds = start;
    take->sampleRate = 1000.0;
    std::vector<float> samples(static_cast<std::size_t>(frames));
    for (int i = 0; i < frames; ++i)
        samples[static_cast<std::size_t>(i)] = static_cast<float>(i + 1) * 0.001f;
    take->channels.push_back(std::move(samples));
    return take;
}
} // namespace

TEST_CASE("A take sounds at its place while the host plays, at its gain, on both sides", "[takeplayer]")
{
    TakePlayer player;
    player.setTake(ramp(100, 1.0)); // from 1.0 s to 1.1 s
    juce::AudioBuffer<float> block(2, 50);
    block.clear();
    player.render(block, 2, true, 0.98, 0.5f); // the block covers 0.98–1.03 s: the take starts 20 samples in
    CHECK(block.getSample(0, 19) == 0.0f);
    CHECK(block.getSample(0, 20) == Catch::Approx(0.0005f));
    CHECK(block.getSample(1, 49) == Catch::Approx(0.015f));
    block.clear();
    player.render(block, 2, false, 1.0, 1.0f); // stopped: nothing
    CHECK(block.getMagnitude(0, 0, 50) == 0.0f);
    player.render(block, 2, true, 1.08, 1.0f); // the take ends 20 samples in
    CHECK(block.getSample(0, 19) == Catch::Approx(0.1f));
    CHECK(block.getSample(0, 20) == 0.0f);
}

TEST_CASE("A swapped-out take is freed only after the audio thread moved on", "[takeplayer]")
{
    TakePlayer player;
    player.setTake(ramp(10, 0.0));
    juce::AudioBuffer<float> block(1, 10);
    player.render(block, 1, true, 0.0, 1.0f);
    player.setTake(ramp(10, 0.0)); // the first one waits
    player.collectGarbage();
    player.render(block, 1, true, 0.0, 1.0f);
    player.render(block, 1, true, 0.0, 1.0f);
    player.collectGarbage(); // two blocks later it is freed; nothing to observe but sanitizers and no crash
    player.setTake(nullptr);
    block.clear();
    player.render(block, 1, true, 0.0, 1.0f);
    CHECK(block.getMagnitude(0, 0, 10) == 0.0f);
}

TEST_CASE("Takes are converted to the host's rate", "[takeplayer]")
{
    juce::AudioBuffer<float> audio(2, 48000);
    audio.clear();
    const auto same = TakePlayer::prepare(audio, 48000.0, 48000.0, 2.0);
    CHECK(same->frames() == 48000);
    CHECK(same->startSeconds == 2.0);
    const auto converted = TakePlayer::prepare(audio, 48000.0, 44100.0, 0.0);
    CHECK(converted->frames() == 44100);
    CHECK(converted->channels.size() == 2);
    CHECK(converted->sampleRate == 44100.0);
}
