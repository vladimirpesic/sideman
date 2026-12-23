#include "transcribe/FrontEnd.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace sideman::engine::transcribe
{
namespace
{
constexpr std::size_t allBins = octaves * binsPerOctave;             // 324
constexpr std::size_t droppedBins = allBins - cqtBins;               // the lowest 15
constexpr std::size_t reflectPadding = cqtKernelLength / 2;          // 128 on each side, as the reference's centring
constexpr std::size_t decimationPadding = (cqtKernelLength / 2) - 1; // 127 zeros on each side before halving
constexpr std::size_t topHop = 256;
constexpr std::size_t lanes = 8;

// round(36 · log2 h) for the harmonics 0.5, 1, 2, 3, 4, 5, 6 and 7 (basic-pitch's HarmonicStacking).
constexpr std::array<std::ptrdiff_t, harmonicCount> harmonicShifts{-36, 0, 36, 57, 72, 84, 93, 101};

// Σ a[i]·b[i] over cqtKernelLength values, in interleaved partial sums so that it vectorises without reassociation.
float dot(const float* a, const float* b)
{
    static_assert(cqtKernelLength % lanes == 0);
    std::array<float, lanes> partial{};
    for (std::size_t i = 0; i < cqtKernelLength; i += lanes)
        for (std::size_t j = 0; j < lanes; ++j)
            partial[j] += a[i + j] * b[i + j];
    return ((partial[0] + partial[4]) + (partial[1] + partial[5]))
           + ((partial[2] + partial[6]) + (partial[3] + partial[7]));
}
} // namespace

FrontEnd::FrontEnd(const ModelWeights& w)
    : weights(&w)
    , complexBins(windowFrames * allBins * 2)
    , values(windowFrames * cqtBins)
{
}

void FrontEnd::transformOctave(std::span<const float> signal, std::size_t octave)
{
    const auto last = static_cast<std::ptrdiff_t>(signal.size()) - 1;
    padded.resize(signal.size() + (2 * reflectPadding));
    for (std::size_t i = 0; i < padded.size(); ++i)
    {
        std::ptrdiff_t index = static_cast<std::ptrdiff_t>(i) - static_cast<std::ptrdiff_t>(reflectPadding);
        if (index < 0)
            index = -index;
        else if (index > last)
            index = (2 * last) - index;
        padded[i] = signal[static_cast<std::size_t>(index)];
    }
    const std::size_t hop = topHop >> octave;
    const std::size_t firstBin = (octaves - 1 - octave) * binsPerOctave; // the lowest octave comes first
    for (std::size_t frame = 0; frame < windowFrames; ++frame)
    {
        const float* source = padded.data() + (frame * hop);
        float* out = complexBins.data() + (((frame * allBins) + firstBin) * 2);
        for (std::size_t bin = 0; bin < binsPerOctave; ++bin)
        {
            const std::size_t kernel = bin * cqtKernelLength;
            out[bin * 2] = dot(weights->cqtReal.data() + kernel, source) + weights->cqtRealBias[bin];
            out[(bin * 2) + 1] = -(dot(weights->cqtImaginary.data() + kernel, source) + weights->cqtImaginaryBias[bin]);
        }
    }
}

void FrontEnd::decimate(std::span<const float> signal, std::vector<float>& halved)
{
    padded.assign(signal.size() + (2 * decimationPadding), 0.0f);
    std::ranges::copy(signal, padded.begin() + static_cast<std::ptrdiff_t>(decimationPadding));
    halved.resize(((padded.size() - cqtKernelLength) / 2) + 1);
    for (std::size_t i = 0; i < halved.size(); ++i)
        halved[i] = dot(weights->lowpass.data(), padded.data() + (2 * i)) + weights->lowpassBias;
}

void FrontEnd::run(std::span<const float> window, std::span<float> harmonics, FrontEndStages* stages)
{
    std::span<const float> signal = window;
    for (std::size_t octave = 0; octave < octaves; ++octave)
    {
        transformOctave(signal, octave);
        if (octave + 1 == octaves)
            break;
        auto& next = octaveSignals[octave % 2];
        decimate(signal, next);
        if (stages != nullptr)
            stages->downsampled[octave] = next;
        signal = next;
    }

    for (std::size_t frame = 0; frame < windowFrames; ++frame)
    {
        for (std::size_t bin = 0; bin < cqtBins; ++bin)
        {
            const std::size_t source = ((frame * allBins) + bin + droppedBins) * 2;
            const float real = complexBins[source] * weights->binScale[bin];
            const float imaginary = complexBins[source + 1] * weights->binScale[bin];
            values[(frame * cqtBins) + bin] = std::sqrt((real * real) + (imaginary * imaginary));
        }
    }
    if (stages != nullptr)
    {
        stages->cqtComplex = complexBins;
        stages->cqt = values;
    }

    normaliseLog(values, *weights);
    if (stages != nullptr)
        stages->log = values;
    batchNormalise(values, *weights);
    if (stages != nullptr)
        stages->batchNorm = values;
    stackHarmonics(values, harmonics);
}

void normaliseLog(std::span<float> values, const ModelWeights& weights)
{
    float lowest = std::numeric_limits<float>::infinity();
    for (float& value : values)
    {
        value = (std::log((value * value) + weights.logEpsilon) * weights.logToBase10) * weights.logFactor;
        lowest = std::min(lowest, value);
    }
    float highest = -std::numeric_limits<float>::infinity();
    for (float& value : values)
    {
        value -= lowest;
        highest = std::max(highest, value);
    }
    for (float& value : values)
        value = highest == 0.0f ? 0.0f : value / highest;
}

void batchNormalise(std::span<float> values, const ModelWeights& weights)
{
    for (float& value : values)
        value = (value * weights.normScale) + weights.normOffset;
}

void stackHarmonics(std::span<const float> values, std::span<float> harmonics)
{
    for (std::size_t channel = 0; channel < harmonicCount; ++channel)
    {
        for (std::size_t frame = 0; frame < windowFrames; ++frame)
        {
            float* out = harmonics.data() + (((channel * windowFrames) + frame) * stackedBins);
            const float* row = values.data() + (frame * cqtBins);
            for (std::size_t bin = 0; bin < stackedBins; ++bin)
            {
                const std::ptrdiff_t source = static_cast<std::ptrdiff_t>(bin) + harmonicShifts[channel];
                out[bin] = source >= 0 && std::cmp_less(source, cqtBins) ? row[static_cast<std::size_t>(source)] : 0.0f;
            }
        }
    }
}
} // namespace sideman::engine::transcribe
