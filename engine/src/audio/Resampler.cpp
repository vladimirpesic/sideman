#include "audio/Resampler.h"

#include <r8bsrc.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr int minRate = 8'000;
constexpr int maxRate = 384'000;
constexpr int blockFrames = 16'384;    // input samples per call
constexpr double transitionBand = 2.0; // percent of the band below the lower Nyquist frequency (r8brain's default)
// Analysis keeps the band up to 70 % of the lower Nyquist frequency (7.7 kHz at 22.05 kHz), all that is measured, with
// filters a fraction as long.
constexpr double analysisTransitionBand = 30.0;

bool inRange(int rate)
{
    return rate >= minRate && rate <= maxRate;
}

// One r8brain resampler, deleted with the object.
class ChannelResampler
{
public:
    ChannelResampler(int from, int to, ResampleQuality quality)
        : handle(r8b_create(from, to, blockFrames,
                            quality == ResampleQuality::analysis ? analysisTransitionBand : transitionBand,
                            quality == ResampleQuality::analysis ? r8brr16 : r8brr24))
    {
    }

    ~ChannelResampler() { r8b_delete(handle); }

    ChannelResampler(const ChannelResampler&) = delete;
    ChannelResampler& operator=(const ChannelResampler&) = delete;
    ChannelResampler(ChannelResampler&&) = delete;
    ChannelResampler& operator=(ChannelResampler&&) = delete;

    // Converts all of `input` into exactly `output.size()` samples: the resampler consumes its own latency, and
    // silence after the input lets its filter finish.
    void convert(std::vector<double>& input, std::vector<double>& output) const
    {
        std::vector<double> silence(static_cast<std::size_t>(blockFrames));
        std::size_t consumed = 0;
        std::size_t produced = 0;
        while (produced < output.size())
        {
            double* block = nullptr;
            int length = 0;
            if (consumed < input.size())
            {
                length = static_cast<int>(std::min<std::size_t>(blockFrames, input.size() - consumed));
                block = input.data() + consumed;
                consumed += static_cast<std::size_t>(length);
            }
            else
            {
                std::ranges::fill(silence, 0.0); // the resampler may use its input as scratch space
                length = blockFrames;
                block = silence.data();
            }
            double* converted = nullptr;
            const int count = r8b_process(handle, block, length, converted);
            const auto take = std::min(static_cast<std::size_t>(std::max(count, 0)), output.size() - produced);
            std::copy_n(converted, take, output.begin() + static_cast<std::ptrdiff_t>(produced));
            produced += take;
        }
    }

private:
    CR8BResampler handle;
};
} // namespace

Result<AudioBuffer> resample(const AudioBuffer& input, int targetRate, ResampleQuality quality)
{
    if (!inRange(input.sampleRate) || !inRange(targetRate))
    {
        return makeError("unsupported_audio", "Sample rates from 8 to 384 kHz can be converted, not "
                                                  + std::to_string(input.sampleRate) + " Hz to "
                                                  + std::to_string(targetRate) + " Hz.");
    }
    if (input.sampleRate == targetRate || input.channels <= 0)
        return input;
    const auto inFrames = input.frames();
    const auto outFrames =
        static_cast<std::int64_t>(std::llround(static_cast<double>(inFrames) * targetRate / input.sampleRate));
    if (inFrames > std::numeric_limits<int>::max() || outFrames > std::numeric_limits<int>::max())
        return makeError("unsupported_audio", "The audio is too long to convert.");

    const auto channels = static_cast<std::size_t>(input.channels);
    AudioBuffer output{.sampleRate = targetRate, .channels = input.channels, .samples = {}};
    output.samples.resize(static_cast<std::size_t>(outFrames) * channels);
    std::vector<double> planarIn(static_cast<std::size_t>(inFrames));
    std::vector<double> planarOut(static_cast<std::size_t>(outFrames));
    for (std::size_t channel = 0; channel < channels; ++channel)
    {
        for (std::size_t frame = 0; frame < planarIn.size(); ++frame)
            planarIn[frame] = static_cast<double>(input.samples[(frame * channels) + channel]);
        const ChannelResampler resampler(input.sampleRate, targetRate,
                                         quality); // each channel has its own filter state
        resampler.convert(planarIn, planarOut);
        for (std::size_t frame = 0; frame < planarOut.size(); ++frame)
            output.samples[(frame * channels) + channel] = static_cast<float>(planarOut[frame]);
    }
    return output;
}
} // namespace sideman::engine
