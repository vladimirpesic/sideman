#include "AudioUnitChecks.h"

// Built for macOS only; the guard keeps the file analysable by tools that run on the other OSes.
#if defined(__APPLE__)

#include <sideman/Product.h>

#include <AudioToolbox/AudioToolbox.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace sideman::testhost
{
namespace
{
constexpr AudioUnitElement mainBus = 0;
constexpr AudioUnitElement songBus = 1;
constexpr auto maximumFrames = static_cast<UInt32>(maximumBlockSize);
constexpr auto bytesPerSample = static_cast<UInt32>(sizeof(float));
constexpr int renderedBlocks = 600;

// The 32-bit code that an Audio Component description uses for a four-character identifier such as "B1st".
constexpr OSType fourCharCode(std::string_view code) noexcept
{
    OSType result = 0;
    for (const char character : code.substr(0, 4))
        result = (result << 8U) | static_cast<OSType>(static_cast<unsigned char>(character));
    return result;
}

// Non-interleaved 32-bit float at the test sample rate, the format AU hosts render with.
AudioStreamBasicDescription floatFormat(UInt32 channels) noexcept
{
    AudioStreamBasicDescription format{};
    format.mSampleRate = sampleRate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = static_cast<AudioFormatFlags>(kAudioFormatFlagsNativeFloatPacked)
                          | static_cast<AudioFormatFlags>(kAudioFormatFlagIsNonInterleaved);
    format.mBytesPerPacket = bytesPerSample;
    format.mFramesPerPacket = 1;
    format.mBytesPerFrame = bytesPerSample;
    format.mChannelsPerFrame = channels;
    format.mBitsPerChannel = 8 * bytesPerSample;
    return format;
}

template <typename Value>
bool setProperty(AudioUnit unit, AudioUnitPropertyID property, AudioUnitScope scope, AudioUnitElement element,
                 const Value& value) noexcept
{
    return AudioUnitSetProperty(unit, property, scope, element, &value, static_cast<UInt32>(sizeof(Value))) == noErr;
}

// The samples a render callback hands the AU for one input, one block at a time.
class InputSignal
{
public:
    InputSignal(UInt32 channels, std::uint32_t seed)
        : noise(seed)
        , samples(channels, std::vector<float>(maximumFrames))
    {
    }

    void nextBlock(UInt32 frames)
    {
        for (auto& channel : samples)
            for (UInt32 frame = 0; frame < frames; ++frame)
                channel[frame] = noise.next();
    }

    [[nodiscard]] const std::vector<float>& channel(UInt32 index) const { return samples[index]; }

    // Fills the AU's input buffers with the current block, or points them at it when the AU brings none.
    OSStatus provide(UInt32 frames, AudioBufferList& data)
    {
        if (frames > maximumFrames || data.mNumberBuffers != samples.size())
            return kAudio_ParamError;
        for (UInt32 index = 0; index < data.mNumberBuffers; ++index)
        {
            AudioBuffer& buffer = data.mBuffers[index];
            if (buffer.mData == nullptr)
                buffer.mData = samples[index].data();
            else
                std::memcpy(buffer.mData, samples[index].data(), frames * sizeof(float));
            buffer.mDataByteSize = frames * bytesPerSample;
        }
        return noErr;
    }

private:
    Noise noise;
    std::vector<std::vector<float>> samples;
};

OSStatus renderInput(void* refCon, AudioUnitRenderActionFlags* /*flags*/, const AudioTimeStamp* /*time*/,
                     UInt32 /*bus*/, UInt32 frames, AudioBufferList* data)
{
    if (refCon == nullptr || data == nullptr)
        return kAudio_ParamError;
    return static_cast<InputSignal*>(refCon)->provide(frames, *data);
}

// An AudioBufferList with one non-interleaved buffer per channel for AudioUnitRender, backed by this object.
class OutputBuffers
{
public:
    explicit OutputBuffers(UInt32 channels)
        : lists(listsFor(channels))
        , samples(channels, std::vector<float>(maximumFrames))
    {
    }

    AudioBufferList& prepare(UInt32 frames)
    {
        AudioBufferList& list = lists.front();
        list.mNumberBuffers = static_cast<UInt32>(samples.size());
        for (UInt32 index = 0; index < list.mNumberBuffers; ++index)
        {
            AudioBuffer& buffer = list.mBuffers[index];
            buffer.mNumberChannels = 1;
            buffer.mDataByteSize = frames * bytesPerSample;
            buffer.mData = samples[index].data();
        }
        return list;
    }

private:
    // AudioBufferList declares one AudioBuffer; the entries of the other channels follow it in the same memory.
    static std::size_t listsFor(UInt32 channels) noexcept
    {
        const std::size_t bytes = offsetof(AudioBufferList, mBuffers) + (channels * sizeof(AudioBuffer));
        return (bytes + sizeof(AudioBufferList) - 1) / sizeof(AudioBufferList);
    }

    std::vector<AudioBufferList> lists;
    std::vector<std::vector<float>> samples;
};

// The installed Sideman AU, opened the way AU hosts open it; closed at the end of the scope.
class AudioUnitInstance
{
public:
    AudioUnitInstance() noexcept
    {
        AudioComponentDescription description{};
        description.componentType = kAudioUnitType_Effect; // the AU main type in cmake/Product.cmake
        description.componentSubType = fourCharCode(product::pluginCode);
        description.componentManufacturer = fourCharCode(product::manufacturerCode);
        auto* const component = AudioComponentFindNext(nullptr, &description);
        if (component != nullptr && AudioComponentInstanceNew(component, &unit) != noErr)
            unit = nullptr;
    }

    ~AudioUnitInstance()
    {
        if (unit == nullptr)
            return;
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
    }

    AudioUnitInstance(const AudioUnitInstance&) = delete;
    AudioUnitInstance& operator=(const AudioUnitInstance&) = delete;
    AudioUnitInstance(AudioUnitInstance&&) = delete;
    AudioUnitInstance& operator=(AudioUnitInstance&&) = delete;

    [[nodiscard]] AudioUnit get() const noexcept { return unit; }

private:
    AudioComponentInstance unit = nullptr;
};

struct Scenario
{
    const char* what;
    UInt32 mainChannels;
    UInt32 songChannels;
    bool songConnected;
};

// Sets the AU up for `scenario` and renders noise through it. Returns an empty string when the AU accepts the set-up
// and its main output equals the main input sample for sample, otherwise what went wrong.
std::string run(const Scenario& scenario)
{
    // Declared before the AU, so they outlive the AU that holds pointers to them.
    InputSignal mainInput(scenario.mainChannels, 1);
    InputSignal songInput(scenario.songChannels, 2);
    OutputBuffers output(scenario.mainChannels);

    const AudioUnitInstance instance;
    auto* const unit = instance.get();
    if (unit == nullptr)
        return "the installed AU cannot be opened";

    if (!setProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, maximumFrames))
        return "the AU refuses the block size";
    if (!setProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, mainBus,
                     floatFormat(scenario.mainChannels))
        || !setProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, mainBus,
                        floatFormat(scenario.mainChannels)))
        return "the AU refuses the main format";
    if (!setProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, songBus,
                     floatFormat(scenario.songChannels)))
        return "the AU refuses the song format";

    if (!setProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, mainBus,
                     AURenderCallbackStruct{.inputProc = renderInput, .inputProcRefCon = &mainInput}))
        return "the AU refuses the main input";
    if (scenario.songConnected
        && !setProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, songBus,
                        AURenderCallbackStruct{.inputProc = renderInput, .inputProcRefCon = &songInput}))
        return "the AU refuses the song input";
    if (AudioUnitInitialize(unit) != noErr)
        return "the AU does not initialise";

    AudioTimeStamp timeStamp{};
    timeStamp.mFlags = kAudioTimeStampSampleTimeValid;
    for (int block = 0; block < renderedBlocks; ++block)
    {
        const auto frames = static_cast<UInt32>(blockSizes[static_cast<std::size_t>(block) % blockSizes.size()]);
        mainInput.nextBlock(frames);
        songInput.nextBlock(frames);
        AudioUnitRenderActionFlags flags = 0;
        AudioBufferList& list = output.prepare(frames);
        if (AudioUnitRender(unit, &flags, &timeStamp, mainBus, frames, &list) != noErr)
            return "rendering fails";
        for (UInt32 channel = 0; channel < scenario.mainChannels; ++channel)
        {
            const void* rendered = list.mBuffers[channel].mData;
            if (rendered == nullptr
                || std::memcmp(rendered, mainInput.channel(channel).data(), frames * sizeof(float)) != 0)
                return "the main output differs from the main input";
        }
        timeStamp.mSampleTime += static_cast<Float64>(frames);
    }
    return {};
}
} // namespace

void checkAudioUnitSongInput(Checks& checks)
{
    // An unconnected input keeps the format the host gave it; hosts set every input's format, connected or not.
    constexpr std::array<Scenario, 4> scenarios{{
        {.what = "AU: stereo part with a mono song", .mainChannels = 2, .songChannels = 1, .songConnected = true},
        {.what = "AU: stereo part with the song input unconnected",
         .mainChannels = 2,
         .songChannels = 2,
         .songConnected = false},
        {.what = "AU: mono part with a stereo song", .mainChannels = 1, .songChannels = 2, .songConnected = true},
        {.what = "AU: mono part with the song input unconnected",
         .mainChannels = 1,
         .songChannels = 2,
         .songConnected = false},
    }};
    for (const auto& scenario : scenarios)
    {
        const auto problem = run(scenario);
        std::string what = scenario.what;
        if (!problem.empty())
            what += ": " + problem;
        checks.expect(problem.empty(), what);
    }
}
} // namespace sideman::testhost

#endif
