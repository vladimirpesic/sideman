// T1 test of a project opened on another computer (plan P10.2, §8.9): a take whose file is gone comes back from the
// audio embedded in the project, and a take with neither file nor embedded audio is reported missing; the plugin's own
// processor and session, without the engine.

#include "SidemanProcessor.h"
#include "TakeEmbedding.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <memory>

namespace
{
// A one-second take of a 440 Hz tone at `file`.
sideman::TakeInfo toneTake(const juce::File& file, const std::string& id)
{
    juce::AudioBuffer<float> audio(2, 48'000);
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const auto value =
            0.25f * std::sin(static_cast<float>(i) * 2.0f * juce::MathConstants<float>::pi * 440.0f / 48'000.0f);
        audio.setSample(0, i, value);
        audio.setSample(1, i, value);
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(48'000.0).withNumChannels(2).withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()));
    writer.reset();
    sideman::TakeInfo take;
    take.id = id;
    take.file = file.getFullPathName().toStdString();
    take.lengthSeconds = 1.0;
    take.instrument = "bass";
    take.captionUsed = "warm fingerstyle bass";
    take.quality = "draft";
    take.timeSignature = "4/4";
    return take;
}
} // namespace

TEST_CASE("On another computer, takes come back from the project's embedded audio, or show as missing",
          "[editor][takes]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder elsewhere; // the first computer's folders, gone on this one
    const auto kept = toneTake(elsewhere.path().getChildFile("kept.wav"), sideman::TakeStore::newId());
    const auto lost = toneTake(elsewhere.path().getChildFile("lost.wav"), sideman::TakeStore::newId());
    const auto embedded = sideman::embedTake(juce::File(juce::String(kept.file)));
    REQUIRE(embedded.ok());
    sideman::SessionState state;
    state.projectId = sideman::TakeStore::newId();
    state.takes = {kept, lost};
    state.embedTakes = true;
    state.embedded = {sideman::EmbeddedTake{.takeId = kept.id, .data = embedded.value()}};
    REQUIRE(elsewhere.path().getChildFile("kept.wav").deleteFile());
    REQUIRE(elsewhere.path().getChildFile("lost.wav").deleteFile());

    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    processor.model().restore(state);
    auto& session = processor.model();
    REQUIRE(session.takes().size() == 2);
    CHECK(session.takeAudioPresent(kept.id));
    CHECK_FALSE(session.takeAudioPresent(lost.id));
    // The restored take lives in this computer's folders now, with its audio.
    const auto& restored = session.takes().front();
    const juce::File file(juce::String(restored.file));
    CHECK(file.existsAsFile());
    CHECK_FALSE(file.isAChildOf(elsewhere.path()));
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    REQUIRE(reader != nullptr);
    CHECK(reader->lengthInSamples == 48'000);
}
