#pragma once

#include "ModelSetup.h"
#include "Session.h"
#include "SidemanCore.h"
#include "TakePlayer.h"
#include "common/HostContext.h"
#include "common/StateCodec.h"
#include "reaper/ReaperBridge.h"
#include "ui/Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <clap-juce-extensions/clap-juce-extensions.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>

namespace sideman
{
// The Sideman audio effect (plan §8.2, F-06, F-07): main bus mono or stereo in and out, plus the sidechain bus "Song"
// (disabled, mono or stereo). The main input passes through while songMonitor is on; latency is 0.
//
// One processor serves VST3, AU and CLAP (F-18). The CLAP base classes are inert in VST3 and AU: clap_properties tells
// the CLAP instance apart (is_clap), and clap_juce_audio_processor_capabilities reaches CLAP host extensions through
// getExtension() and getClapHost() (REAPER's API, P6.2); its defaults describe Sideman's ports (input 0 is the main
// input).
class SidemanProcessor final
    : public juce::AudioProcessor
    , public clap_juce_extensions::clap_properties
    , public clap_juce_extensions::clap_juce_audio_processor_capabilities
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

    // The track's name chooses a new instance's instrument (UX_SPEC §6.6).
    void updateTrackProperties(const TrackProperties& properties) override;

    void getStateInformation(juce::MemoryBlock& destination) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    [[nodiscard]] SidemanCore& core() noexcept { return sidemanCore; }

    // The host's position, published by every audio block; read on the message thread only (one reader).
    [[nodiscard]] HostContext& host() noexcept { return hostContext; }

    // REAPER's extension API in REAPER (VST3), detached elsewhere; message thread only (plan Appendix B).
    [[nodiscard]] ReaperBridge& reaper() noexcept { return reaperBridge; }

    [[nodiscard]] juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &vst3Extensions; }

    // What the instance saves with the project besides its parameters (StateCodec); any thread but the audio thread.
    [[nodiscard]] SessionState session() const;
    void setSession(SessionState newSession);

    [[nodiscard]] juce::AudioProcessorValueTreeState& parameters() noexcept { return state; }

    // The song, description, generation and takes the editor shows (message thread only).
    [[nodiscard]] Session& model() noexcept { return songSession; }

    // The sound engine's files and their download (message thread only).
    [[nodiscard]] ModelSetup& setup() noexcept { return modelSetup; }

private:
    static BusesProperties buses();
    // In REAPER, the name of Sideman's track through REAPER's functions (message thread only).
    void nameFromReaper();
    static juce::AudioProcessorValueTreeState::ParameterLayout parameterLayout();

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>& songMonitor;
    SidemanCore sidemanCore;
    HostContext hostContext;
    mutable std::mutex sessionMutex;
    SessionState sessionState;
    ReaperBridge reaperBridge{[] { return juce::MessageManager::existsAndIsCurrentThread(); }};

    // Receives the VST3 host application, through which REAPER offers its API.
    class Vst3Extensions final : public juce::VST3ClientExtensions
    {
    public:
        explicit Vst3Extensions(ReaperBridge& reaperBridge)
            : bridge(&reaperBridge)
        {
        }

        void setIHostApplication(Steinberg::FUnknown* host) override { bridge->attachVst3Host(host); }

    private:
        ReaperBridge* bridge;
    };

    Vst3Extensions vst3Extensions{reaperBridge};

    std::atomic<float>& takeGain;
    std::atomic<float>& playbackEnabled;
    std::atomic<double> hostSampleRate{0.0};
    TakePlayer takePlayer;
    SongRecorder songRecorder;
    Session songSession;
    ModelSetup modelSetup{sidemanCore};
    // The window's typeface, kept from the first window on, so the next windows open without loading it again
    // (plan §10.4). Not loaded before a window opens: a host that only processes audio never needs it.
    std::optional<juce::SharedResourcePointer<ui::Typography>> fonts;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};
} // namespace sideman
