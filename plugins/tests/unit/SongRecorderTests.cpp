// T1 tests of Listen while playing's recorder (task P7.2, plan §8.5 step 1, UX_SPEC §6.3): blocks of the Song input at
// host positions, as the audio thread delivers them.

#include "SongRecorder.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

namespace
{
constexpr double rate = 48'000.0;
constexpr int block = 480; // 10 ms
constexpr double bpm = 120.0;

using sideman::HostPosition;
using sideman::SongRecorder;

// A block of a 220 Hz sine (or silence) on both channels.
juce::AudioBuffer<float> songBlock(std::int64_t firstFrame, float level = 0.5f)
{
    juce::AudioBuffer<float> audio(2, block);
    for (int frame = 0; frame < block; ++frame)
    {
        const auto t = static_cast<double>(firstFrame + frame) / rate;
        const auto value = level * static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * t));
        audio.setSample(0, frame, value);
        audio.setSample(1, frame, value);
    }
    return audio;
}

HostPosition at(double seconds, bool playing, std::optional<std::pair<double, double>> loop = std::nullopt)
{
    HostPosition position;
    position.playing = playing;
    position.bpm = bpm;
    position.signature = sideman::TimeSignature{.numerator = 4, .denominator = 4};
    position.seconds = seconds;
    position.quarterNotes = seconds * bpm / 60.0;
    position.looping = loop.has_value();
    position.loopQuarterNotes = loop;
    return position;
}

// The capture after REQUIRE(has_value()).
const SongRecorder::Capture& taken(const std::optional<SongRecorder::Capture>& capture)
{
    static const SongRecorder::Capture none;
    return capture ? *capture : none;
}

// Plays from `fromSeconds` for `seconds`, block by block; returns the host time reached.
double play(SongRecorder& recorder, double fromSeconds, double seconds, float level = 0.5f)
{
    double now = fromSeconds;
    for (int i = 0; i < static_cast<int>(std::lround(seconds * rate / block)); ++i)
    {
        const auto frame = static_cast<std::int64_t>(std::llround(now * rate));
        recorder.process(songBlock(frame, level), at(now, true));
        now += block / rate;
    }
    return now;
}

// Twelve seconds of the song recorded from 4 s, until the host stopped.
void checkFromFourSeconds(const SongRecorder::Capture& capture)
{
    CHECK(capture.ending == SongRecorder::Ending::stopped);
    CHECK(capture.heardSignal);
    CHECK(capture.sampleRate == rate);
    CHECK(capture.start.seconds == 4.0);
    CHECK(static_cast<int>(capture.channels.size()) == 2);
    CHECK(std::abs(capture.frames() - (12.0 * rate)) <= block);
    // The first recorded sample is the song at 4 s.
    CHECK(std::abs(capture.channels[0][1] - songBlock(static_cast<std::int64_t>(4.0 * rate)).getSample(0, 1)) < 1e-6f);
}
} // namespace

TEST_CASE("Listening waits for Play, records from that position and ends when the host stops", "[recorder]")
{
    SongRecorder recorder;
    recorder.arm(rate, 2);
    CHECK(recorder.state() == SongRecorder::State::waiting);
    for (int i = 0; i < 10; ++i)
        recorder.process(songBlock(0), at(4.0, false)); // stopped: nothing is recorded
    CHECK(recorder.state() == SongRecorder::State::waiting);

    const double end = play(recorder, 4.0, 12.0);
    CHECK(recorder.state() == SongRecorder::State::listening);
    CHECK(std::abs(recorder.elapsedSeconds() - 12.0) < 0.02);
    CHECK(recorder.heardSignal());
    CHECK(recorder.peaks().size() >= 1199);
    recorder.process(songBlock(0), at(end, false));
    REQUIRE(recorder.state() == SongRecorder::State::finished);

    const auto captureTaken = recorder.take();
    REQUIRE(captureTaken.has_value());
    checkFromFourSeconds(taken(captureTaken));
    CHECK(recorder.state() == SongRecorder::State::idle);
}

