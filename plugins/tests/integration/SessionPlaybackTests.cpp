// T2 test of a take's playback when the host changes its sample rate (task P10.2): the plugin's own Session and
// TakePlayer play the active take at the host's rate, also when the host prepares playback only after the project
// was restored, or changes its rate while it plays.

#include "Session.h"
#include "SidemanCore.h"
#include "TakePlayer.h"
#include "common/HostContext.h"
#include "common/StorageLocations.h"
#include "reaper/ReaperBridge.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>

namespace
{
constexpr double toneHz = 1'000.0;

void runFor(std::chrono::milliseconds time)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil(static_cast<int>(time.count()));
}

// Five seconds of a 1 kHz tone at 48 kHz.
void writeTone(const juce::File& file)
{
    REQUIRE(file.getParentDirectory().createDirectory());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(48'000).withNumChannels(1).withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    juce::AudioBuffer<float> tone(1, 48'000 * 5);
    for (int i = 0; i < tone.getNumSamples(); ++i)
        tone.setSample(0, i, 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * toneHz * i / 48'000.0)));
    REQUIRE(writer->writeFromAudioSampleBuffer(tone, 0, tone.getNumSamples()));
}

// The frequency the player produces for 0.1 s from 1 s into the take, at `rate`, from its zero crossings.
double playedFrequency(sideman::TakePlayer& player, double rate)
{
    const auto frames = static_cast<int>(rate / 10.0);
    juce::AudioBuffer<float> block(2, frames);
    // A block first: a newly loaded take crossfades from the one before over 5 ms.
    block.clear();
    player.render(block, 2, true, 0.5, 1.0f);
    block.clear();
    player.render(block, 2, true, 1.0, 1.0f);
    int crossings = 0;
    for (int i = 1; i < frames; ++i)
    {
        if ((block.getSample(0, i - 1) < 0.0f) != (block.getSample(0, i) < 0.0f))
            ++crossings;
    }
    return crossings / 2.0 / 0.1;
}
} // namespace

TEST_CASE("The active take plays at the host's rate when the host prepares or changes it", "[session][playback]")
{
    const sideman::test::ScopedTestStorage storage;
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto file = storage.locations().cache.getChildFile("results/tone/take1.wav");
    writeTone(file);

    std::atomic<double> rate{0.0}; // the host has not prepared playback yet
    sideman::SidemanCore core(juce::File(), storage.locations());
    sideman::ReaperBridge reaper{[] { return juce::MessageManager::getInstance()->isThisTheMessageThread(); }};
    sideman::HostContext host;
    sideman::TakePlayer player;
    sideman::SongRecorder recorder;
    sideman::Session session(
        core, reaper, host, player, recorder, storage.locations(), [&rate] { return rate.load(); }, [] { return true; },
        [](const sideman::SessionState&) {});
    session.restore({.projectId = "tone",
                     .songJson = std::nullopt,
                     .takes = {{.id = "tone-take",
                                .file = file.getFullPathName().toStdString(),
                                .sha256 = {},
                                .startSeconds = 0.0,
                                .startQuarterNotes = 0.0,
                                .lengthSeconds = 5.0,
                                .instrument = "drums",
                                .captionUsed = "tone",
                                .seed = 1,
                                .quality = "draft",
                                .bpm = 120.0,
                                .timeSignature = "4/4",
                                .keyscale = {},
                                .created = {},
                                .notes = {}}},
                     .activeTakeId = std::string("tone-take"),
                     .embedTakes = false,
                     .embedded = {}});

    for (const double hostRate : {44'100.0, 96'000.0, 48'000.0})
    {
        INFO(hostRate);
        rate = hostRate;
        // The session's timer (four times a second) notices the new rate and loads the take again in the background.
        double played = 0.0;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (std::abs(played - toneHz) >= 20.0 && std::chrono::steady_clock::now() < deadline)
        {
            runFor(std::chrono::milliseconds(250));
            played = playedFrequency(player, hostRate);
        }
        CHECK(std::abs(played - toneHz) < 20.0);
    }
}
