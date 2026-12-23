#include "TakePlayer.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace sideman
{
namespace
{
constexpr std::size_t interpolatorMargin = 256;
} // namespace

TakePlayer::~TakePlayer()
{
    current.store(nullptr);
}

void TakePlayer::setTake(std::unique_ptr<const Take> take)
{
    current.store(take.get(), std::memory_order_release);
    if (playing)
        retired.emplace_back(std::move(playing), blocks.load(std::memory_order_acquire));
    playing = std::move(take);
    collectGarbage();
}

void TakePlayer::collectGarbage()
{
    // A block that read the old take began before the swap and has ended once two more blocks have been counted.
    const auto now = blocks.load(std::memory_order_acquire);
    std::erase_if(retired, [now](const auto& entry) { return now >= entry.second + 2; });
}

void TakePlayer::render(juce::AudioBuffer<float>& buffer, int channels, bool isPlaying, double hostSeconds,
                        float gain) noexcept
{
    const auto* take = current.load(std::memory_order_acquire);
    if (take != nullptr && isPlaying && take->frames() > 0)
    {
        const auto first =
            static_cast<std::int64_t>(std::llround((hostSeconds - take->startSeconds) * take->sampleRate));
        const auto blockFrames = static_cast<std::int64_t>(buffer.getNumSamples());
        // The part of this block that the take covers.
        const auto from = std::max<std::int64_t>(0, -first);
        const auto to = std::min(blockFrames, take->frames() - first);
        const auto sources = static_cast<int>(take->channels.size());
        for (int channel = 0; channel < std::min(channels, buffer.getNumChannels()) && from < to; ++channel)
        {
            const auto& source = take->channels[static_cast<std::size_t>(std::min(channel, sources - 1))];
            buffer.addFrom(channel, static_cast<int>(from), source.data() + (first + from), static_cast<int>(to - from),
                           gain);
        }
    }
    blocks.fetch_add(1, std::memory_order_release);
}

std::unique_ptr<TakePlayer::Take> TakePlayer::prepare(const juce::AudioBuffer<float>& audio, double audioRate,
                                                      double hostRate, double startSeconds)
{
    auto take = std::make_unique<Take>();
    take->startSeconds = startSeconds;
    take->sampleRate = hostRate;
    const double ratio = audioRate / hostRate; // input samples per output sample
    // Whole output frames (computed from the rates, so 48 000 samples at 48 kHz give exactly 44 100 at 44.1 kHz).
    const auto outputFrames =
        static_cast<int>(std::floor((static_cast<double>(audio.getNumSamples()) * hostRate / audioRate) + 1e-6));
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
    {
        std::vector<float> converted(static_cast<std::size_t>(std::max(outputFrames, 0)));
        if (std::abs(ratio - 1.0) < 1e-9)
        {
            std::copy_n(audio.getReadPointer(channel), converted.size(), converted.begin());
        }
        else
        {
            // The interpolator reads a little past the last input sample it needs: the input is padded with silence.
            std::vector<float> padded(static_cast<std::size_t>(audio.getNumSamples()) + interpolatorMargin, 0.0f);
            std::copy_n(audio.getReadPointer(channel), audio.getNumSamples(), padded.begin());
            juce::WindowedSincInterpolator interpolator;
            interpolator.process(ratio, padded.data(), converted.data(), outputFrames);
        }
        take->channels.push_back(std::move(converted));
    }
    return take;
}
} // namespace sideman
