#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace sideman::engine
{
// Audio as interleaved 32-bit float samples.
struct AudioBuffer
{
    int sampleRate = 0;
    int channels = 0;
    std::vector<float> samples; // frame-major: [frame0 ch0, frame0 ch1, …]

    [[nodiscard]] std::int64_t frames() const noexcept
    {
        return channels > 0 ? static_cast<std::int64_t>(samples.size()) / channels : 0;
    }

    [[nodiscard]] double seconds() const noexcept
    {
        return sampleRate > 0 ? static_cast<double>(frames()) / sampleRate : 0.0;
    }

    // Interleaved stereo: a mono buffer is duplicated to both channels, more channels keep the first two.
    [[nodiscard]] std::vector<float> interleavedStereo() const;
    // Planar stereo [L0..Ln, R0..Rn] from interleaved stereo or mono samples, the layout the models produce reversed.
    static AudioBuffer fromPlanarStereo(const float* planar, std::int64_t frames, int sampleRate);
};

// Reads a RIFF/WAVE file (plan §8.8: bounds-checked; fuzzed in P10.3): PCM with 16, 24 or 32 bits, IEEE float with 32
// or 64 bits, plain or WAVE_FORMAT_EXTENSIBLE, 1–8 channels, 8–384 kHz. A data chunk whose size is 0, 0xFFFFFFFF or
// larger than the file (a file written while recording) is read up to the last whole frame. Errors: "read_failed"
// (the file cannot be read), "invalid_audio" (not a WAV file, or a damaged one), "unsupported_audio" (another
// encoding or layout).
Result<AudioBuffer> readWav(const juce::File& file);
Result<AudioBuffer> parseWav(std::span<const std::byte> bytes);

// Writes 32-bit float WAV (WAVE_FORMAT_IEEE_FLOAT with a fact chunk) through a temporary file renamed into place, so
// a reader never sees a partial file; error "write_failed".
Result<void> writeWavFloat(const juce::File& file, const AudioBuffer& audio);
} // namespace sideman::engine
