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
    // A block that read the old take began before the swap and has ended once two more blocks have been counted; a
    // take still being faded out stays.
    const auto now = blocks.load(std::memory_order_acquire);
    const auto* fading = fadingOut.load(std::memory_order_acquire);
    std::erase_if(retired,
                  [now, fading](const auto& entry) { return now >= entry.second + 2 && entry.first.get() != fading; });
}

void TakePlayer::add(juce::AudioBuffer<float>& buffer, int channels, const Take& take, double hostSeconds, int from,
                     int to, float startGain, float endGain) noexcept
{
    if (take.frames() <= 0 || from >= to)
        return;
    const auto first = static_cast<std::int64_t>(std::llround((hostSeconds - take.startSeconds) * take.sampleRate));
    // The part of [from, to) that the take covers, and the gain where it starts and ends.
    const auto start = std::max<std::int64_t>(from, -first);
    const auto end = std::min<std::int64_t>(to, take.frames() - first);
    if (start >= end)
        return;
    const auto span = static_cast<float>(to - from);
    const auto gainAt = [&](std::int64_t frame)
    {
        return startGain + ((endGain - startGain) * static_cast<float>(frame - from) / span);
    };
    const auto sources = static_cast<int>(take.channels.size());
    for (int channel = 0; channel < std::min(channels, buffer.getNumChannels()); ++channel)
    {
        const auto& source = take.channels[static_cast<std::size_t>(std::min(channel, sources - 1))];
        buffer.addFromWithRamp(channel, static_cast<int>(start), source.data() + (first + start),
                               static_cast<int>(end - start), gainAt(start), gainAt(end));
    }
}

void TakePlayer::render(juce::AudioBuffer<float>& buffer, int channels, bool isPlaying, double hostSeconds,
                        float gain) noexcept
{
    const auto* take = current.load(std::memory_order_acquire);
    if (take != heard)
    {
        // A new take while the host plays: the one heard so far fades out as the new one fades in.
        if (isPlaying && heard != nullptr)
        {
            fadeFrom = heard;
            fadingOut.store(fadeFrom, std::memory_order_release);
            fadeLength = std::max<std::int64_t>(1, std::llround(crossfadeSeconds * heard->sampleRate));
            fadeLeft = fadeLength;
        }
        heard = take;
    }
    if (!isPlaying)
        fadeLeft = 0;
    const int frames = buffer.getNumSamples();
    int faded = 0;
    if (fadeLeft > 0 && fadeFrom != nullptr)
    {
        faded = static_cast<int>(std::min<std::int64_t>(fadeLeft, frames));
        const auto done = static_cast<float>(fadeLength - fadeLeft) / static_cast<float>(fadeLength);
        const auto after = static_cast<float>(fadeLength - fadeLeft + faded) / static_cast<float>(fadeLength);
        add(buffer, channels, *fadeFrom, hostSeconds, 0, faded, gain * (1.0f - done), gain * (1.0f - after));
        if (take != nullptr)
            add(buffer, channels, *take, hostSeconds, 0, faded, gain * done, gain * after);
        fadeLeft -= faded;
        if (fadeLeft == 0)
        {
            fadeFrom = nullptr;
            fadingOut.store(nullptr, std::memory_order_release);
        }
    }
    if (take != nullptr && isPlaying)
        add(buffer, channels, *take, hostSeconds, faded, frames, gain, gain);
    if (!isPlaying && fadeFrom != nullptr)
    {
        fadeFrom = nullptr;
        fadingOut.store(nullptr, std::memory_order_release);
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
