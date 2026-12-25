#include "SidemanProcessor.h"

#include "SidemanEditor.h"
#include "ui/Strings.h"

#include <sideman/Product.h>

#include <algorithm>

namespace sideman
{
namespace
{
constexpr int parameterVersion = 1;
constexpr const char* stateType = "SidemanState";
constexpr const char* stateVersionProperty = "stateVersion";
constexpr const char* sessionProperty = "session";

bool isMonoOrStereo(const juce::AudioChannelSet& set)
{
    return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
}
} // namespace

SidemanProcessor::BusesProperties SidemanProcessor::buses()
{
    return BusesProperties()
        .withInput(strings::buses::input, juce::AudioChannelSet::stereo(), true)
        .withOutput(strings::buses::output, juce::AudioChannelSet::stereo(), true)
        .withInput(strings::buses::song, juce::AudioChannelSet::stereo(), true);
}

juce::AudioProcessorValueTreeState::ParameterLayout SidemanProcessor::parameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{takeGainId, parameterVersion}, strings::parameters::takeGain,
        juce::NormalisableRange<float>(-60.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel(strings::parameters::decibels)));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{songMonitorId, parameterVersion},
                                                          strings::parameters::songMonitor, true));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{playbackEnabledId, parameterVersion},
                                                          strings::parameters::playbackEnabled, true));
    return layout;
}

SidemanProcessor::SidemanProcessor()
    : juce::AudioProcessor(buses())
    , state(*this, nullptr, stateType, parameterLayout())
    , songMonitor(*state.getRawParameterValue(songMonitorId))
    , sidemanCore(SidemanCore::bundledEngineExecutable(), StorageLocations::resolve(processEnvironment()))
    , takeGain(*state.getRawParameterValue(takeGainId))
    , playbackEnabled(*state.getRawParameterValue(playbackEnabledId))
    , songSession(
          sidemanCore, reaperBridge, hostContext, takePlayer, songRecorder,
          []() -> std::optional<StorageLocations>
          {
              auto storage = StorageLocations::resolve(processEnvironment());
              return storage.ok() ? std::optional(storage.value()) : std::nullopt;
          }(),
          [this] { return hostSampleRate.load(); },
          [this]
          {
              const auto* bus = getBus(true, 1);
              return bus != nullptr && bus->isEnabled();
          },
          [this](const SessionState& saved) { setSession(saved); })
{
    sessionState.projectId = TakeStore::newId(); // a new project until a saved state names its own
    // CLAP in REAPER: REAPER's API through its host extension and the plugin's own host (ADR-055); the VST3 version
    // attaches in setIHostApplication. Constructed on the main thread, where CLAP allows get_extension.
    if (is_clap)
        reaperBridge.attachClapHost(getExtension("cockos.reaper_extension"), getClapHost());
    // REAPER names the track through its API once the instance is on it (UX_SPEC §6.6).
    juce::MessageManager::callAsync(
        [this, flag = alive]
        {
            if (flag->load())
                nameFromReaper();
        });
}

void SidemanProcessor::updateTrackProperties(const TrackProperties& properties)
{
    if (!properties.name)
        return;
    auto name = properties.name->toStdString();
    // The session lives on the message thread, where hosts usually report the name.
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        songSession.nameTrack(name);
        return;
    }
    juce::MessageManager::callAsync(
        [this, flag = alive, name = std::move(name)]
        {
            if (flag->load())
                songSession.nameTrack(name);
        });
}

void SidemanProcessor::nameFromReaper()
{
    if (!reaperBridge.attached() || !songSession.instrument().empty())
        return;
    const auto tracks = reaperBridge.tracks();
    if (!tracks.ok())
        return;
    if (const auto own = std::ranges::find_if(tracks.value(), &ReaperTrack::own); own != tracks.value().end())
        songSession.nameTrack(own->name);
}

SessionState SidemanProcessor::session() const
{
    const std::scoped_lock lock(sessionMutex);
    return sessionState;
}

void SidemanProcessor::setSession(SessionState newSession)
{
    const std::scoped_lock lock(sessionMutex);
    sessionState = std::move(newSession);
}

SidemanProcessor::~SidemanProcessor()
{
    alive->store(false);
}

const juce::String SidemanProcessor::getName() const
{
    return product::name;
}

