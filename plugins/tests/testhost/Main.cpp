// sideman-testhost: loads the built Sideman plugin the way a DAW does and checks it (plan §10.2, T5).
//
// Usage: sideman-testhost [--with-editor] <plugin>
//   <plugin>         Sideman.vst3; Sideman.clap (the file in its Sideman/ folder, or the bundle on macOS; hosted
//   through
//                    the CLAP C API, ClapChecks.h); or on macOS an installed Sideman.component (AU plugins must be
//                    registered, i.e. in ~/Library/Audio/Plug-Ins/Components or /Library/Audio/Plug-Ins/Components)
//   --with-editor    also opens the plugin window, which must start the engine embedded in the bundle (needs a display;
//                    the per-user storage folders are moved to a temporary folder for the run)
// Exit status: 0 when every check passes, 1 when a check fails, 2 when the plugin cannot be loaded.

#include "Checks.h"
#include "ClapChecks.h"
#include "EngineChecks.h"
#include "common/EngineLauncher.h"

#include "TestStorage.h"

#if defined(__APPLE__)
#include "AudioUnitChecks.h"
#endif

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <sideman/Product.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>

namespace
{
using sideman::testhost::blockSizes;
using sideman::testhost::Checks;
using sideman::testhost::maximumBlockSize;
using sideman::testhost::Noise;
using sideman::testhost::sampleRate;

using BusesLayout = juce::AudioProcessor::BusesLayout;

BusesLayout layout(const juce::AudioChannelSet& mainInput, const juce::AudioChannelSet& mainOutput,
                   const juce::AudioChannelSet& song)
{
    BusesLayout result;
    result.inputBuses.add(mainInput);
    result.inputBuses.add(song);
    result.outputBuses.add(mainOutput);
    return result;
}

juce::AudioProcessorParameter* findParameter(juce::AudioPluginInstance& plugin, const juce::String& name)
{
    for (auto* parameter : plugin.getParameters())
        if (parameter->getName(64) == name)
            return parameter;
    return nullptr;
}

std::unique_ptr<juce::AudioPluginInstance> load(juce::AudioPluginFormatManager& formats,
                                                const juce::PluginDescription& description)
{
    juce::String error;
    auto instance = formats.createPluginInstance(description, sampleRate, maximumBlockSize, error);
    if (instance == nullptr)
        std::cout << "FAIL cannot instantiate the plugin: " << error << '\n';
    return instance;
}

// Audio Unit version 2 has no disabled buses, and JUCE's AU hosting applies the AU's in/out channel pairs to every
// bus, so an AU is asked through JUCE only for layouts that AU hosts can express that way; the AU's song input is
// checked through the Audio Unit API (AudioUnitChecks.h).
void checkLayouts(juce::AudioPluginInstance& plugin, bool audioUnit, Checks& checks)
{
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto disabled = juce::AudioChannelSet::disabled();

    checks.expect(plugin.getBusCount(true) == 2 && plugin.getBusCount(false) == 1,
                  "two input buses (main, song) and one output bus");
    checks.expect(plugin.getBus(true, 1) != nullptr && plugin.getBus(true, 1)->getName() == "Song",
                  "the second input bus is the sidechain \"Song\"");
    checks.expect(plugin.checkBusesLayoutSupported(layout(stereo, stereo, stereo)), "stereo with stereo song");
    checks.expect(plugin.checkBusesLayoutSupported(layout(mono, mono, mono)), "mono with mono song");
    if (!audioUnit)
    {
        checks.expect(plugin.checkBusesLayoutSupported(layout(stereo, stereo, mono)), "stereo with mono song");
        checks.expect(plugin.checkBusesLayoutSupported(layout(stereo, stereo, disabled)), "stereo without song");
    }
    checks.expect(!plugin.checkBusesLayoutSupported(layout(mono, stereo, stereo)), "mono in, stereo out rejected");
    checks.expect(!plugin.checkBusesLayoutSupported(
                      layout(juce::AudioChannelSet::create5point1(), juce::AudioChannelSet::create5point1(), stereo)),
                  "5.1 rejected");
    checks.expect(plugin.getLatencySamples() == 0, "latency is 0 (plan F-07)");
    checks.expect(plugin.getTailLengthSeconds() == 0.0, "tail is 0");
}

// Processes noise in blocks of varying size; returns true when the main output equals the main input sample for
// sample (bit-exact), or is silent when `expectSilence` is set.
bool processNoise(juce::AudioPluginInstance& plugin, bool expectSilence)
{
    Noise mainNoise(1);
    Noise songNoise(2);
    const int mainChannels = plugin.getMainBusNumInputChannels();
    const int totalChannels = std::max(plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels());
    juce::AudioBuffer<float> buffer(totalChannels, maximumBlockSize);
    juce::AudioBuffer<float> expected(mainChannels, maximumBlockSize);
    juce::MidiBuffer midi;

    for (int block = 0; block < 600; ++block)
    {
        const int samples = blockSizes[static_cast<std::size_t>(block) % blockSizes.size()];
        buffer.setSize(totalChannels, samples, false, false, true);
        for (int channel = 0; channel < totalChannels; ++channel)
            for (int sample = 0; sample < samples; ++sample)
                buffer.setSample(channel, sample, channel < mainChannels ? mainNoise.next() : songNoise.next());
        expected.makeCopyOf(buffer, true);
        expected.setSize(mainChannels, samples, true, false, true);

        plugin.processBlock(buffer, midi);

        for (int channel = 0; channel < mainChannels; ++channel)
        {
            const auto* output = buffer.getReadPointer(channel);
            if (expectSilence)
            {
                for (int sample = 0; sample < samples; ++sample)
                    if (output[sample] != 0.0f)
                        return false;
            }
            else if (std::memcmp(output, expected.getReadPointer(channel),
                                 static_cast<std::size_t>(samples) * sizeof(float))
                     != 0)
            {
                return false;
            }
        }
    }
    return true;
}

void checkPassThrough(juce::AudioPluginInstance& plugin, bool audioUnit, Checks& checks)
{
    const auto stereo = juce::AudioChannelSet::stereo();
    checks.expect(plugin.setBusesLayout(layout(stereo, stereo, stereo)), "set stereo layout with stereo song");
    plugin.prepareToPlay(sampleRate, maximumBlockSize);
    checks.expect(processNoise(plugin, false), "main input passes through bit-exact with the song monitor on");

    auto* songMonitor = findParameter(plugin, "Song monitor");
    checks.expect(songMonitor != nullptr, "parameter \"Song monitor\" exists");
    checks.expect(findParameter(plugin, "Take gain") != nullptr, "parameter \"Take gain\" exists");
    checks.expect(findParameter(plugin, "Take playback") != nullptr, "parameter \"Take playback\" exists");
    if (songMonitor != nullptr)
    {
        songMonitor->setValueNotifyingHost(0.0f);
        checks.expect(processNoise(plugin, true), "output is silent with the song monitor off");
        songMonitor->setValueNotifyingHost(1.0f);
        checks.expect(processNoise(plugin, false), "pass-through resumes with the song monitor on");
    }
    plugin.releaseResources();

    // An AU cannot disable its song input (see checkLayouts).
    const auto mono = juce::AudioChannelSet::mono();
    checks.expect(plugin.setBusesLayout(layout(mono, mono, audioUnit ? mono : juce::AudioChannelSet::disabled())),
                  audioUnit ? "set mono layout with mono song" : "set mono layout without song");
    plugin.prepareToPlay(sampleRate, maximumBlockSize);
    checks.expect(processNoise(plugin, false), "mono input passes through bit-exact");
    plugin.releaseResources();
}

void checkState(juce::AudioPluginFormatManager& formats, const juce::PluginDescription& description,
                juce::AudioPluginInstance& plugin, Checks& checks)
{
    auto* songMonitor = findParameter(plugin, "Song monitor");
    if (songMonitor == nullptr)
        return;
    songMonitor->setValueNotifyingHost(0.0f);
    juce::MemoryBlock saved;
    plugin.getStateInformation(saved);
    checks.expect(saved.getSize() > 0, "state is saved");

    const auto restored = load(formats, description);
    if (restored == nullptr)
    {
        checks.expect(false, "second instance for state restore");
        return;
    }
    restored->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    auto* restoredMonitor = findParameter(*restored, "Song monitor");
    checks.expect(restoredMonitor != nullptr && restoredMonitor->getValue() < 0.5f, "state restores parameter values");

    const std::array<char, 16> garbage{'n', 'o', 't', ' ', 's', 't', 'a', 't', 'e'};
    restored->setStateInformation(garbage.data(), static_cast<int>(garbage.size()));
    checks.expect(restoredMonitor != nullptr && restoredMonitor->getValue() < 0.5f,
                  "unreadable state is ignored and keeps the current values");
    songMonitor->setValueNotifyingHost(1.0f);
}

// Opening the editor must start the engine from the plugin's own bundle (plan §8.3, §9.5).
void checkEditorStartsEngine(juce::AudioPluginInstance& plugin, const juce::File& bundle,
                             const sideman::StorageLocations& storage, Checks& checks)
{
    const auto engine = bundle.getChildFile("Contents/Resources/engine")
                            .getChildFile(sideman::product::enginePlatformFolder)
                            .getChildFile(sideman::product::engineExecutableName);
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    const sideman::testhost::EditorControl control{
        .open =
            [&]
        {
            editor.reset(plugin.createEditorAndMakeActive());
            return editor != nullptr;
        },
        .close = [&] { editor.reset(); }, // the editor's destructor tells the plugin it is gone
        .wait = [](std::chrono::milliseconds time)
        { juce::MessageManager::getInstance()->runDispatchLoopUntil(static_cast<int>(time.count())); }};
    sideman::testhost::checkEditorStartsEngine(engine, storage, control, checks);
}

int runChecks(const juce::ArgumentList& arguments)
{
    const bool withEditor = arguments.containsOption("--with-editor");
    if (arguments.size() != (withEditor ? 2 : 1) || arguments[arguments.size() - 1].isOption())
    {
        std::cerr << "Usage: sideman-testhost [--with-editor] <plugin>\n";
        return 2;
    }
    // Set before the plugin loads, so that the plugin and the engine it starts use only temporary storage.
    std::optional<sideman::test::ScopedTestStorage> storage;
    if (withEditor)
        storage.emplace();

    const juce::ScopedJuceInitialiser_GUI juce;
    const auto pluginPath = arguments[arguments.size() - 1].resolveAsFile();
    if (pluginPath.hasFileExtension(".clap"))
        return sideman::testhost::runClapChecks(pluginPath, storage.has_value() ? &storage->locations() : nullptr);

    juce::AudioPluginFormatManager formats;
    formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
#if defined(__APPLE__)
    formats.addFormat(std::make_unique<juce::AudioUnitPluginFormat>());
#endif

    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* format : formats.getFormats())
        format->findAllTypesForFile(found, pluginPath.getFullPathName());
    if (found.isEmpty())
    {
        std::cout << "FAIL no plugin found in " << pluginPath.getFullPathName() << '\n';
        return 2;
    }
    const auto description = *found.getFirst();
    std::cout << "Loaded " << description.name << " " << description.version << " by " << description.manufacturerName
              << " (" << description.pluginFormatName << ")\n";

    const auto plugin = load(formats, description);
    if (plugin == nullptr)
        return 2;

    Checks checks;
    checks.expect(description.name == "Sideman" && description.manufacturerName == "bass1st",
                  "product and vendor names");
    checks.expect(!description.isInstrument, "audio effect, not an instrument");
    const bool audioUnit = description.pluginFormatName == "AudioUnit";
    checkLayouts(*plugin, audioUnit, checks);
#if defined(__APPLE__)
    if (audioUnit)
        sideman::testhost::checkAudioUnitSongInput(checks);
#endif
    checkPassThrough(*plugin, audioUnit, checks);
    checkState(formats, description, *plugin, checks);
    if (storage.has_value())
        checkEditorStartsEngine(*plugin, pluginPath, storage->locations(), checks);
    return checks.passed() ? 0 : 1;
}
} // namespace

int main(int argc, char* argv[])
{
    try
    {
        return runChecks(juce::ArgumentList(argc, argv));
    }
    catch (const std::exception& error)
    {
        std::cout << "FAIL unexpected error: " << error.what() << '\n';
        return 2;
    }
}
