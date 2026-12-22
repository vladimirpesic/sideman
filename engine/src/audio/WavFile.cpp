#include "audio/WavFile.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <limits>
#include <optional>
#include <string>

namespace sideman::engine
{
namespace
{
constexpr std::uint16_t formatPcm = 0x0001;
constexpr std::uint16_t formatFloat = 0x0003;
constexpr std::uint16_t formatExtensible = 0xFFFE;
constexpr int maxChannels = 8;
constexpr int minSampleRate = 8'000;
constexpr int maxSampleRate = 384'000;

Error invalid(const std::string& why)
{
    return makeError("invalid_audio", "The file is not a valid WAV file: " + why + ".");
}

Error unsupported(const std::string& what)
{
    return makeError("unsupported_audio", "This WAV encoding is not supported: " + what + ".");
}

// Little-endian reads that never go past `bytes`.
class Reader
{
public:
    explicit Reader(std::span<const std::byte> data)
        : bytes(data)
    {
    }

    [[nodiscard]] std::size_t size() const noexcept { return bytes.size(); }

    [[nodiscard]] std::optional<std::uint32_t> u32(std::size_t at) const noexcept
    {
        if (at > bytes.size() || bytes.size() - at < 4)
            return std::nullopt;
        return std::to_integer<std::uint32_t>(bytes[at]) | (std::to_integer<std::uint32_t>(bytes[at + 1]) << 8U)
               | (std::to_integer<std::uint32_t>(bytes[at + 2]) << 16U)
               | (std::to_integer<std::uint32_t>(bytes[at + 3]) << 24U);
    }

    [[nodiscard]] std::optional<std::uint16_t> u16(std::size_t at) const noexcept
    {
        if (at > bytes.size() || bytes.size() - at < 2)
            return std::nullopt;
        return static_cast<std::uint16_t>(std::to_integer<std::uint16_t>(bytes[at])
                                          | (std::to_integer<std::uint16_t>(bytes[at + 1]) << 8U));
    }

    [[nodiscard]] bool tagAt(std::size_t at, const char* tag) const noexcept
    {
        if (at > bytes.size() || bytes.size() - at < 4)
            return false;
        for (std::size_t i = 0; i < 4; ++i)
        {
            if (std::to_integer<char>(bytes[at + i]) != tag[i])
                return false;
        }
        return true;
    }

