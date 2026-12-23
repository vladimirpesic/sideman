#pragma once

#include "transcribe/Weights.h"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace sideman::engine::transcribe
{
inline constexpr std::size_t windowSamples = 43'844; // 2 s at 22 050 Hz minus one hop
inline constexpr std::size_t windowFrames = 172;
inline constexpr std::size_t octaves = 9;
inline constexpr std::size_t harmonicCount = 8;
inline constexpr std::size_t stackedBins = 264; // the harmonic stack's bins (3 per semitone from A0)

// The front end's intermediate results for one window, kept when the parity tests ask for them (plan §10.2 T1).
struct FrontEndStages
{
    std::array<std::vector<float>, octaves - 1> downsampled; // octaves 1–8: the signal after each decimation
    std::vector<float> cqtComplex; // windowFrames × (octaves · binsPerOctave) × 2: real and negated imaginary parts
    std::vector<float> cqt;        // windowFrames × cqtBins: scaled magnitude
    std::vector<float> log;        // windowFrames × cqtBins: normalised log
    std::vector<float> batchNorm;  // windowFrames × cqtBins
};

// The front end's later stages, each as the reference graph computes it (the parity tests feed each the reference's
// previous stage). In place over windowFrames × cqtBins values: the scaled magnitude becomes 10·log10(power +
// logEpsilon) less its minimum, divided by its maximum (0 where the maximum is 0).
void normaliseLog(std::span<float> values, const ModelWeights& weights);

// In place: the batch norm's scale and offset.
void batchNormalise(std::span<float> values, const ModelWeights& weights);

// The harmonic stack (harmonicCount × windowFrames × stackedBins) of the batch-normalised windowFrames × cqtBins
// values: harmonics 0.5, 1, 2, … 7 as shifts of round(36·log2 h) bins, zero where a shift leaves the bins.
void stackHarmonics(std::span<const float> values, std::span<float> harmonics);

// The model's front end for one window of windowSamples mono samples at 22 050 Hz, as the reference graph computes it
// (plan §8.10.3): a constant-Q transform equivalent to nnAudio's CQT2010v2 (the top octave's 36 kernels applied every
// 256 samples to the reflect-padded signal, then to the signal halved by the half-band filter for each lower octave,
// 9 octaves, the lowest 309 bins of the 324 kept, each scaled), its magnitude, then normaliseLog, batchNormalise and
// stackHarmonics.
class FrontEnd
{
public:
    explicit FrontEnd(const ModelWeights& weights);

    // Writes the harmonic stack as harmonicCount × windowFrames × stackedBins (channel, frame, bin) into `harmonics`;
    // fills `stages` when it is given.
    void run(std::span<const float> window, std::span<float> harmonics, FrontEndStages* stages = nullptr);

private:
    void transformOctave(std::span<const float> signal, std::size_t octave);
    void decimate(std::span<const float> signal, std::vector<float>& halved);

    const ModelWeights* weights;
    std::vector<float> padded;
    std::array<std::vector<float>, 2> octaveSignals;
    std::vector<float> complexBins; // windowFrames × octaves·binsPerOctave × 2
    std::vector<float> values;      // windowFrames × cqtBins
};
} // namespace sideman::engine::transcribe
