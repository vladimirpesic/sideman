#include "audio/Loudness.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr double absoluteGate = -70.0;    // LUFS
constexpr double relativeGate = -10.0;    // LU below the absolutely gated loudness
constexpr double blockSeconds = 0.4;      // gating block
constexpr double stepSeconds = 0.1;       // 75 % overlap
constexpr double loudnessOffset = -0.691; // BS.1770-4 eq. 2

// The interpolation filter of BS.1770-4 Annex 2: 48 taps in four phases of 12.
constexpr std::array<std::array<double, 12>, 4> truePeakPhases{{
    {0.0017089843750, 0.0109863281250, -0.0196533203125, 0.0332031250000, -0.0594482421875, 0.1373291015625,
     0.9721679687500, -0.1022949218750, 0.0476074218750, -0.0266113281250, 0.0148925781250, -0.0083007812500},
    {-0.0291748046875, 0.0292968750000, -0.0517578125000, 0.0891113281250, -0.1665039062500, 0.4650878906250,
     0.7797851562500, -0.2003173828125, 0.1015625000000, -0.0582275390625, 0.0330810546875, -0.0189208984375},
    {-0.0189208984375, 0.0330810546875, -0.0582275390625, 0.1015625000000, -0.2003173828125, 0.7797851562500,
     0.4650878906250, -0.1665039062500, 0.0891113281250, -0.0517578125000, 0.0292968750000, -0.0291748046875},
    {-0.0083007812500, 0.0148925781250, -0.0266113281250, 0.0476074218750, -0.1022949218750, 0.9721679687500,
     0.1373291015625, -0.0594482421875, 0.0332031250000, -0.0196533203125, 0.0109863281250, 0.0017089843750},
}};

struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    double process(double x) noexcept
    {
        const double y = (b0 * x) + z1;
        z1 = (b1 * x) - (a1 * y) + z2;
        z2 = (b2 * x) - (a2 * y);
        return y;
    }
};

