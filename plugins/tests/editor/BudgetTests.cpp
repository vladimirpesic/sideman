// T1 tests of the plugin's budgets of plan §10.4, in optimised builds: an audio block while a take plays, the window's
// first frame and the plugin's memory with its window open. The plugin's own processor and editor, without the engine.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"
#include "editor/Regions.h"

#include "Dispatch.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>

#if defined(NDEBUG)
namespace
{
using namespace std::chrono_literals;

constexpr double rate = 48'000.0;
constexpr int blockFrames = 64;

// The host playing at 120 BPM in 4/4 from `seconds`.
class PlayingHost final : public juce::AudioPlayHead
{
public:
    [[nodiscard]] juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying(true);
        info.setTimeInSeconds(seconds);
        info.setTimeInSamples(static_cast<std::int64_t>(std::llround(seconds * rate)));
        info.setBpm(120.0);
        info.setTimeSignature(juce::AudioPlayHead::TimeSignature{.numerator = 4, .denominator = 4});
        info.setPpqPosition(seconds * 2.0);
        return info;
    }

    double seconds = 0.0;
};

// A take of `seconds` of a 220 Hz tone at `file`, from the project's start.
sideman::TakeInfo toneTake(const juce::File& file, double seconds)
{
    const auto frames = static_cast<int>(seconds * rate);
    juce::AudioBuffer<float> audio(2, frames);
    for (int i = 0; i < frames; ++i)
    {
        const auto value =
            0.25f
            * std::sin(static_cast<float>(i) * juce::MathConstants<float>::twoPi * 220.0f / static_cast<float>(rate));
        audio.setSample(0, i, value);
        audio.setSample(1, i, value);
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(audio, 0, frames));
    writer.reset();
    sideman::TakeInfo take;
    take.id = sideman::TakeStore::newId();
    take.file = file.getFullPathName().toStdString();
    take.lengthSeconds = seconds;
    take.instrument = "bass";
    take.captionUsed = "warm fingerstyle bass";
    take.quality = "draft";
    take.timeSignature = "4/4";
    return take;
}

#if defined(__linux__)
// The process's resident memory in KiB, or -1.
std::int64_t residentKiB()
{
    juce::StringArray lines;
    juce::File("/proc/self/status").readLines(lines);
    for (const auto& line : lines)
    {
        if (line.startsWith("VmRSS:"))
            return line.fromFirstOccurrenceOf(":", false, false).trim().getLargeIntValue();
    }
    return -1;
}
#endif
} // namespace

TEST_CASE("An audio block takes at most 5 % of its time while a take plays", "[editor][budget]")
{
    // Plan §10.4: processBlock takes at most 5 % of the block's time at 48 kHz in blocks of 64 samples, here in stereo
    // with the song input connected and the active take playing with the host.
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    sideman::SessionState state;
    state.projectId = sideman::TakeStore::newId();
    state.takes = {toneTake(folder.path().getChildFile("take.wav"), 30.0)};
    state.activeTakeId = state.takes.front().id;

    sideman::SidemanProcessor processor;
    const auto stereo = juce::AudioChannelSet::stereo();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses = {stereo, stereo};
    layout.outputBuses = {stereo};
    REQUIRE(processor.setBusesLayout(layout));
    processor.prepareToPlay(rate, blockFrames);
    processor.model().restore(state);
    PlayingHost host;
    processor.setPlayHead(&host);
    juce::AudioBuffer<float> buffer(processor.getTotalNumInputChannels(), blockFrames);
    juce::MidiBuffer midi;
    // The take is read in the background; it plays once it is in.
    REQUIRE(sideman::test::dispatchUntil(
        [&]
        {
            buffer.clear();
            host.seconds = 1.0;
            processor.processBlock(buffer, midi);
            return buffer.getMagnitude(0, 0, blockFrames) > 0.1f;
        }));

    constexpr int blocks = 20'000; // 26.7 s of audio
    host.seconds = 0.0;
    const auto started = std::chrono::steady_clock::now();
    for (int block = 0; block < blocks; ++block)
    {
        buffer.clear();
        processor.processBlock(buffer, midi);
        host.seconds += blockFrames / rate;
    }
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const double audio = blocks * blockFrames / rate;
    INFO("processing took " << (100.0 * elapsed / audio) << " % of the audio's time");
    CHECK(elapsed <= 0.05 * audio);
    processor.setPlayHead(nullptr);
}

TEST_CASE("The window shows its first frame within 250 ms of opening", "[editor][budget]")
{
    // Plan §10.4: from opening the editor to its first frame at most 250 ms, the first window of the process.
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(rate, 512);
    const auto started = std::chrono::steady_clock::now();
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    const auto frame = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
    const auto elapsed = std::chrono::steady_clock::now() - started;
    CHECK(frame.isValid());
    const double milliseconds = std::chrono::duration<double, std::milli>(elapsed).count();
    INFO("first frame after " << milliseconds << " ms");
    CHECK(elapsed <= 250ms);
}

TEST_CASE("A frame of the take tray is drawn within 8 ms while a take plays", "[editor][budget]")
{
    // Plan §10.4: an animation frame takes at most 8 ms (CI runners as the proxy for macOS and Windows machines): here
    // the tray of five takes repainting as the selected one plays, drawn by JUCE's software renderer on every system.
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    sideman::SessionState state;
    state.projectId = sideman::TakeStore::newId();
    for (int i = 0; i < 5; ++i)
        state.takes.push_back(toneTake(folder.path().getChildFile("take" + juce::String(i) + ".wav"), 20.0));
    state.activeTakeId = state.takes.front().id;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(rate, 512);
    processor.model().restore(state);
    PlayingHost host;
    host.seconds = 5.0;
    processor.setPlayHead(&host);
    juce::AudioBuffer<float> buffer(processor.getTotalNumInputChannels(), 512);
    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi); // the host's position reaches the window
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    juce::Component* tray = nullptr;
    for (auto* child : editor->getChildren())
    {
        if (dynamic_cast<sideman::TakesRegion*>(child) != nullptr)
            tray = child;
    }
    REQUIRE(tray != nullptr);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(1000); // the cards' waveforms are read meanwhile
    const juce::Image frame(juce::Image::ARGB, tray->getWidth(), tray->getHeight(), true, juce::SoftwareImageType());
    constexpr int frames = 30;
    const auto started = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i)
    {
        host.seconds += 1.0 / 30.0;
        processor.processBlock(buffer, midi);
        juce::Graphics g(frame);
        tray->paintEntireComponent(g, true);
    }
    const auto perFrame = (std::chrono::steady_clock::now() - started) / frames;
    const double milliseconds = std::chrono::duration<double, std::milli>(perFrame).count();
    INFO("a frame of the tray took " << milliseconds << " ms");
    CHECK(perFrame <= 8ms);
    processor.setPlayHead(nullptr);
}

#if defined(__linux__)
TEST_CASE("The plugin with its window open takes at most 80 MB besides its takes", "[editor][budget]")
{
    // Plan §10.4: the plugin's memory, without takes, at most 80 MB: here what an instance and its open window add to
    // the process.
    const sideman::test::ScopedTestStorage storage;
    const auto before = residentKiB();
    REQUIRE(before > 0);
    {
        sideman::SidemanProcessor processor;
        processor.prepareToPlay(rate, 512);
        const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
        static_cast<void>(editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f));
        juce::MessageManager::getInstance()->runDispatchLoopUntil(500);
        const auto with = residentKiB();
        INFO("the instance and its window add " << (with - before) / 1024 << " MB");
        CHECK(with - before <= 80 * 1024);
    }
}
#endif
#endif