TEST_CASE("Armed while a loop plays, listening starts at the loop start and ends after one pass", "[recorder]")
{
    // A loop of bars 1–6 (0–20 quarter notes, 10 s at 120 BPM), already playing at 3 s.
    const std::pair<double, double> loop{0.0, 20.0};
    SongRecorder recorder;
    recorder.arm(rate, 2);
    int index = 0;
    const auto step = [&]
    {
        // The host jumps back to the loop start at 10 s.
        const double now = std::fmod(3.0 + (index++ * block / rate), 10.0);
        recorder.process(songBlock(static_cast<std::int64_t>(now * rate)), at(now, true, loop));
    };
    for (int i = 0; i < 700; ++i) // 3 s to 10 s
        step();
    CHECK(recorder.state() == SongRecorder::State::waiting); // not from the middle of the loop
    step();                                                  // back to 0 s
    CHECK(recorder.state() == SongRecorder::State::listening);
    while (recorder.state() == SongRecorder::State::listening)
        step();
    const auto captureTaken = recorder.take();
    REQUIRE(captureTaken.has_value());
    const auto& capture = taken(captureTaken);
    CHECK(capture.ending == SongRecorder::Ending::loopEnd);
    CHECK(capture.start.seconds.value_or(-1.0) < 0.02);
    CHECK(std::abs(capture.frames() - (10.0 * rate)) <= block);
}

TEST_CASE("Stop keeps what was heard; Cancel and a Stop while waiting keep nothing", "[recorder]")
{
    SongRecorder recorder;
    recorder.arm(rate, 2);
    const double end = play(recorder, 0.0, 2.0);
    recorder.stop();
    recorder.process(songBlock(0), at(end, true));
    const auto captureTaken = recorder.take();
    REQUIRE(captureTaken.has_value());
    const auto& capture = taken(captureTaken);
    CHECK(capture.ending == SongRecorder::Ending::user);
    CHECK(std::abs(capture.frames() - (2.0 * rate)) <= block);

    recorder.arm(rate, 2);
    play(recorder, 0.0, 1.0);
    recorder.cancel();
    CHECK(recorder.state() == SongRecorder::State::idle);
    CHECK_FALSE(recorder.take().has_value());

    recorder.arm(rate, 2);
    recorder.stop(); // still waiting for Play
    CHECK(recorder.state() == SongRecorder::State::idle);
}

TEST_CASE("Listening ends after four minutes", "[recorder]")
{
    SongRecorder recorder;
    recorder.arm(rate, 2);
    play(recorder, 0.0, SongRecorder::longestSeconds + 1.0);
    const auto captureTaken = recorder.take();
    REQUIRE(captureTaken.has_value());
    const auto& capture = taken(captureTaken);
    CHECK(capture.ending == SongRecorder::Ending::limit);
    CHECK(capture.frames() == static_cast<int>(SongRecorder::longestSeconds * rate));
}

TEST_CASE("A silent Song input is recorded but marked as silent, and a mono input fills both channels", "[recorder]")
{
    SongRecorder recorder;
    recorder.arm(rate, 2);
    const double end = play(recorder, 0.0, 4.0, 0.0f);
    CHECK_FALSE(recorder.heardSignal());
    recorder.process(songBlock(0), at(end, false));
    const auto silentTaken = recorder.take();
    REQUIRE(silentTaken.has_value());
    const auto& silent = taken(silentTaken);
    CHECK_FALSE(silent.heardSignal);

    recorder.arm(rate, 2);
    double now = 0.0;
    for (int i = 0; i < 100; ++i)
    {
        juce::AudioBuffer<float> mono(1, block);
        mono.copyFrom(0, 0, songBlock(static_cast<std::int64_t>(i) * block), 0, 0, block);
        recorder.process(mono, at(now, true));
        now += block / rate;
    }
    recorder.process(songBlock(0), at(now, false));
    const auto captureTaken = recorder.take();
    REQUIRE(captureTaken.has_value());
    const auto& capture = taken(captureTaken);
    CHECK(static_cast<int>(capture.channels.size()) == 2);
    CHECK(capture.channels[1][100] == capture.channels[0][100]);
    CHECK(std::ranges::max(capture.channels[1]) > 0.4f);
}
