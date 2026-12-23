#include "audio/Tempo.h"

#include "audio/Onsets.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr double searchRange = 0.08;   // ±8 % around the host tempo
constexpr double searchStep = 0.0002;  // 0.02 % between candidates
constexpr double maxLagSeconds = 12.0; // longest autocorrelation lag used
constexpr double fitThreshold = 0.005; // plan §8.5: correct deviations above 0.5 %

// The envelope's autocorrelation for lags 0…maxLag, its mean removed.
std::vector<double> autocorrelation(const std::vector<float>& envelope, std::size_t maxLag)
{
    std::vector<double> values(envelope.begin(), envelope.end());
    const double mean = std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
    for (auto& value : values)
        value -= mean;
    std::vector<double> result(maxLag + 1, 0.0);
    for (std::size_t lag = 0; lag <= maxLag; ++lag)
    {
        double sum = 0.0;
        for (std::size_t t = 0; t + lag < values.size(); ++t)
            sum += values[t] * values[t + lag];
        result[lag] = sum;
    }
    return result;
}

double interpolated(const std::vector<double>& values, double position)
{
    const auto index = static_cast<std::size_t>(position);
    if (index + 1 >= values.size())
        return values.back();
    const double fraction = position - static_cast<double>(index);
    return (values[index] * (1.0 - fraction)) + (values[index + 1] * fraction);
}

// How well beats of `bpm` line up: the mean autocorrelation over the multiples of the beat period within the lags
// (a mean, so that faster candidates with more multiples are not favoured).
double beatScore(const std::vector<double>& ac, double valuesPerSecond, double bpm)
{
    const double period = 60.0 * valuesPerSecond / bpm;
    const auto multiples = static_cast<int>(static_cast<double>(ac.size() - 1) / period);
    double score = 0.0;
    for (int multiple = 1; multiple <= multiples; ++multiple)
        score += interpolated(ac, period * multiple);
    return multiples > 0 ? score / multiples : 0.0;
}
} // namespace

std::optional<double> measureTempo(const AudioBuffer& audio, double hostBpm)
{
    if (hostBpm <= 0.0)
        return std::nullopt;
    const auto envelope = onsetEnvelope(audio);
    if (envelope.values.size() < 4 || envelope.valuesPerSecond <= 0.0)
        return std::nullopt;
    const auto maxLag =
        std::min(envelope.values.size() / 2, static_cast<std::size_t>(maxLagSeconds * envelope.valuesPerSecond));
    const auto slowestPeriod = 60.0 * envelope.valuesPerSecond / (hostBpm * (1.0 - searchRange));
    if (static_cast<double>(maxLag) < slowestPeriod)
        return std::nullopt; // shorter than two beats
    const auto ac = autocorrelation(envelope.values, maxLag);
    if (ac[0] <= 0.0)
        return std::nullopt;

    std::vector<double> scores;
    const auto candidates = static_cast<int>(std::lround(2.0 * searchRange / searchStep));
    for (int i = 0; i <= candidates; ++i)
    {
        const double bpm = hostBpm * (1.0 - searchRange + (searchStep * i));
        scores.push_back(beatScore(ac, envelope.valuesPerSecond, bpm));
    }
    const auto best = static_cast<std::size_t>(std::ranges::max_element(scores) - scores.begin());
    if (scores[best] <= 0.0)
        return std::nullopt;
    auto position = static_cast<double>(best);
    if (best > 0 && best + 1 < scores.size())
    {
        const double curvature = scores[best - 1] - (2.0 * scores[best]) + scores[best + 1];
        if (curvature < 0.0)
            position += 0.5 * (scores[best - 1] - scores[best + 1]) / curvature;
    }
    return hostBpm * (1.0 - searchRange + (searchStep * position));
}

AudioBuffer changeTempo(const AudioBuffer& audio, double ratio)
{
    if (ratio <= 0.0 || ratio == 1.0 || audio.channels <= 0)
        return audio;
    const auto channels = static_cast<std::size_t>(audio.channels);
    const auto inFrames = static_cast<std::size_t>(audio.frames());
    const auto outFrames = static_cast<std::size_t>(std::lround(static_cast<double>(inFrames) / ratio));
    std::vector<std::vector<float>> input(channels, std::vector<float>(inFrames));
    std::vector<std::vector<float>> output(channels, std::vector<float>(outFrames));
    for (std::size_t frame = 0; frame < inFrames; ++frame)
    {
        for (std::size_t channel = 0; channel < channels; ++channel)
            input[channel][frame] = audio.samples[(frame * channels) + channel];
    }
    signalsmith::stretch::SignalsmithStretch<float> stretch;
    stretch.presetDefault(static_cast<int>(channels), static_cast<float>(audio.sampleRate));
    if (!stretch.exact(input, static_cast<int>(inFrames), output, static_cast<int>(outFrames)))
        return audio;
    AudioBuffer result{.sampleRate = audio.sampleRate, .channels = audio.channels, .samples = {}};
    result.samples.resize(outFrames * channels);
    for (std::size_t frame = 0; frame < outFrames; ++frame)
    {
        for (std::size_t channel = 0; channel < channels; ++channel)
            result.samples[(frame * channels) + channel] = output[channel][frame];
    }
    return result;
}

bool needsTempoFit(double measuredBpm, double hostBpm)
{
    return hostBpm > 0.0 && std::abs((measuredBpm / hostBpm) - 1.0) > fitThreshold;
}
} // namespace sideman::engine
