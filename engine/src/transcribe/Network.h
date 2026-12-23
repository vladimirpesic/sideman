#pragma once

#include "transcribe/Weights.h"

#include <cstddef>
#include <span>
#include <vector>

namespace sideman::engine::transcribe
{
// One window's activation maps, frame-major: contour windowFrames × 264, note and onset windowFrames × 88.
struct WindowMaps
{
    std::vector<float> contour;
    std::vector<float> note;
    std::vector<float> onset;
};

// The network of plan §8.10.3 on one window's harmonic stack (harmonicCount × windowFrames × stackedBins), as the
// reference graph computes it: contour = sigmoid(conv 1×5×5 (ReLU(conv 8×3×39 (stack)))); note = sigmoid(conv
// 1×7×3 (ReLU(conv 32×7×7, stride 3 (contour)))); onset = sigmoid(conv 1×3×3 ([note, ReLU(conv 32×5×5, stride 3
// (stack))])). Direct convolutions with contiguous inner loops over bins, so that they vectorise.
class Network
{
public:
    explicit Network(const ModelWeights& weights);

    void run(std::span<const float> harmonics, WindowMaps& maps);

private:
    const ModelWeights* weights;
    std::vector<float> planes;          // the padded input of the current convolution
    std::vector<std::size_t> offsets;   // where each of its taps reads
    std::vector<float> contourFeatures; // 8 × windowFrames × 264
    std::vector<float> noteFeatures;    // 32 × windowFrames × 88
    std::vector<float> onsetInput;      // 33 × windowFrames × 88: the note map, then the onset features
};
} // namespace sideman::engine::transcribe
