#pragma once

#include "SidemanCore.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace sideman
{
// The Sideman audio effect (plan §8.2, F-06, F-07): main bus mono or stereo in and out, plus the sidechain bus "Song"
// (disabled, mono or stereo). The main input passes through while songMonitor is on; latency is 0.
class SidemanProcessor final : public juce::AudioProcessor
{
public:
    // Plugin state format version; setStateInformation() accepts versions 1…stateVersion (plan §13).
    static constexpr int stateVersion = 1;

    // Automatable parameter IDs (plan §8.2).
    static constexpr const char* takeGainId = "takeGain";
    static constexpr const char* songMonitorId = "songMonitor";
    static constexpr const char* playbackEnabledId = "playbackEnabled";

    SidemanProcessor();
    ~SidemanProcessor() override;

    SidemanProcessor(const SidemanProcessor&) = delete;
    SidemanProcessor& operator=(const SidemanProcessor&) = delete;
    SidemanProcessor(SidemanProcessor&&) = delete;
    SidemanProcessor& operator=(SidemanProcessor&&) = delete;

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    [[nodiscard]] bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;

    [[nodiscard]] juce::AudioProcessorEditor* createEditor() override;

    [[nodiscard]] bool hasEditor() const override { return true; }

    [[nodiscard]] const juce::String getName() const override;

    [[nodiscard]] bool acceptsMidi() const override { return false; }

    [[nodiscard]] bool producesMidi() const override { return false; }

    [[nodiscard]] bool isMidiEffect() const override { return false; }

    [[nodiscard]] double getTailLengthSeconds() const override { return 0.0; }

    [[nodiscard]] int getNumPrograms() override { return 1; }

    [[nodiscard]] int getCurrentProgram() override { return 0; }

    void setCurrentProgram(int /*index*/) override {}

    [[nodiscard]] const juce::String getProgramName(int /*index*/) override { return {}; }

    void changeProgramName(int /*index*/, const juce::String& /*name*/) override {}

    void getStateInformation(juce::MemoryBlock& destination) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    [[nodiscard]] SidemanCore& core() noexcept { return sidemanCore; }

    [[nodiscard]] juce::AudioProcessorValueTreeState& parameters() noexcept { return state; }

private:
    static BusesProperties buses();
    static juce::AudioProcessorValueTreeState::ParameterLayout parameterLayout();

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>& songMonitor;
    SidemanCore sidemanCore;
};
} // namespace sideman
