#include "ClapChecks.h"

#include "Checks.h"
#include "ClapHost.h"
#include "EngineChecks.h"

#include <sideman/Product.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sideman::testhost
{
namespace
{
constexpr std::uint32_t channels = 2; // the wrapper's ports are stereo
constexpr int processedBlocks = 600;

#if defined(_WIN32)
constexpr const char* windowApi = std::data(CLAP_WINDOW_API_WIN32);
#elif defined(__APPLE__)
constexpr const char* windowApi = std::data(CLAP_WINDOW_API_COCOA);
#else
constexpr const char* windowApi = std::data(CLAP_WINDOW_API_X11);
#endif

std::string_view text(const char* value)
{
    return value == nullptr ? std::string_view{} : std::string_view(value);
}

// The name of a CLAP info struct: a fixed-size character array that may fill its whole size.
template <typename Info>
std::string_view nameOf(const Info& info)
{
    const auto* begin = std::begin(info.name);
    return {begin, std::find(begin, std::end(info.name), '\0')};
}

bool hasFeature(const clap_plugin_descriptor& descriptor, std::string_view feature)
{
    for (const char* const* entry = descriptor.features; entry != nullptr && *entry != nullptr; ++entry)
        if (feature == *entry)
            return true;
    return false;
}

// Where the CLAP package keeps the engine (plan §9.5): a macOS bundle in Contents/Resources, a single-file CLAP on
// Windows and Linux in Resources beside the file.
juce::File engineInClapPackage(const juce::File& clap)
{
    const auto resourcesParent = clap.isDirectory() ? clap.getChildFile("Contents") : clap.getParentDirectory();
    return resourcesParent.getChildFile("Resources")
        .getChildFile("engine")
        .getChildFile(product::enginePlatformFolder)
        .getChildFile(product::engineExecutableName);
}

std::optional<clap_audio_port_info> portInfo(const ClapInstance& instance, std::uint32_t index, bool input)
{
    const auto* ports = instance.extension<clap_plugin_audio_ports>(std::data(CLAP_EXT_AUDIO_PORTS));
    clap_audio_port_info info{};
    if (ports == nullptr || !ports->get(instance.plugin(), index, input, &info))
        return std::nullopt;
    return info;
}

std::optional<clap_param_info> findParameter(const ClapInstance& instance, std::string_view name)
{
    const auto* parameters = instance.extension<clap_plugin_params>(std::data(CLAP_EXT_PARAMS));
    if (parameters == nullptr)
        return std::nullopt;
    const auto count = parameters->count(instance.plugin());
    for (std::uint32_t index = 0; index < count; ++index)
    {
        clap_param_info info{};
        if (parameters->get_info(instance.plugin(), index, &info) && nameOf(info) == name)
            return info;
    }
    return std::nullopt;
}

void checkDescriptor(const clap_plugin_descriptor& descriptor, Checks& checks)
{
    checks.expect(text(descriptor.id) == product::bundleId, "the CLAP ID is the bundle ID");
    checks.expect(text(descriptor.name) == product::name && text(descriptor.vendor) == product::company,
                  "product and vendor names");
    checks.expect(hasFeature(descriptor, std::data(CLAP_PLUGIN_FEATURE_AUDIO_EFFECT))
                      && !hasFeature(descriptor, std::data(CLAP_PLUGIN_FEATURE_INSTRUMENT)),
                  "audio effect, not an instrument");
    checks.expect(hasFeature(descriptor, std::data(CLAP_PLUGIN_FEATURE_STEREO))
                      && hasFeature(descriptor, std::data(CLAP_PLUGIN_FEATURE_MONO)),
                  "features stereo and mono");
}

void checkPorts(const ClapInstance& instance, Checks& checks)
{
    const auto* ports = instance.extension<clap_plugin_audio_ports>(std::data(CLAP_EXT_AUDIO_PORTS));
    checks.expect(ports != nullptr && ports->count(instance.plugin(), true) == 2
                      && ports->count(instance.plugin(), false) == 1,
                  "two input ports (main, song) and one output port");
    const auto mainInput = portInfo(instance, 0, true);
    const auto song = portInfo(instance, 1, true);
    const auto mainOutput = portInfo(instance, 0, false);
    checks.expect(mainInput.has_value() && mainOutput.has_value() && (mainInput->flags & CLAP_AUDIO_PORT_IS_MAIN) != 0
                      && (mainOutput->flags & CLAP_AUDIO_PORT_IS_MAIN) != 0 && mainInput->channel_count == channels
                      && mainOutput->channel_count == channels && mainInput->in_place_pair == mainOutput->id,
                  "the main input and output are a stereo in-place pair");
    checks.expect(song.has_value() && nameOf(*song) == "Song" && (song->flags & CLAP_AUDIO_PORT_IS_MAIN) == 0
                      && song->channel_count == channels,
                  "the second input port is the sidechain \"Song\"");
}

// clap_ostream and clap_istream over bytes in memory.
class StateBuffer
{
public:
    StateBuffer() = default;

    explicit StateBuffer(std::string_view content)
        : bytes(content.begin(), content.end())
    {
    }

    ~StateBuffer() = default;

    // The streams refer to this object.
    StateBuffer(const StateBuffer&) = delete;
    StateBuffer& operator=(const StateBuffer&) = delete;
    StateBuffer(StateBuffer&&) = delete;
    StateBuffer& operator=(StateBuffer&&) = delete;

    [[nodiscard]] const clap_ostream* output() const noexcept { return &outputStream; }

    [[nodiscard]] const clap_istream* input() noexcept
    {
        readPosition = 0;
        return &inputStream;
    }

    [[nodiscard]] std::size_t size() const noexcept { return bytes.size(); }

private:
    static std::int64_t write(const clap_ostream* stream, const void* buffer, std::uint64_t size)
    {
        auto& self = *static_cast<StateBuffer*>(stream->ctx);
        const auto* begin = static_cast<const std::uint8_t*>(buffer);
        self.bytes.insert(self.bytes.end(), begin, begin + size);
        return static_cast<std::int64_t>(size);
    }

    static std::int64_t read(const clap_istream* stream, void* buffer, std::uint64_t size)
    {
        auto& self = *static_cast<StateBuffer*>(stream->ctx);
        const std::size_t count = std::min<std::uint64_t>(size, self.bytes.size() - self.readPosition);
        std::memcpy(buffer, self.bytes.data() + self.readPosition, count);
        self.readPosition += count;
        return static_cast<std::int64_t>(count);
    }

    std::vector<std::uint8_t> bytes;
    std::size_t readPosition = 0;
    clap_ostream outputStream{.ctx = this, .write = write};
    clap_istream inputStream{.ctx = this, .read = read};
};

// The audio buffers of one process() call: noise on the main and song inputs, the main output written by the plugin.
class NoiseBuffers
{
public:
    NoiseBuffers()
    {
        for (auto& channel : inputSamples)
            channel.resize(static_cast<std::size_t>(maximumBlockSize));
        for (auto& channel : outputSamples)
            channel.resize(static_cast<std::size_t>(maximumBlockSize));
        mainInput = {inputSamples[0].data(), inputSamples[1].data()};
        songInput = {inputSamples[2].data(), inputSamples[3].data()};
        mainOutput = {outputSamples[0].data(), outputSamples[1].data()};
        inputs[0] = buffer(mainInput.data());
        inputs[1] = buffer(songInput.data());
        output = buffer(mainOutput.data());
    }

    ~NoiseBuffers() = default;

    // The process structure refers to this object.
    NoiseBuffers(const NoiseBuffers&) = delete;
    NoiseBuffers& operator=(const NoiseBuffers&) = delete;
    NoiseBuffers(NoiseBuffers&&) = delete;
    NoiseBuffers& operator=(NoiseBuffers&&) = delete;

    // Fills the inputs with the next `frames` samples of noise and describes them to the plugin.
    clap_process& next(std::uint32_t frames, const clap_input_events* events)
    {
        for (std::size_t channel = 0; channel < inputSamples.size(); ++channel)
            for (std::uint32_t frame = 0; frame < frames; ++frame)
                inputSamples[channel][frame] = channel < channels ? mainNoise.next() : songNoise.next();
        process.steady_time = position;
        process.frames_count = frames;
        process.transport = nullptr;
        process.audio_inputs = inputs.data();
        process.audio_outputs = &output;
        process.audio_inputs_count = static_cast<std::uint32_t>(inputs.size());
        process.audio_outputs_count = 1;
        process.in_events = events;
        process.out_events = ignoredOutputEvents();
        position += frames;
        return process;
    }

    // True when the main output equals the main input of the last block, sample for sample (or is silent).
    [[nodiscard]] bool outputMatches(std::uint32_t frames, bool expectSilence) const
    {
        for (std::uint32_t channel = 0; channel < channels; ++channel)
        {
            const auto* rendered = outputSamples[channel].data();
            if (expectSilence)
            {
                if (std::any_of(rendered, rendered + frames, [](float sample) { return sample != 0.0f; }))
                    return false;
            }
            else if (std::memcmp(rendered, inputSamples[channel].data(), frames * sizeof(float)) != 0)
            {
                return false;
            }
        }
        return true;
    }

private:
    static clap_audio_buffer buffer(float** data) noexcept
    {
        return clap_audio_buffer{
            .data32 = data, .data64 = nullptr, .channel_count = channels, .latency = 0, .constant_mask = 0};
    }

    Noise mainNoise{1};
    Noise songNoise{2};
    std::array<std::vector<float>, 4> inputSamples;
    std::array<std::vector<float>, 2> outputSamples;
    std::array<float*, 2> mainInput{};
    std::array<float*, 2> songInput{};
    std::array<float*, 2> mainOutput{};
    std::array<clap_audio_buffer, 2> inputs{};
    clap_audio_buffer output{};
    clap_process process{};
    std::int64_t position = 0;
};

// Processes noise through the active plugin on an audio thread, in blocks of varying size, with `changes` delivered in
// the first block. True when the main output equals the main input sample for sample in every block (bit-exact), or
// is silent when `expectSilence` is set.
bool processNoise(ClapInstance& instance, const ParameterChanges& changes, bool expectSilence)
{
    bool matches = true;
    instance.runOnAudioThread(
        [&]
        {
            const auto* plugin = instance.plugin();
            if (!plugin->start_processing(plugin))
            {
                matches = false;
                return;
            }
            const ParameterChanges none;
            NoiseBuffers buffers;
            for (int block = 0; block < processedBlocks && matches; ++block)
            {
                const auto frames =
                    static_cast<std::uint32_t>(blockSizes[static_cast<std::size_t>(block) % blockSizes.size()]);
                auto& process = buffers.next(frames, block == 0 ? changes.events() : none.events());
                matches = plugin->process(plugin, &process) != CLAP_PROCESS_ERROR
                          && buffers.outputMatches(frames, expectSilence);
            }
            plugin->stop_processing(plugin);
        });
    return matches;
}

void checkProcessing(ClapInstance& instance, Checks& checks)
{
    const auto* plugin = instance.plugin();
    const bool active = plugin->activate(plugin, sampleRate, 1, static_cast<std::uint32_t>(maximumBlockSize));
    checks.expect(active, "activates at 48 kHz for blocks of up to 512 samples");
    if (!active)
        return;

    const auto* latency = instance.extension<clap_plugin_latency>(std::data(CLAP_EXT_LATENCY));
    checks.expect(latency != nullptr && latency->get(plugin) == 0, "latency is 0 (plan F-07)");
    const auto* tail = instance.extension<clap_plugin_tail>(std::data(CLAP_EXT_TAIL));
    checks.expect(tail != nullptr && tail->get(plugin) == 0, "tail is 0");

    const ParameterChanges none;
    checks.expect(processNoise(instance, none, false), "main input passes through bit-exact with the song monitor on");

    const auto songMonitor = findParameter(instance, "Song monitor");
    checks.expect(songMonitor.has_value(), "parameter \"Song monitor\" exists");
    checks.expect(findParameter(instance, "Take gain").has_value(), "parameter \"Take gain\" exists");
    checks.expect(findParameter(instance, "Take playback").has_value(), "parameter \"Take playback\" exists");
    if (songMonitor.has_value())
    {
        ParameterChanges off;
        off.add(*songMonitor, songMonitor->min_value);
        checks.expect(processNoise(instance, off, true), "output is silent with the song monitor off");
        ParameterChanges on;
        on.add(*songMonitor, songMonitor->max_value);
        checks.expect(processNoise(instance, on, false), "pass-through resumes with the song monitor on");
    }
    plugin->deactivate(plugin);
}

// The song monitor's value in `instance`, or std::nullopt when it cannot be read.
std::optional<double> songMonitorValue(const ClapInstance& instance, const clap_param_info& songMonitor)
{
    const auto* parameters = instance.extension<clap_plugin_params>(std::data(CLAP_EXT_PARAMS));
    double value = 0.0;
    if (parameters == nullptr || !parameters->get_value(instance.plugin(), songMonitor.id, &value))
        return std::nullopt;
    return value;
}

// While the plugin is not processing, parameter changes reach it through a flush on the main thread.
void setParameter(const ClapInstance& instance, const clap_param_info& parameter, double value)
{
    if (const auto* parameters = instance.extension<clap_plugin_params>(std::data(CLAP_EXT_PARAMS));
        parameters != nullptr)
    {
        ParameterChanges change;
        change.add(parameter, value);
        parameters->flush(instance.plugin(), change.events(), ignoredOutputEvents());
    }
}

void checkState(const clap_plugin_factory& factory, const ClapInstance& instance, Checks& checks)
{
    const auto songMonitor = findParameter(instance, "Song monitor");
    const auto* state = instance.extension<clap_plugin_state>(std::data(CLAP_EXT_STATE));
    checks.expect(state != nullptr, "the plugin saves and loads state");
    if (!songMonitor.has_value() || state == nullptr)
        return;
    const double off = songMonitor->min_value;
    const double on = songMonitor->max_value;

    setParameter(instance, *songMonitor, off);
    StateBuffer saved;
    checks.expect(state->save(instance.plugin(), saved.output()) && saved.size() > 0, "state is saved");

    const ClapInstance restored(factory, product::bundleId);
    const auto* restoredState = restored.extension<clap_plugin_state>(std::data(CLAP_EXT_STATE));
    if (restored.plugin() == nullptr || restoredState == nullptr)
    {
        checks.expect(false, "second instance for state restore");
        return;
    }
    checks.expect(restoredState->load(restored.plugin(), saved.input()), "state loads in a second instance");
    checks.expect(songMonitorValue(restored, *songMonitor) == off, "state restores parameter values");

    StateBuffer garbage("not state");
    restoredState->load(restored.plugin(), garbage.input()); // JUCE cannot reject it (ADR-029); the values must stay
    checks.expect(songMonitorValue(restored, *songMonitor) == off,
                  "unreadable state is ignored and keeps the current values");
    setParameter(instance, *songMonitor, on);
}

void checkEditor(ClapInstance& instance, const juce::File& clap, const StorageLocations& storage, Checks& checks)
{
    const auto* gui = instance.extension<clap_plugin_gui>(std::data(CLAP_EXT_GUI));
    const auto* plugin = instance.plugin();
    bool created = false;
    const EditorControl control{.open =
                                    [&]
                                {
                                    created = gui != nullptr && gui->is_api_supported(plugin, windowApi, false)
                                              && gui->create(plugin, windowApi, false);
                                    return created;
                                },
                                .close =
                                    [&]
                                {
                                    if (created)
                                        gui->destroy(plugin); // destroys the editor, which tells the plugin it is gone
                                    created = false;
                                },
                                .wait = [&](std::chrono::milliseconds time) { instance.pump(time); }};
    checkEditorStartsEngine(engineInClapPackage(clap), storage, control, checks);
}
} // namespace

int runClapChecks(const juce::File& clap, const StorageLocations* storage)
{
    ClapLibrary library;
    if (const auto error = library.load(clap); !error.empty())
    {
        std::cout << "FAIL " << error << '\n';
        return 2;
    }
    const auto& factory = *library.factory();
    const auto* descriptor =
        factory.get_plugin_count(&factory) == 1 ? factory.get_plugin_descriptor(&factory, 0) : nullptr;
    if (descriptor == nullptr)
    {
        std::cout << "FAIL the library must describe exactly one plugin\n";
        return 2;
    }
    std::cout << "Loaded " << text(descriptor->name) << " " << text(descriptor->version) << " by "
              << text(descriptor->vendor) << " (CLAP)\n";

    ClapInstance instance(factory, descriptor->id);
    if (instance.plugin() == nullptr)
    {
        std::cout << "FAIL cannot instantiate the plugin\n";
        return 2;
    }

    Checks checks;
    checkDescriptor(*descriptor, checks);
    checkPorts(instance, checks);
    checkProcessing(instance, checks);
    checkState(factory, instance, checks);
    if (storage != nullptr)
        checkEditor(instance, clap, *storage, checks);
    return checks.passed() ? 0 : 1;
}
} // namespace sideman::testhost