void SidemanProcessor::prepareToPlay(double sampleRate, int /*maximumExpectedSamplesPerBlock*/)
{
    hostSampleRate.store(sampleRate);
}

void SidemanProcessor::releaseResources() {}

bool SidemanProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainInput = layouts.getMainInputChannelSet();
    const auto mainOutput = layouts.getMainOutputChannelSet();
    if (!isMonoOrStereo(mainOutput) || mainInput != mainOutput)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto song = layouts.getChannelSet(true, 1);
        if (!song.isDisabled() && !isMonoOrStereo(song))
            return false;
    }
    return true;
}

void SidemanProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midi*/)
{
    const juce::ScopedNoDenormals noDenormals;
    // The host's position for the message thread (plan §8.5): a copy into a lock-free buffer, also while rendering.
    HostPosition position;
    if (auto* head = getPlayHead())
    {
        if (const auto info = head->getPosition())
            position = hostPositionFrom(*info);
    }
    hostContext.publish(position);
    // Listen while playing records the Song input (the sidechain), when armed.
    songRecorder.process(getBusBuffer(buffer, true, 1), position);
    // The main input arrives in the output channels (processing is in place); it passes through unchanged while the
    // song monitor is on. The sidechain channels after them are read only by song capture.
    auto output = getBusBuffer(buffer, false, 0);
    if (songMonitor.load(std::memory_order_relaxed) < 0.5f)
        output.clear();
    // The active take plays with the song, following the host's position (also while rendering).
    if (playbackEnabled.load(std::memory_order_relaxed) >= 0.5f && position.seconds.has_value())
    {
        takePlayer.render(output, output.getNumChannels(), position.playing, *position.seconds,
                          juce::Decibels::decibelsToGain(takeGain.load(std::memory_order_relaxed), -60.0f));
    }
}

juce::AudioProcessorEditor* SidemanProcessor::createEditor()
{
    nameFromReaper();                        // REAPER may add the instance to its track after constructing it
    auto* editor = new SidemanEditor(*this); // NOLINT(cppcoreguidelines-owning-memory): the host takes ownership
    if (!fonts)
        fonts.emplace(); // the typeface the window has just loaded stays for the next window
    return editor;
}

void SidemanProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    // Saved with the project: its takes leave the cache, where cleaning up could remove them (plan §8.9). Hosts that
    // save from another thread keep them in the cache until a save on the message thread.
    if (juce::MessageManager::existsAndIsCurrentThread())
        songSession.keepTakes();
    auto tree = state.copyState();
    tree.setProperty(stateVersionProperty, stateVersion, nullptr);
    tree.setProperty(sessionProperty, juce::String(StateCodec::encode(session())), nullptr);
    if (const auto xml = tree.createXml())
        copyXmlToBinary(*xml, destination);
}

void SidemanProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(stateType))
        return; // not Sideman state: keep the current state
    const int version = xml->getIntAttribute(stateVersionProperty, 0);
    if (version < 1 || version > stateVersion)
        return; // unknown version (e.g. saved by a newer Sideman): keep the current state
    auto tree = juce::ValueTree::fromXml(*xml);
    const auto text = tree.getProperty(sessionProperty).toString().toStdString();
    tree.removeProperty(sessionProperty, nullptr);
    if (!text.empty())
    {
        auto decoded = StateCodec::decode(text);
        if (!decoded.ok() && decoded.error().code == "state_too_new")
            return; // saved by a newer Sideman: keep the current state
        if (decoded.ok())
        {
            setSession(std::move(decoded).value().state);
        }
        else
        {
            // Unreadable: keep a copy for the user and go on with what can be saved from it.
            if (const auto storage = StorageLocations::resolve(processEnvironment()); storage.ok())
                static_cast<void>(StateCodec::keepUnreadable(text, storage.value().appData));
            setSession(StateCodec::recover(text).state);
        }
    }
    state.replaceState(tree);
    // The session follows on the message thread (hosts usually call this there).
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        songSession.restore(session());
    }
    else
    {
        juce::MessageManager::callAsync(
            [this, flag = alive, restored = session()]
            {
                if (flag->load())
                    songSession.restore(restored);
            });
    }
}
} // namespace sideman

// Creates the plugin instance for the host (declared by JUCE's plugin client).
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new sideman::SidemanProcessor(); // NOLINT(cppcoreguidelines-owning-memory): the host takes ownership
}
