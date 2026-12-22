// T1 tests of the engine's audio files and sample-rate conversion (tasks P3.2, P4.1): WAV files written by the engine
// and composed byte by byte, damaged files, and r8brain conversion between the host rates of plan §8.5 measured on
// sines and sweeps.

#include "audio/Resampler.h"
#include "audio/WavFile.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
// A WAV file composed by hand: header fields as given, then `data` bytes.
std::string composeWav(std::uint16_t format, std::uint16_t channels, std::uint32_t rate, std::uint16_t bits,
                       const std::string& data, std::uint32_t declaredDataSize = 0xFFFFFFFEU)
{
    const auto u16 = [](std::uint16_t v)
    {
        return std::string{static_cast<char>(v & 0xFFU), static_cast<char>(v >> 8U)};
    };
    const auto u32 = [&](std::uint32_t v)
    {
        return u16(static_cast<std::uint16_t>(v & 0xFFFFU)) + u16(static_cast<std::uint16_t>(v >> 16U));
    };
    const auto blockAlign = static_cast<std::uint16_t>(channels * (bits / 8));
    std::string wav = "RIFF" + u32(static_cast<std::uint32_t>(36 + data.size())) + "WAVE";
    wav += "fmt " + u32(16) + u16(format) + u16(channels) + u32(rate) + u32(rate * blockAlign) + u16(blockAlign)
           + u16(bits);
    wav += "LIST" + u32(3) + "abc" + std::string(1, '\0'); // an odd-sized chunk before the data, padded
    wav += "data" + u32(declaredDataSize == 0xFFFFFFFEU ? static_cast<std::uint32_t>(data.size()) : declaredDataSize)
           + data;
    return wav;
}

Result<AudioBuffer> parse(const std::string& bytes)
{
    return parseWav(std::as_bytes(std::span(bytes.data(), bytes.size())));
}

std::string le16(std::int16_t v)
{
    const auto u = static_cast<std::uint16_t>(v);
    return {static_cast<char>(u & 0xFFU), static_cast<char>(u >> 8U)};
}

AudioBuffer sine(double frequency, int rate, double seconds, double amplitude = 0.5)
{
    AudioBuffer audio{.sampleRate = rate, .channels = 1, .samples = {}};
    const auto frames = static_cast<std::size_t>(seconds * rate);
    audio.samples.resize(frames);
    for (std::size_t i = 0; i < frames; ++i)
        audio.samples[i] = static_cast<float>(
            amplitude * std::sin(2.0 * std::numbers::pi * frequency * static_cast<double>(i) / rate));
    return audio;
}

// RMS of the middle of a mono buffer (the edges hold the filters' ramps).
double middleRms(const AudioBuffer& audio)
{
    const auto frames = audio.samples.size();
    double sum = 0.0;
    std::size_t count = 0;
    for (std::size_t i = frames / 4; i < (3 * frames) / 4; ++i)
    {
        sum += static_cast<double>(audio.samples[i]) * static_cast<double>(audio.samples[i]);
        ++count;
    }
    return std::sqrt(sum / static_cast<double>(count));
}

double decibels(double ratio)
{
    return 20.0 * std::log10(ratio);
}

// A half-second sine keeps its level through the conversion, and the length is the exact ratio.
void checkFlat(int from, int to, double frequency)
{
    INFO(from << " Hz to " << to << " Hz at " << frequency << " Hz");
    const auto converted = resample(sine(frequency, from, 0.5), to);
    REQUIRE(converted.ok());
    CHECK(converted.value().sampleRate == to);
    CHECK(converted.value().frames() == std::llround(0.5 * from) * to / from);
    CHECK(std::abs(decibels(middleRms(converted.value()) / (0.5 / std::numbers::sqrt2))) < 0.05);
}
} // namespace

