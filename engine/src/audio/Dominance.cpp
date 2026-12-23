#include "audio/Dominance.h"

#include <signalsmith-linear/fft.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr std::size_t frameSize = 4096;
constexpr std::size_t hop = 2048;
constexpr std::size_t bands = 32;
constexpr double lowest = 40.0;
constexpr double highest = 16000.0;

// The band energies of every frame, scaled to sum to 1; empty when the signal is silent or too short.
std::vector<double> distribution(const AudioBuffer& audio)
{
    const auto frames = static_cast<std::size_t>(audio.frames());
    const auto channels = static_cast<std::size_t>(std::max(audio.channels, 1));
    if (audio.sampleRate <= 0 || frames < frameSize)
        return {};
    std::vector<float> mono(frames);
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        float sum = 0.0F;
        for (std::size_t channel = 0; channel < channels; ++channel)
            sum += audio.samples[(frame * channels) + channel];
        mono[frame] = sum / static_cast<float>(channels);
    }
    // The first bin of each band (the last band ends at `highest` or at the Nyquist frequency).
    std::array<std::size_t, bands + 1> edges{};
    const double binHz = static_cast<double>(audio.sampleRate) / frameSize;
    for (std::size_t band = 0; band <= bands; ++band)
    {
        const double hz = lowest * std::pow(highest / lowest, static_cast<double>(band) / bands);
        edges.at(band) = std::clamp<std::size_t>(static_cast<std::size_t>(std::lround(hz / binHz)), 1, frameSize / 2);
    }
    std::vector<float> window(frameSize);
    for (std::size_t i = 0; i < frameSize; ++i)
        window[i] =
            static_cast<float>(0.5 - (0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / frameSize)));
    signalsmith::linear::RealFFT<float> fft(frameSize);
    std::vector<float> frame(frameSize);
    std::vector<std::complex<float>> spectrum(frameSize / 2);
    std::vector<double> energies;
    for (std::size_t start = 0; start + frameSize <= frames; start += hop)
    {
        for (std::size_t i = 0; i < frameSize; ++i)
            frame[i] = mono[start + i] * window[i];
        fft.fft(frame.data(), spectrum.data());
        for (std::size_t band = 0; band < bands; ++band)
        {
            double sum = 0.0;
            for (auto bin = edges.at(band); bin < edges.at(band + 1); ++bin)
                sum += static_cast<double>(std::norm(spectrum[bin]));
            energies.push_back(sum);
        }
    }
    double total = 0.0;
    for (const auto value : energies)
        total += value;
    if (total <= 0.0)
        return {};
    for (auto& value : energies)
        value /= total;
    return energies;
}
} // namespace

std::optional<double> energyShare(const AudioBuffer& mixture, const AudioBuffer& part)
{
    const auto p = distribution(mixture);
    const auto q = distribution(part);
    if (p.empty() || q.empty())
        return std::nullopt;
    const auto cells = std::min(p.size(), q.size());
    double overlap = 0.0;
    for (std::size_t i = 0; i < cells; ++i)
        overlap += std::min(p[i], q[i]);
    return std::clamp(overlap, 0.0, 1.0);
}
} // namespace sideman::engine
