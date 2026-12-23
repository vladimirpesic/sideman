#include "TakeEmbedding.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <memory>

namespace sideman
{
namespace
{
constexpr int flacBits = 24;
constexpr int floatBits = 32;
constexpr int blockFrames = 65536;

// Copies all of `reader` into `writer` in blocks.
bool copyAudio(juce::AudioFormatReader& reader, juce::AudioFormatWriter& writer)
{
    return writer.writeFromAudioReader(reader, 0, reader.lengthInSamples);
}
} // namespace

Result<std::string> embedTake(const juce::File& wav)
{
    if (!wav.existsAsFile())
        return makeError("take_missing", "The take's file is missing: " + wav.getFullPathName().toStdString());
    juce::WavAudioFormat wavFormat;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        wavFormat.createReaderFor(wav.createInputStream().release(), true));
    if (reader == nullptr)
        return makeError("take_unreadable", "Cannot read the take " + wav.getFullPathName().toStdString());
    juce::MemoryBlock flac;
    {
        juce::FlacAudioFormat flacFormat;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream>(flac, false);
        auto writer = flacFormat.createWriterFor(stream, juce::AudioFormatWriterOptions{}
                                                             .withSampleRate(reader->sampleRate)
                                                             .withNumChannels(static_cast<int>(reader->numChannels))
                                                             .withBitsPerSample(flacBits));
        if (writer == nullptr || !copyAudio(*reader, *writer))
            return makeError("take_unreadable", "Cannot compress the take " + wav.getFullPathName().toStdString());
    }
    return juce::Base64::toBase64(flac.getData(), flac.getSize()).toStdString();
}

Result<void> restoreEmbeddedTake(const std::string& data, const juce::File& wav)
{
    juce::MemoryOutputStream decoded;
    if (!juce::Base64::convertFromBase64(decoded, juce::String(data)))
        return makeError("embedded_take_unreadable", "The embedded take is not readable.");
    juce::FlacAudioFormat flacFormat;
    auto input = std::make_unique<juce::MemoryInputStream>(decoded.getMemoryBlock(), true);
    const std::unique_ptr<juce::AudioFormatReader> reader(flacFormat.createReaderFor(input.release(), true));
    if (reader == nullptr)
        return makeError("embedded_take_unreadable", "The embedded take is not readable.");
    if (!wav.getParentDirectory().createDirectory())
        return makeError("write_failed", "Cannot create " + wav.getParentDirectory().getFullPathName().toStdString());
    const juce::TemporaryFile temporary(wav);
    {
        juce::WavAudioFormat wavFormat;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(temporary.getFile());
        auto writer = wavFormat.createWriterFor(
            stream, juce::AudioFormatWriterOptions{}
                        .withSampleRate(reader->sampleRate)
                        .withNumChannels(static_cast<int>(reader->numChannels))
                        .withBitsPerSample(floatBits)
                        .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer == nullptr || !copyAudio(*reader, *writer))
            return makeError("write_failed", "Cannot write " + wav.getFullPathName().toStdString());
    }
    if (!temporary.overwriteTargetFileWithTemporary())
        return makeError("write_failed", "Cannot write " + wav.getFullPathName().toStdString());
    return {};
}
} // namespace sideman
