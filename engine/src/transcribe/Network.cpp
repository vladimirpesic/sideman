#include "transcribe/Network.h"

#include "transcribe/FrontEnd.h"
#include "transcribe/NoteCreation.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sideman::engine::transcribe
{
namespace
{
struct Plane
{
    std::size_t height = 0; // rows of the input
    std::size_t width = 0;  // columns of the input
};

// The input zero-padded and split into `stride` phase planes (columns p, p + stride, …), so that every kernel tap
// reads a contiguous run of the row.
struct PaddedInput
{
    std::size_t planeWidth = 0;
    std::size_t planeSize = 0;
};

PaddedInput pad(const Convolution& conv, std::span<const float> input, Plane in, std::size_t outWidth,
                std::vector<float>& planes)
{
    const std::size_t stride = conv.stride;
    const std::size_t paddedHeight = in.height + conv.height - 1;
    const std::size_t paddedWidth = ((outWidth - 1) * stride) + conv.width;
    const PaddedInput padded{.planeWidth = (paddedWidth + stride - 1) / stride,
                             .planeSize = paddedHeight * ((paddedWidth + stride - 1) / stride)};
    planes.assign(stride * conv.inputs * padded.planeSize, 0.0f);
    for (std::size_t c = 0; c < conv.inputs; ++c)
    {
        for (std::size_t row = 0; row < in.height; ++row)
        {
            const float* source = input.data() + (((c * in.height) + row) * in.width);
            const std::size_t paddedRow = row + conv.padTop;
            for (std::size_t column = 0; column < in.width; ++column)
            {
                const std::size_t paddedColumn = column + conv.padLeft;
                if (paddedColumn >= paddedWidth)
                    break; // beyond every output's reach
                const std::size_t plane = ((paddedColumn % stride) * conv.inputs) + c;
                planes[(plane * padded.planeSize) + (paddedRow * padded.planeWidth) + (paddedColumn / stride)] =
                    source[column];
            }
        }
    }
    return padded;
}

// out[o][t][x] = bias[o] + Σ w[o][c][kh][kw] · in[c][t + kh − padTop][x·stride + kw − padLeft], zero outside the
// input, for every row t of the input (same padding in time) and x < OutWidth. Each output row is summed in a local
// array of a fixed width (so that the inner loop vectorises without alias checks or a remainder), four taps per pass.
template <std::size_t OutWidth>
void convolve(const Convolution& conv, std::span<const float> input, Plane in, std::span<float> output,
              std::vector<float>& planes, std::vector<std::size_t>& offsets)
{
    const PaddedInput padded = pad(conv, input, in, OutWidth, planes);
    // Where each tap reads, relative to the output row's first padded row, in the weights' order (input, row, column).
    offsets.clear();
    offsets.reserve(conv.inputs * conv.height * conv.width);
    for (std::size_t c = 0; c < conv.inputs; ++c)
        for (std::size_t kh = 0; kh < conv.height; ++kh)
            for (std::size_t kw = 0; kw < conv.width; ++kw)
                offsets.push_back(((((kw % conv.stride) * conv.inputs) + c) * padded.planeSize)
                                  + (kh * padded.planeWidth) + (kw / conv.stride));
    constexpr std::size_t together = 4;
    const std::size_t taps = offsets.size();
    std::array<float, OutWidth> sum{};
    for (std::size_t o = 0; o < conv.outputs; ++o)
    {
        const float* weights = conv.weights.data() + (o * taps);
        for (std::size_t t = 0; t < in.height; ++t)
        {
            sum.fill(conv.bias[o]);
            const float* row = planes.data() + (t * padded.planeWidth);
            std::size_t i = 0;
            for (; i + together <= taps; i += together)
            {
                const float* a = row + offsets[i];
                const float* b = row + offsets[i + 1];
                const float* c = row + offsets[i + 2];
                const float* d = row + offsets[i + 3];
                const float wa = weights[i];
                const float wb = weights[i + 1];
                const float wc = weights[i + 2];
                const float wd = weights[i + 3];
                for (std::size_t x = 0; x < OutWidth; ++x)
                    sum[x] += ((wa * a[x]) + (wb * b[x])) + ((wc * c[x]) + (wd * d[x]));
            }
            for (; i < taps; ++i)
            {
                const float* a = row + offsets[i];
                const float wa = weights[i];
                for (std::size_t x = 0; x < OutWidth; ++x)
                    sum[x] += wa * a[x];
            }
            std::ranges::copy(sum, output.begin() + static_cast<std::ptrdiff_t>(((o * in.height) + t) * OutWidth));
        }
    }
}

void relu(std::span<float> values)
{
    for (float& value : values)
        value = std::max(value, 0.0f);
}

void sigmoid(std::span<float> values)
{
    for (float& value : values)
        value = 1.0f / (1.0f + std::exp(-value));
}
} // namespace

Network::Network(const ModelWeights& w)
    : weights(&w)
    , contourFeatures(w.contour.outputs * windowFrames * stackedBins)
    , noteFeatures(w.note.outputs * windowFrames * pitchCount)
    , onsetInput((w.onset.outputs + 1) * windowFrames * pitchCount)
{
}

void Network::run(std::span<const float> harmonics, WindowMaps& maps)
{
    const Plane stack{.height = windowFrames, .width = stackedBins};
    const Plane pitches{.height = windowFrames, .width = pitchCount};
    maps.contour.resize(windowFrames * stackedBins);
    maps.note.resize(windowFrames * pitchCount);
    maps.onset.resize(windowFrames * pitchCount);

    convolve<stackedBins>(weights->contour, harmonics, stack, contourFeatures, planes, offsets);
    relu(contourFeatures);
    convolve<stackedBins>(weights->contourReduced, contourFeatures, stack, maps.contour, planes, offsets);
    sigmoid(maps.contour);

    convolve<pitchCount>(weights->note, maps.contour, stack, noteFeatures, planes, offsets);
    relu(noteFeatures);
    convolve<pitchCount>(weights->noteReduced, noteFeatures, pitches, maps.note, planes, offsets);
    sigmoid(maps.note);

    const std::span<float> onsetFeatures = std::span(onsetInput).subspan(windowFrames * pitchCount);
    convolve<pitchCount>(weights->onset, harmonics, stack, onsetFeatures, planes, offsets);
    relu(onsetFeatures);
    std::ranges::copy(maps.note, onsetInput.begin());
    convolve<pitchCount>(weights->onsetReduced, onsetInput, pitches, maps.onset, planes, offsets);
    sigmoid(maps.onset);
}
} // namespace sideman::engine::transcribe
