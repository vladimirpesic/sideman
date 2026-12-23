#include "audio/Onsets.h"

#include <signalsmith-linear/fft.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <numeric>

namespace sideman::engine
{
namespace
{
constexpr std::size_t frameSize = 2048;
constexpr double maxFrequency = 8000.0;
// Magnitudes are compressed as log(1 + γ|X|): bounded near silence, so a sound starting after digital silence is an
// onset of ordinary size, not one of hundreds of decibels.
constexpr float compression = 1000.0F;
constexpr double nearPeak = 0.9; // correlation peaks this close to the highest count as equally good

std::vector<float> monoMix(const AudioBuffer& audio)
{
    const auto frames = static_cast<std::size_t>(audio.frames());
    const auto channels = static_cast<std::size_t>(std::max(audio.channels, 1));
    std::vector<float> mono(frames);
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        float sum = 0.0F;
        for (std::size_t channel = 0; channel < channels; ++channel)
            sum += audio.samples[(frame * channels) + channel];
        mono[frame] = sum / static_cast<float>(channels);
    }
    return mono;
}

// The envelope without its mean, for correlation.
std::vector<double> centred(const std::vector<float>& values)
{
    std::vector<double> result(values.begin(), values.end());
    if (result.empty())
        return result;
    const double mean = std::accumulate(result.begin(), result.end(), 0.0) / static_cast<double>(result.size());
    for (auto& value : result)
        value -= mean;
    return result;
}

double energy(const std::vector<double>& values)
{
    return std::inner_product(values.begin(), values.end(), values.begin(), 0.0);
}

// Correlation of `song` with `take` displaced by `lag` frames (positive: the take later).
double correlation(const std::vector<double>& song, const std::vector<double>& take, std::ptrdiff_t lag)
{
    double sum = 0.0;
    const auto songSize = static_cast<std::ptrdiff_t>(song.size());
    const auto takeSize = static_cast<std::ptrdiff_t>(take.size());
    const auto first = std::max<std::ptrdiff_t>(0, -lag);
    const auto last = std::min(songSize, takeSize - lag);
    for (std::ptrdiff_t t = first; t < last; ++t)
        sum += song[static_cast<std::size_t>(t)] * take[static_cast<std::size_t>(t + lag)];
    return sum;
}
} // namespace

OnsetEnvelope onsetEnvelope(const AudioBuffer& audio, int hop)
{
    OnsetEnvelope envelope;
    if (audio.sampleRate <= 0 || hop <= 0)
        return envelope;
    envelope.valuesPerSecond = static_cast<double>(audio.sampleRate) / hop;
    const auto mono = monoMix(audio);
    const auto step = static_cast<std::size_t>(hop);
    if (mono.size() < frameSize)
        return envelope;

    std::vector<float> window(frameSize);
    for (std::size_t i = 0; i < frameSize; ++i)
        window[i] =
            static_cast<float>(0.5 - (0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / frameSize)));
    const auto bins = std::min<std::size_t>(
        frameSize / 2, static_cast<std::size_t>(maxFrequency * frameSize / static_cast<double>(audio.sampleRate)));

    signalsmith::linear::RealFFT<float> fft(frameSize);
    std::vector<float> frame(frameSize);
    std::vector<std::complex<float>> spectrum(frameSize / 2);
    std::vector<float> previous(bins, 0.0F);
    std::vector<float> current(bins);
    bool first = true;
    for (std::size_t start = 0; start + frameSize <= mono.size(); start += step)
    {
        for (std::size_t i = 0; i < frameSize; ++i)
            frame[i] = mono[start + i] * window[i];
        fft.fft(frame.data(), spectrum.data());
        float flux = 0.0F;
        for (std::size_t bin = 1; bin < bins; ++bin)
        {
            current[bin] = std::log1p(compression * std::abs(spectrum[bin]));
            if (!first)
                flux += std::max(0.0F, current[bin] - previous[bin]);
        }
        envelope.values.push_back(flux);
        std::swap(previous, current);
        first = false;
    }
    return envelope;
}

std::optional<Alignment> alignTake(const AudioBuffer& song, const AudioBuffer& take, double maxShiftSeconds)
{
    return alignEnvelopes(onsetEnvelope(song), onsetEnvelope(take), maxShiftSeconds);
}

std::optional<Alignment> alignEnvelopes(const OnsetEnvelope& songEnvelope, const OnsetEnvelope& takeEnvelope,
                                        double maxShiftSeconds)
{
    if (songEnvelope.valuesPerSecond != takeEnvelope.valuesPerSecond)
        return std::nullopt;
    const auto s = centred(songEnvelope.values);
    const auto k = centred(takeEnvelope.values);
    const double norm = std::sqrt(energy(s) * energy(k));
    if (norm <= 0.0 || songEnvelope.valuesPerSecond <= 0.0)
        return std::nullopt;
    const std::ptrdiff_t maxLag = std::lround(maxShiftSeconds * songEnvelope.valuesPerSecond);

    std::vector<double> values(static_cast<std::size_t>((2 * maxLag) + 1));
    for (std::ptrdiff_t lag = -maxLag; lag <= maxLag; ++lag)
        values[static_cast<std::size_t>(lag + maxLag)] = correlation(s, k, lag);
    const double highest = *std::ranges::max_element(values);
    // Music repeats, so several offsets can fit almost as well (a beat apart). Takes are made in the song's time:
    // among the peaks within 10 % of the highest, the smallest offset wins.
    std::ptrdiff_t best = 0;
    double bestValue = -1.0;
    for (std::ptrdiff_t lag = -maxLag; lag <= maxLag; ++lag)
    {
        const auto index = static_cast<std::size_t>(lag + maxLag);
        const double value = values[index];
        const bool peak =
            (index == 0 || value >= values[index - 1]) && (index + 1 == values.size() || value >= values[index + 1]);
        if (!peak || value < nearPeak * highest)
            continue;
        if (bestValue < 0.0 || std::abs(lag) < std::abs(best))
        {
            best = lag;
            bestValue = value;
        }
    }
    // Parabolic interpolation through the peak and its neighbours: the peak's position below one hop.
    auto refined = static_cast<double>(best);
    if (best > -maxLag && best < maxLag)
    {
        const double before = values[static_cast<std::size_t>(best + maxLag - 1)];
        const double after = values[static_cast<std::size_t>(best + maxLag + 1)];
        const double curvature = before - (2.0 * bestValue) + after;
        if (curvature < 0.0)
            refined += 0.5 * (before - after) / curvature;
    }
    return Alignment{.delaySeconds = refined / songEnvelope.valuesPerSecond,
                     .strength = std::clamp(bestValue / norm, 0.0, 1.0)};
}

void shiftInTime(AudioBuffer& audio, double delaySeconds)
{
    const auto channels = static_cast<std::size_t>(std::max(audio.channels, 1));
    const std::ptrdiff_t frames = audio.frames();
    const std::ptrdiff_t shift = std::lround(delaySeconds * audio.sampleRate);
    if (shift == 0 || frames == 0)
        return;
    std::vector<float> moved(audio.samples.size(), 0.0F);
    for (std::ptrdiff_t frame = 0; frame < frames; ++frame)
    {
        const auto source = frame - shift;
        if (source < 0 || source >= frames)
            continue;
        std::copy_n(audio.samples.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(source) * channels),
                    channels, moved.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(frame) * channels));
    }
    audio.samples = std::move(moved);
}
} // namespace sideman::engine