TEST_CASE("WAV files written by the engine read back exactly", "[audio]")
{
    const test::TemporaryFolder folder;
    AudioBuffer audio{.sampleRate = 48'000, .channels = 2, .samples = {0.0F, -1.0F, 0.25F, 0.75F, -0.5F, 1e-7F}};
    const auto file = folder.path().getChildFile("take.wav");
    REQUIRE(writeWavFloat(file, audio).ok());
    const auto read = readWav(file);
    REQUIRE(read.ok());
    CHECK(read.value().sampleRate == 48'000);
    CHECK(read.value().channels == 2);
    CHECK(read.value().frames() == 3);
    CHECK(read.value().samples == audio.samples);
    CHECK(read.value().seconds() == 3.0 / 48'000.0);
    CHECK(readWav(folder.path().getChildFile("missing.wav")).error().code == "read_failed");
}

TEST_CASE("PCM and float WAV files of every supported size are read", "[audio]")
{
    const auto pcm16 = parse(composeWav(1, 1, 44'100, 16, le16(16384) + le16(-32768)));
    REQUIRE(pcm16.ok());
    CHECK(pcm16.value().samples == std::vector<float>{0.5F, -1.0F});
    const auto pcm24 =
        parse(composeWav(1, 1, 48'000, 24, std::string("\x00\x00\x40", 3) + std::string("\x00\x00\x80", 3)));
    REQUIRE(pcm24.ok());
    CHECK(pcm24.value().samples == std::vector<float>{0.5F, -1.0F});
    const auto pcm32 = parse(composeWav(1, 1, 48'000, 32, std::string("\x00\x00\x00\x40", 4)));
    CHECK(pcm32.value().samples == std::vector<float>{0.5F});
    const auto float64 = parse(composeWav(3, 1, 96'000, 64, std::string("\x00\x00\x00\x00\x00\x00\xe0\xbf", 8)));
    REQUIRE(float64.ok());
    CHECK(float64.value().samples == std::vector<float>{-0.5F});
    CHECK(float64.value().sampleRate == 96'000);
    // A recorder that stopped early: the declared size runs past the end; whole frames are read.
    const auto cutOff = parse(composeWav(1, 2, 48'000, 16, le16(1) + le16(2) + le16(3), 1000));
    REQUIRE(cutOff.ok());
    CHECK(cutOff.value().frames() == 1);
    const auto mono = AudioBuffer{.sampleRate = 48'000, .channels = 1, .samples = {0.1F, 0.2F}}.interleavedStereo();
    CHECK(mono == std::vector<float>{0.1F, 0.1F, 0.2F, 0.2F});
}

TEST_CASE("Damaged and unsupported WAV files are refused with the reason", "[audio]")
{
    const std::vector<std::pair<std::string, std::string>> cases{
        {"", "invalid_audio"},
        {"RIFF\x04\x00\x00\x00WAVX", "invalid_audio"},
        {composeWav(2, 1, 48'000, 16, le16(0)), "unsupported_audio"},                               // ADPCM
        {composeWav(1, 9, 48'000, 16, le16(0)), "unsupported_audio"},                               // nine channels
        {composeWav(1, 1, 4'000, 16, le16(0)), "unsupported_audio"},                                // 4 kHz
        {composeWav(1, 1, 48'000, 8, std::string(1, '\x80')), "unsupported_audio"},                 // 8-bit
        {composeWav(3, 1, 48'000, 16, le16(0)), "unsupported_audio"},                               // 16-bit float
        {std::string("RIFF\x10\x00\x00\x00WAVEdata\x02\x00\x00\x00\x00\x00", 20), "invalid_audio"}, // data first
        {std::string("RIFF\x10\x00\x00\x00WAVEfmt \x40\x00\x00\x00\x01\x00", 22), "invalid_audio"}, // cut format
    };
    for (const auto& [bytes, code] : cases)
    {
        INFO(bytes.size());
        const auto parsed = parse(bytes);
        REQUIRE_FALSE(parsed.ok());
        CHECK(parsed.error().code == code);
    }
    // A block alignment that does not match the channels and sample size.
    auto misaligned = composeWav(1, 2, 48'000, 16, le16(0) + le16(0));
    misaligned[32] = 3;
    CHECK(parse(misaligned).error().code == "invalid_audio");
}

TEST_CASE("Conversion keeps every rate's audible band flat", "[audio][resample]")
{
    const std::vector<std::pair<int, int>> pairs{{44'100, 48'000},  {48'000, 44'100},  {88'200, 48'000},
                                                 {96'000, 48'000},  {192'000, 48'000}, {48'000, 96'000},
                                                 {48'000, 192'000}, {48'000, 88'200}};
    for (const auto& [from, to] : pairs)
    {
        for (const double fraction : {0.005, 0.05, 0.25, 0.5, 0.8, 0.9})
            checkFlat(from, to, fraction * std::min(from, to) / 2.0);
    }
}

TEST_CASE("Conversion to a lower rate keeps what it cannot carry out of the audible band", "[audio][resample]")
{
    // A sweep entirely above the new Nyquist frequency must vanish rather than fold back as aliases.
    for (const int from : {88'200, 96'000, 192'000})
    {
        INFO(from);
        const double outNyquist = 24'000.0;
        const double start = outNyquist * 1.1;
        const double end = from / 2.0 * 0.95;
        AudioBuffer sweep{.sampleRate = from, .channels = 1, .samples = {}};
        const auto frames = static_cast<std::size_t>(from); // one second
        sweep.samples.resize(frames);
        double phase = 0.0;
        for (std::size_t i = 0; i < frames; ++i)
        {
            const double frequency = start + ((end - start) * static_cast<double>(i) / static_cast<double>(frames));
            phase += 2.0 * std::numbers::pi * frequency / from;
            sweep.samples[i] = static_cast<float>(0.5 * std::sin(phase));
        }
        const auto converted = resample(sweep, 48'000);
        REQUIRE(converted.ok());
        CHECK(decibels(middleRms(converted.value()) / (0.5 / std::numbers::sqrt2)) < -110.0);
    }
}

TEST_CASE("Conversion keeps a sound in its place and every channel apart", "[audio][resample]")
{
    AudioBuffer clicks{.sampleRate = 44'100, .channels = 2, .samples = {}};
    clicks.samples.resize(std::size_t{44'100} * 2);
    clicks.samples[std::size_t{11'025} * 2] = 1.0F;       // left: a click at 0.25 s
    clicks.samples[(std::size_t{33'075} * 2) + 1] = 1.0F; // right: a click at 0.75 s
    const auto converted = resample(clicks, 48'000);
    REQUIRE(converted.ok());
    REQUIRE(converted.value().channels == 2);
    const auto peakOf = [&](std::size_t channel)
    {
        std::size_t peak = 0;
        const auto frames = static_cast<std::size_t>(converted.value().frames());
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            if (std::abs(converted.value().samples[(frame * 2) + channel])
                > std::abs(converted.value().samples[(peak * 2) + channel]))
                peak = frame;
        }
        return static_cast<double>(peak);
    };
    CHECK(std::abs(peakOf(0) - 12'000.0) <= 1.0);
    CHECK(std::abs(peakOf(1) - 36'000.0) <= 1.0);
    CHECK(resample(clicks, 44'100).value().samples == clicks.samples); // the same rate changes nothing
    CHECK(resample(clicks, 500'000).error().code == "unsupported_audio");
}