    [[nodiscard]] std::span<const std::byte> slice(std::size_t at, std::size_t length) const noexcept
    {
        return bytes.subspan(at, length);
    }

private:
    std::span<const std::byte> bytes;
};

struct Format
{
    std::uint16_t encoding = 0; // formatPcm or formatFloat after resolving WAVE_FORMAT_EXTENSIBLE
    int channels = 0;
    int sampleRate = 0;
    int bitsPerSample = 0;
    int blockAlign = 0;
};

// The KSDATAFORMAT_SUBTYPE GUIDs differ only in their first two bytes, the format tag.
constexpr std::array<std::uint8_t, 14> guidTail{0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80,
                                                0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};

Result<Format> parseFormat(const Reader& reader, std::size_t at, std::size_t length)
{
    if (length < 16)
        return invalid("its format chunk is too short");
    Format format;
    // The chunk lies inside the file and is at least 16 bytes long, so these reads succeed.
    format.encoding = reader.u16(at).value_or(0);
    format.channels = reader.u16(at + 2).value_or(0);
    format.sampleRate = static_cast<int>(std::min<std::uint32_t>(reader.u32(at + 4).value_or(0), 0x7FFFFFFFU));
    format.blockAlign = reader.u16(at + 12).value_or(0);
    format.bitsPerSample = reader.u16(at + 14).value_or(0);
    if (format.encoding == formatExtensible)
    {
        if (length < 40)
            return invalid("its extensible format chunk is too short");
        const auto tag = reader.u16(at + 24).value_or(0);
        const auto tail = reader.slice(at + 26, guidTail.size());
        for (std::size_t i = 0; i < guidTail.size(); ++i)
        {
            if (std::to_integer<std::uint8_t>(tail[i]) != guidTail[i])
                return unsupported("an extensible format other than PCM or float");
        }
        format.encoding = tag;
    }
    if (format.encoding != formatPcm && format.encoding != formatFloat)
        return unsupported("format tag " + std::to_string(format.encoding));
    if (format.channels < 1 || format.channels > maxChannels)
        return unsupported(std::to_string(format.channels) + " channels");
    if (format.sampleRate < minSampleRate || format.sampleRate > maxSampleRate)
        return unsupported("a sample rate of " + std::to_string(format.sampleRate) + " Hz");
    const bool pcmBits = format.encoding == formatPcm
                         && (format.bitsPerSample == 16 || format.bitsPerSample == 24 || format.bitsPerSample == 32);
    const bool floatBits = format.encoding == formatFloat && (format.bitsPerSample == 32 || format.bitsPerSample == 64);
    if (!pcmBits && !floatBits)
        return unsupported(std::to_string(format.bitsPerSample) + "-bit samples");
    if (format.blockAlign != format.channels * (format.bitsPerSample / 8))
        return invalid("its block alignment does not match its channels and sample size");
    return format;
}

float sampleAt(std::span<const std::byte> data, std::size_t offset, const Format& format)
{
    const auto byteAt = [&](std::size_t i)
    {
        return std::to_integer<std::uint32_t>(data[offset + i]);
    };
    switch (format.bitsPerSample)
    {
    case 16:
    {
        const auto value = static_cast<std::int16_t>(byteAt(0) | (byteAt(1) << 8U));
        return static_cast<float>(value) / 32768.0F;
    }
    case 24:
    {
        auto value = static_cast<std::int32_t>((byteAt(0) << 8U) | (byteAt(1) << 16U) | (byteAt(2) << 24U));
        value >>= 8; // arithmetic shift keeps the sign
        return static_cast<float>(value) / 8388608.0F;
    }
    case 32:
    {
        const auto bits = byteAt(0) | (byteAt(1) << 8U) | (byteAt(2) << 16U) | (byteAt(3) << 24U);
        if (format.encoding == formatFloat)
            return std::bit_cast<float>(bits);
        return static_cast<float>(static_cast<double>(static_cast<std::int32_t>(bits)) / 2147483648.0);
    }
    default:
    {
        std::uint64_t bits = 0;
        for (std::size_t i = 0; i < 8; ++i)
            bits |= static_cast<std::uint64_t>(byteAt(i)) << (8U * i);
        return static_cast<float>(std::bit_cast<double>(bits));
    }
    }
}

void appendU16(std::string& out, std::uint16_t value)
{
    out.push_back(static_cast<char>(value & 0xFFU));
    out.push_back(static_cast<char>((value >> 8U) & 0xFFU));
}

void appendU32(std::string& out, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<char>((value >> shift) & 0xFFU));
}
} // namespace

std::vector<float> AudioBuffer::interleavedStereo() const
{
    const auto count = static_cast<std::size_t>(frames());
    std::vector<float> stereo(count * 2);
    const auto stride = static_cast<std::size_t>(channels);
    for (std::size_t frame = 0; frame < count; ++frame)
    {
        const float left = samples[frame * stride];
        stereo[frame * 2] = left;
        stereo[(frame * 2) + 1] = channels > 1 ? samples[(frame * stride) + 1] : left;
    }
    return stereo;
}

AudioBuffer AudioBuffer::fromPlanarStereo(const float* planar, std::int64_t frames, int sampleRate)
{
    AudioBuffer audio{.sampleRate = sampleRate, .channels = 2, .samples = {}};
    const auto count = static_cast<std::size_t>(std::max<std::int64_t>(frames, 0));
    audio.samples.resize(count * 2);
    for (std::size_t frame = 0; frame < count; ++frame)
    {
        audio.samples[frame * 2] = planar[frame];
        audio.samples[(frame * 2) + 1] = planar[count + frame];
    }
    return audio;
}

