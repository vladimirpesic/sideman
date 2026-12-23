#include "SidemanProcessor.h"

#include "SidemanEditor.h"
#include "ui/Strings.h"

#include <sideman/Product.h>

namespace sideman
{
namespace
{
constexpr int parameterVersion = 1;
constexpr const char* stateType = "SidemanState";
constexpr const char* stateVersionProperty = "stateVersion";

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
{
}

SidemanProcessor::~SidemanProcessor() = default;

const juce::String SidemanProcessor::getName() const
{
    return product::name;
}

void SidemanProcessor::prepareToPlay(double /*sampleRate*/, int /*maximumExpectedSamplesPerBlock*/) {}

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
    if (auto* head = getPlayHead())
    {
        if (const auto position = head->getPosition())
            hostContext.publish(hostPositionFrom(*position));
    }
    // The main input arrives in the output channels (processing is in place); it passes through unchanged while the
    // song monitor is on. The sidechain channels after them are read only by song capture.
    if (songMonitor.load(std::memory_order_relaxed) < 0.5f)
        getBusBuffer(buffer, false, 0).clear();
}

juce::AudioProcessorEditor* SidemanProcessor::createEditor()
{
    return new SidemanEditor(*this); // NOLINT(cppcoreguidelines-owning-memory): the host takes ownership
}

void SidemanProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto tree = state.copyState();
    tree.setProperty(stateVersionProperty, stateVersion, nullptr);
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
    state.replaceState(juce::ValueTree::fromXml(*xml));
}
} // namespace sideman

// Creates the plugin instance for the host (declared by JUCE's plugin client).
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new sideman::SidemanProcessor(); // NOLINT(cppcoreguidelines-owning-memory): the host takes ownership
}
