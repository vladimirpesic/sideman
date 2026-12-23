#include "transcribe/Transcriber.h"

#include "transcribe/FrontEnd.h"
#include "transcribe/Network.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <system_error>
#include <thread>
#include <vector>

namespace sideman::engine::transcribe
{
namespace
{
constexpr std::size_t overlapFrames = 30;
constexpr std::size_t overlapSamples = overlapFrames * static_cast<std::size_t>(hop); // 7 680
constexpr std::size_t windowStep = windowSamples - overlapSamples;                    // 36 164
constexpr std::size_t leadingZeros = overlapSamples / 2;                              // 3 840
constexpr std::size_t edgeFrames = overlapFrames / 2;                                 // dropped on each side
constexpr std::size_t keptFrames = windowFrames - (2 * edgeFrames);                   // 142 per window
constexpr std::size_t framesPerSecond = 86; // basic-pitch's ANNOTATIONS_FPS, 22 050 // 256
constexpr std::size_t samplesPerSecond = 22'050;

// Window `index` of the zero-led signal, zero-padded past the end.
void fillWindow(std::span<const float> audio, std::size_t index, std::vector<float>& window)
{
    const std::size_t start = index * windowStep;
    for (std::size_t i = 0; i < windowSamples; ++i)
    {
        const std::size_t position = start + i;
        window[i] =
            position >= leadingZeros && position - leadingZeros < audio.size() ? audio[position - leadingZeros] : 0.0f;
    }
}

void copyRow(const std::vector<float>& source, std::size_t sourceRow, std::vector<float>& target, std::size_t targetRow,
             std::size_t width)
{
    const auto from = source.begin() + static_cast<std::ptrdiff_t>(sourceRow * width);
    std::copy(from, from + static_cast<std::ptrdiff_t>(width),
              target.begin() + static_cast<std::ptrdiff_t>(targetRow * width));
}

// The window's middle frames into the take's maps (frames past the take's end are dropped).
void store(const WindowMaps& maps, std::size_t index, Activations& out)
{
    for (std::size_t k = 0; k < keptFrames; ++k)
    {
        const std::size_t frame = (index * keptFrames) + k;
        if (frame >= out.frames)
            return;
        copyRow(maps.note, edgeFrames + k, out.note, frame, pitchCount);
        copyRow(maps.onset, edgeFrames + k, out.onset, frame, pitchCount);
        copyRow(maps.contour, edgeFrames + k, out.contour, frame, contourBins);
    }
}
} // namespace

std::size_t activationFrames(std::size_t samples)
{
    // As the reference computes it, in double precision: floor(samples · (86 / 22 050)).
    constexpr double framesPerSample = static_cast<double>(framesPerSecond) / static_cast<double>(samplesPerSecond);
    return static_cast<std::size_t>(std::floor(static_cast<double>(samples) * framesPerSample));
}

Result<Activations> computeActivations(std::span<const float> audio, const ModelWeights& weights,
                                       const std::function<bool()>& cancelled, unsigned threads)
{
    Activations out;
    out.frames = activationFrames(audio.size());
    out.note.assign(out.frames * pitchCount, 0.0f);
    out.onset.assign(out.frames * pitchCount, 0.0f);
    out.contour.assign(out.frames * contourBins, 0.0f);
    // basic-pitch also runs the windows whose frames the trim removes; their maps never reach the result.
    const std::size_t windows = (out.frames + keptFrames - 1) / keptFrames;

    std::atomic<std::size_t> next{0};
    std::atomic<bool> stopped{false};
    const auto work = [&]
    {
        FrontEnd frontEnd(weights);
        Network network(weights);
        std::vector<float> window(windowSamples);
        std::vector<float> harmonics(harmonicCount * windowFrames * stackedBins);
        WindowMaps maps;
        while (!stopped.load())
        {
            if (cancelled && cancelled())
            {
                stopped.store(true);
                return;
            }
            const std::size_t index = next.fetch_add(1);
            if (index >= windows)
                return;
            fillWindow(audio, index, window);
            frontEnd.run(window, harmonics);
            network.run(harmonics, maps);
            store(maps, index, out); // each window writes its own frames
        }
    };

    const unsigned wanted = threads == 0 ? std::max(1U, std::thread::hardware_concurrency()) : threads;
    const std::size_t count = std::min<std::size_t>(wanted, windows);
    std::vector<std::thread> helpers;
    for (std::size_t i = 1; i < count; ++i)
    {
        try
        {
            helpers.emplace_back(work);
        }
        catch (const std::system_error&)
        {
            break; // fewer threads; every window still runs
        }
    }
    work();
    for (auto& helper : helpers)
        helper.join();
    if (stopped.load())
        return makeError("cancelled", "The transcription was cancelled.");
    return out;
}
} // namespace sideman::engine::transcribe
