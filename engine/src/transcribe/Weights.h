#pragma once

#include "common/Result.h"

#include <cstddef>
#include <span>
#include <vector>

namespace sideman::engine::transcribe
{
inline constexpr std::size_t cqtKernelLength = 256; // taps of each constant-Q kernel and of the half-band filter
inline constexpr std::size_t binsPerOctave = 36;
inline constexpr std::size_t cqtBins = 309; // the bins the model keeps, from the lowest

// A 2-D convolution of the network ("same" padding in time; batch norms already folded into the weights by the
// export): weights [outputs][inputs][height][width], one bias per output, a stride across bins and the zero padding
// before the first row and column.
struct Convolution
{
    std::size_t outputs = 0;
    std::size_t inputs = 0;
    std::size_t height = 0;
    std::size_t width = 0;
    std::size_t stride = 1;
    std::size_t padTop = 0;
    std::size_t padLeft = 0;
    std::vector<float> weights;
    std::vector<float> bias;
};

// Every parameter of the Basic Pitch ICASSP 2022 model (plan §8.10.3), as exported to engine/transcribe/
// basic_pitch.weights in P8.1.
struct ModelWeights
{
    // The top octave's constant-Q kernels, binsPerOctave × cqtKernelLength; the graph negates the imaginary
    // convolution (bias included).
    std::vector<float> cqtReal;
    std::vector<float> cqtImaginary;
    std::vector<float> cqtRealBias;      // binsPerOctave
    std::vector<float> cqtImaginaryBias; // binsPerOctave
    std::vector<float> lowpass;          // cqtKernelLength taps of the filter applied before each octave's decimation
    float lowpassBias = 0.0f;
    std::vector<float> binScale; // cqtBins: each kept bin's scale before the magnitude

    // Normalised log: 10·log10(magnitude² + logEpsilon) as the graph computes it, ln(x)·logToBase10·logFactor.
    float logEpsilon = 0.0f;
    float logToBase10 = 0.0f;
    float logFactor = 0.0f;

    // The front end's batch norm on the normalised log.
    float normScale = 1.0f;
    float normOffset = 0.0f;

    Convolution contour;        // 8 × (3×39) on the harmonic stack, ReLU
    Convolution contourReduced; // 1 × (5×5), sigmoid: the contour map
    Convolution note;           // 32 × (7×7), stride 3, on the contour map, ReLU
    Convolution noteReduced;    // 1 × (7×3), sigmoid: the note map
    Convolution onset;          // 32 × (5×5), stride 3, on the harmonic stack, ReLU
    Convolution onsetReduced;   // 1 × (3×3) on the note map and the onset features, sigmoid: the onset map
};

// Reads a weights file: "SDMNWTS1", a little-endian uint32 length, the JSON index of the graph ({nodes, tensors}),
// then little-endian float32 tensors. Each parameter is found through the graph node that uses it (by the last
// ";"-separated part of the node's output name), and its shape and the node's attributes are checked against the
// architecture this port implements. Error "invalid_weights" when the file does not match.
Result<ModelWeights> parseWeights(std::span<const std::byte> file);

// The weights built into the engine (engine/transcribe/basic_pitch.weights, its SHA-256 checked when the build is
// configured), parsed on first use.
const Result<ModelWeights>& builtInWeights();
} // namespace sideman::engine::transcribe