Result<AudioBuffer> parseWav(std::span<const std::byte> bytes)
{
    const Reader reader(bytes);
    if (!reader.tagAt(0, "RIFF") || !reader.tagAt(8, "WAVE"))
        return invalid("it does not start with a RIFF/WAVE header");
    std::optional<Format> format;
    std::size_t at = 12;
    while (at + 8 <= reader.size())
    {
        const auto declared = reader.u32(at + 4).value_or(0);
        const std::size_t body = at + 8;
        const std::size_t available = reader.size() - body;
        if (reader.tagAt(at, "fmt "))
        {
            if (declared > available)
                return invalid("its format chunk is cut off");
            auto parsed = parseFormat(reader, body, declared);
            if (!parsed.ok())
                return parsed.error();
            format = parsed.value();
        }
        else if (reader.tagAt(at, "data"))
        {
            if (!format)
                return invalid("its audio data comes before its format");
            // A recorder that stopped early leaves the size at 0, at 0xFFFFFFFF or past the end: read what is there.
            const std::size_t length =
                (declared == 0 || declared == 0xFFFFFFFFU || declared > available) ? available : declared;
            const auto frameBytes = static_cast<std::size_t>(format->blockAlign);
            const std::size_t frames = length / frameBytes;
            AudioBuffer audio{.sampleRate = format->sampleRate, .channels = format->channels, .samples = {}};
            audio.samples.resize(frames * static_cast<std::size_t>(format->channels));
            const auto data = reader.slice(body, frames * frameBytes);
            const auto sampleBytes = static_cast<std::size_t>(format->bitsPerSample / 8);
            for (std::size_t i = 0; i < audio.samples.size(); ++i)
                audio.samples[i] = sampleAt(data, i * sampleBytes, *format);
            return audio;
        }
        if (declared > available)
            break;                             // a damaged trailing chunk before any data
        at = body + declared + (declared % 2); // chunks are padded to an even size
    }
    return invalid(format ? "it has no audio data" : "it has no format chunk");
}

Result<AudioBuffer> readWav(const juce::File& file)
{
    juce::MemoryBlock block;
    if (!file.existsAsFile() || !file.loadFileAsData(block))
        return makeError("read_failed", "Cannot read " + file.getFullPathName().toStdString() + ".");
    return parseWav(std::span(static_cast<const std::byte*>(block.getData()), block.getSize()));
}

Result<void> writeWavFloat(const juce::File& file, const AudioBuffer& audio)
{
    if (audio.channels < 1 || audio.channels > maxChannels || audio.sampleRate <= 0)
        return makeError("write_failed", "Cannot write audio with this layout.");
    const auto dataBytes = audio.samples.size() * sizeof(float);
    if (dataBytes > std::numeric_limits<std::uint32_t>::max() - 64)
        return makeError("write_failed", "The audio is too long for a WAV file.");
    const auto channels = static_cast<std::uint16_t>(audio.channels);
    std::string header;
    header.reserve(58);
    header += "RIFF";
    appendU32(header, static_cast<std::uint32_t>(50 + dataBytes));
    header += "WAVEfmt ";
    appendU32(header, 18);
    appendU16(header, formatFloat);
    appendU16(header, channels);
    appendU32(header, static_cast<std::uint32_t>(audio.sampleRate));
    appendU32(header, static_cast<std::uint32_t>(audio.sampleRate) * channels * 4U);
    appendU16(header, static_cast<std::uint16_t>(channels * 4U));
    appendU16(header, 32);
    appendU16(header, 0); // no extension
    header += "fact";
    appendU32(header, 4);
    appendU32(header, static_cast<std::uint32_t>(audio.frames()));
    header += "data";
    appendU32(header, static_cast<std::uint32_t>(dataBytes));

    const juce::TemporaryFile temporary(file);
    {
        juce::FileOutputStream out(temporary.getFile());
        if (!out.openedOk())
            return makeError("write_failed", "Cannot write " + file.getFullPathName().toStdString() + ".");
        bool written = out.write(header.data(), header.size());
        if constexpr (std::endian::native == std::endian::little)
        {
            written = written && out.write(audio.samples.data(), dataBytes);
        }
        else
        {
            for (const float sample : audio.samples)
            {
                std::string bytes;
                appendU32(bytes, std::bit_cast<std::uint32_t>(sample));
                written = written && out.write(bytes.data(), bytes.size());
            }
        }
        out.flush();
        if (!written || out.getStatus().failed())
            return makeError("write_failed", "Cannot write " + file.getFullPathName().toStdString() + ".");
    }
    if (!temporary.overwriteTargetFileWithTemporary())
        return makeError("write_failed", "Cannot replace " + file.getFullPathName().toStdString() + ".");
    return {};
}
} // namespace sideman::engine