// The K-weighting filter of BS.1770-4 (a high shelf, then a high pass) at any sample rate, from the analogue
// prototypes that give the standard's 48 kHz coefficients.
std::array<Biquad, 2> kWeighting(double sampleRate)
{
    std::array<Biquad, 2> stages{};
    {
        constexpr double f0 = 1681.974450955533;
        constexpr double gainDb = 3.999843853973347;
        constexpr double q = 0.7071752369554196;
        const double k = std::tan(std::numbers::pi * f0 / sampleRate);
        const double vh = std::pow(10.0, gainDb / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        const double a0 = 1.0 + (k / q) + (k * k);
        stages[0].b0 = (vh + (vb * k / q) + (k * k)) / a0;
        stages[0].b1 = 2.0 * ((k * k) - vh) / a0;
        stages[0].b2 = (vh - (vb * k / q) + (k * k)) / a0;
        stages[0].a1 = 2.0 * ((k * k) - 1.0) / a0;
        stages[0].a2 = (1.0 - (k / q) + (k * k)) / a0;
    }
    {
        constexpr double f0 = 38.13547087602444;
        constexpr double q = 0.5003270373238773;
        const double k = std::tan(std::numbers::pi * f0 / sampleRate);
        const double a0 = 1.0 + (k / q) + (k * k);
        stages[1].b0 = 1.0;
        stages[1].b1 = -2.0;
        stages[1].b2 = 1.0;
        stages[1].a1 = 2.0 * ((k * k) - 1.0) / a0;
        stages[1].a2 = (1.0 - (k / q) + (k * k)) / a0;
    }
    return stages;
}

double toLufs(double meanSquare)
{
    return loudnessOffset + (10.0 * std::log10(meanSquare));
}

std::optional<double> integratedLoudness(const AudioBuffer& audio, int channels)
{
    const auto frames = static_cast<std::size_t>(audio.frames());
    const auto blockFrames = static_cast<std::size_t>(std::lround(blockSeconds * audio.sampleRate));
    const auto stepFrames = static_cast<std::size_t>(std::lround(stepSeconds * audio.sampleRate));
    if (frames < blockFrames || stepFrames == 0)
        return std::nullopt;

    // The squared K-weighted signal, summed over channels (each weighted 1.0), per 100 ms step.
    const auto steps = frames / stepFrames;
    std::vector<double> stepEnergy(steps, 0.0);
    const auto stride = static_cast<std::size_t>(audio.channels);
    for (int channel = 0; channel < channels; ++channel)
    {
        auto filter = kWeighting(audio.sampleRate);
        for (std::size_t frame = 0; frame < steps * stepFrames; ++frame)
        {
            const auto x = static_cast<double>(audio.samples[(frame * stride) + static_cast<std::size_t>(channel)]);
            const double y = filter[1].process(filter[0].process(x));
            stepEnergy[frame / stepFrames] += y * y;
        }
    }
    const auto stepsPerBlock = blockFrames / stepFrames;
    std::vector<double> blocks;
    for (std::size_t first = 0; first + stepsPerBlock <= steps; ++first)
    {
        double energy = 0.0;
        for (std::size_t step = first; step < first + stepsPerBlock; ++step)
            energy += stepEnergy[step];
        blocks.push_back(energy / static_cast<double>(stepsPerBlock * stepFrames));
    }

    double sum = 0.0;
    std::size_t count = 0;
    for (const double block : blocks)
    {
        if (block > 0.0 && toLufs(block) > absoluteGate)
        {
            sum += block;
            ++count;
        }
    }
    if (count == 0)
        return std::nullopt;
    const double gate = toLufs(sum / static_cast<double>(count)) + relativeGate;
    sum = 0.0;
    count = 0;
    for (const double block : blocks)
    {
        if (block > 0.0 && toLufs(block) > absoluteGate && toLufs(block) > gate)
        {
            sum += block;
            ++count;
        }
    }
    return toLufs(sum / static_cast<double>(count));
}

std::optional<double> truePeak(const AudioBuffer& audio, int channels)
{
    int oversampling = 4; // below 88.2 kHz
    if (audio.sampleRate >= 176'400)
        oversampling = 1;
    else if (audio.sampleRate >= 88'200)
        oversampling = 2;
    const auto frames = static_cast<std::size_t>(audio.frames());
    const auto stride = static_cast<std::size_t>(audio.channels);
    double peak = 0.0;
    for (int channel = 0; channel < channels; ++channel)
    {
        const auto sampleAt = [&](std::ptrdiff_t frame)
        {
            if (frame < 0 || std::cmp_greater_equal(frame, frames))
                return 0.0;
            return static_cast<double>(
                audio.samples[(static_cast<std::size_t>(frame) * stride) + static_cast<std::size_t>(channel)]);
        };
        for (std::size_t frame = 0; frame < frames + truePeakPhases[0].size(); ++frame)
        {
            peak = std::max(peak, std::abs(sampleAt(static_cast<std::ptrdiff_t>(frame))));
            if (oversampling == 1)
                continue;
            for (int phase = 0; phase < 4; phase += 4 / oversampling)
            {
                double value = 0.0;
                for (std::size_t tap = 0; tap < truePeakPhases[0].size(); ++tap)
                {
                    value += truePeakPhases[static_cast<std::size_t>(phase)][tap]
                             * sampleAt(static_cast<std::ptrdiff_t>(frame) - static_cast<std::ptrdiff_t>(tap));
                }
                peak = std::max(peak, std::abs(value));
            }
        }
    }
    if (peak <= 0.0)
        return std::nullopt;
    return 20.0 * std::log10(peak);
}
} // namespace

LoudnessMeasurement measureLoudness(const AudioBuffer& audio)
{
    const int channels = std::min(audio.channels, 2);
    if (channels <= 0 || audio.sampleRate <= 0)
        return {};
    return {.integratedLufs = integratedLoudness(audio, channels), .truePeakDbtp = truePeak(audio, channels)};
}

double normalisationGainDb(const LoudnessMeasurement& measurement, double targetLufs, double ceilingDbtp)
{
    if (!measurement.integratedLufs)
        return 0.0;
    double gain = targetLufs - *measurement.integratedLufs;
    if (measurement.truePeakDbtp && *measurement.truePeakDbtp + gain > ceilingDbtp)
        gain = ceilingDbtp - *measurement.truePeakDbtp;
    return gain;
}

void applyGainDb(AudioBuffer& audio, double gainDb)
{
    const auto factor = static_cast<float>(std::pow(10.0, gainDb / 20.0));
    for (auto& sample : audio.samples)
        sample *= factor;
}
} // namespace sideman::engine
