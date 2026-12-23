#include "transcribe/NoteCreation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <ranges>
#include <utility>

namespace sideman::engine::transcribe
{
namespace
{
constexpr std::size_t maximumPitchIndex = pitchCount - 1;
constexpr int binsPerSemitone = 3;
constexpr double baseFrequency = 27.5; // A0
constexpr int bendTolerance = 25;      // contour bins either side of the note
constexpr double bendDeviation = 5.0;  // the Gaussian's standard deviation, in bins
constexpr std::size_t windowFrames = 172;
constexpr double windowSamples = 43'844.0;
constexpr double windowTimeCorrection = 0.0018;

// A map of frames × columns, row-major.
struct Map
{
    std::size_t frames = 0;
    std::size_t columns = 0;
    std::vector<float> values;

    float& at(std::size_t frame, std::size_t column) { return values[(frame * columns) + column]; }

    [[nodiscard]] float at(std::size_t frame, std::size_t column) const { return values[(frame * columns) + column]; }
};

// get_infered_onsets: onsets where the note activation rises over two frames, scaled to the onset map's maximum.
Map inferOnsets(const Map& onsets, const Map& frames)
{
    constexpr std::size_t differences = 2;
    Map rise{.frames = frames.frames, .columns = frames.columns, .values = std::vector<float>(frames.values.size())};
    float riseMaximum = 0.0f;
    for (std::size_t f = 0; f < frames.frames; ++f)
    {
        for (std::size_t c = 0; c < frames.columns; ++c)
        {
            float smallest = std::numeric_limits<float>::max();
            for (std::size_t n = 1; n <= differences; ++n)
            {
                const float before = f >= n ? frames.at(f - n, c) : 0.0f;
                smallest = std::min(smallest, frames.at(f, c) - before);
            }
            const float value = f < differences ? 0.0f : std::max(0.0f, smallest);
            rise.at(f, c) = value;
            riseMaximum = std::max(riseMaximum, value);
        }
    }
    const float onsetMaximum = *std::ranges::max_element(onsets.values);
    Map combined = onsets;
    for (std::size_t i = 0; i < combined.values.size(); ++i)
    {
        const float scaled = riseMaximum > 0.0f ? onsetMaximum * rise.values[i] / riseMaximum : 0.0f;
        combined.values[i] = std::max(combined.values[i], scaled);
    }
    return combined;
}

// Clears a note's pitch and its neighbours over its frames.
void clearAround(Map& energy, std::size_t frame, std::size_t pitch)
{
    energy.at(frame, pitch) = 0.0f;
    if (pitch < maximumPitchIndex)
        energy.at(frame, pitch + 1) = 0.0f;
    if (pitch > 0)
        energy.at(frame, pitch - 1) = 0.0f;
}

float meanOver(const Map& frames, std::size_t start, std::size_t end, std::size_t pitch)
{
    double sum = 0.0;
    for (std::size_t f = start; f < end; ++f)
        sum += static_cast<double>(frames.at(f, pitch));
    return end > start ? static_cast<float>(sum / static_cast<double>(end - start)) : 0.0f;
}

// The notes that start at onset peaks, from the last onset backwards.
void notesFromOnsets(const Map& onsets, const Map& frames, Map& energy, const NoteSettings& settings,
                     std::vector<NoteEvent>& notes)
{
    // Relative maxima in time (scipy's argrelmax with clipped ends: the first and last frame never peak).
    std::vector<std::pair<std::size_t, std::size_t>> peaks;
    for (std::size_t f = 1; f + 1 < onsets.frames; ++f)
    {
        for (std::size_t p = 0; p < onsets.columns; ++p)
        {
            const float value = onsets.at(f, p);
            if (value > onsets.at(f - 1, p) && value > onsets.at(f + 1, p) && value >= settings.onsetThreshold)
                peaks.emplace_back(f, p);
        }
    }
    const auto count = frames.frames;
    for (const auto& [start, pitch] : peaks | std::views::reverse)
    {
        if (start >= count - 1)
            continue;
        std::size_t i = start + 1;
        int quiet = 0;
        while (i < count - 1 && quiet < settings.energyTolerance)
        {
            quiet = energy.at(i, pitch) < settings.frameThreshold ? quiet + 1 : 0;
            ++i;
        }
        i -= static_cast<std::size_t>(quiet);
        if (std::cmp_less_equal(i - start, settings.minimumFrames))
            continue;
        for (std::size_t f = start; f < i; ++f)
            clearAround(energy, f, pitch);
        notes.push_back({.startFrame = start,
                         .endFrame = i,
                         .pitch = static_cast<int>(pitch) + lowestMidi,
                         .amplitude = meanOver(frames, start, i, pitch),
                         .bends = {}});
    }
}

// The melodia trick: the strongest remaining energy, followed forwards and backwards.
void notesFromEnergy(const Map& frames, Map& energy, const NoteSettings& settings, std::vector<NoteEvent>& notes)
{
    const auto count = frames.frames;
    for (;;)
    {
        const auto strongest = std::ranges::max_element(energy.values);
        if (strongest == energy.values.end() || *strongest <= settings.frameThreshold)
            return;
        const auto index = static_cast<std::size_t>(strongest - energy.values.begin());
        const std::size_t middle = index / energy.columns;
        const std::size_t pitch = index % energy.columns;
        energy.at(middle, pitch) = 0.0f;
        std::size_t i = middle + 1;
        int quiet = 0;
        while (i < count - 1 && quiet < settings.energyTolerance)
        {
            quiet = energy.at(i, pitch) < settings.frameThreshold ? quiet + 1 : 0;
            clearAround(energy, i, pitch);
            ++i;
        }
        const auto end = static_cast<std::ptrdiff_t>(i) - 1 - quiet;
        auto j = static_cast<std::ptrdiff_t>(middle) - 1;
        quiet = 0;
        while (j > 0 && quiet < settings.energyTolerance)
        {
            const auto frame = static_cast<std::size_t>(j);
            quiet = energy.at(frame, pitch) < settings.frameThreshold ? quiet + 1 : 0;
            clearAround(energy, frame, pitch);
            --j;
        }
        const auto start = j + 1 + quiet;
        if (end - start <= settings.minimumFrames)
            continue;
        notes.push_back(
            {.startFrame = static_cast<std::size_t>(start),
             .endFrame = static_cast<std::size_t>(end),
             .pitch = static_cast<int>(pitch) + lowestMidi,
             .amplitude = meanOver(frames, static_cast<std::size_t>(start), static_cast<std::size_t>(end), pitch),
             .bends = {}});
    }
}

// get_pitch_bends: per frame, the contour bin of most weight near the note's own bin, in thirds of a semitone.
void addBends(const Activations& activations, std::vector<NoteEvent>& notes)
{
    constexpr int windowLength = (2 * bendTolerance) + 1;
    std::array<double, windowLength> gaussian{};
    for (int n = 0; n < windowLength; ++n)
    {
        const double x = (n - ((windowLength - 1) / 2.0)) / bendDeviation;
        gaussian[static_cast<std::size_t>(n)] = std::exp(-0.5 * x * x);
    }
    constexpr int bins = static_cast<int>(contourBins);
    for (auto& note : notes)
    {
        const double hertz = 440.0 * std::pow(2.0, (note.pitch - 69) / 12.0);
        const int bin = static_cast<int>(std::lround(12.0 * binsPerSemitone * std::log2(hertz / baseFrequency)));
        const int from = std::max(bin - bendTolerance, 0);
        const int to = std::min(bins, bin + bendTolerance + 1);
        const int windowFrom = std::max(0, bendTolerance - bin);
        const int shift = bendTolerance - windowFrom;
        for (std::size_t f = note.startFrame; f < note.endFrame; ++f)
        {
            int best = 0;
            double bestValue = -1.0;
            for (int b = from; b < to; ++b)
            {
                const double value =
                    static_cast<double>(activations.contour[(f * contourBins) + static_cast<std::size_t>(b)])
                    * gaussian.at(static_cast<std::size_t>(windowFrom) + static_cast<std::size_t>(b - from));
                if (value > bestValue)
                {
                    bestValue = value;
                    best = b - from;
                }
            }
            note.bends.push_back(best - shift);
        }
    }
}
} // namespace

std::vector<NoteEvent> createNotes(const Activations& activations, const NoteSettings& settings)
{
    std::vector<NoteEvent> notes;
    if (activations.frames < 2)
        return notes;
    Map frames{.frames = activations.frames, .columns = pitchCount, .values = activations.note};
    Map onsets{.frames = activations.frames, .columns = pitchCount, .values = activations.onset};
    // The profile's pitch range (basic-pitch's constrain_frequency).
    for (std::size_t f = 0; f < frames.frames; ++f)
    {
        for (std::size_t p = 0; p < pitchCount; ++p)
        {
            const int pitch = static_cast<int>(p) + lowestMidi;
            if (pitch < settings.lowestPitch || pitch > settings.highestPitch)
            {
                frames.at(f, p) = 0.0f;
                onsets.at(f, p) = 0.0f;
            }
        }
    }
    if (settings.inferOnsets)
        onsets = inferOnsets(onsets, frames);
    Map energy = frames;
    notesFromOnsets(onsets, frames, energy, settings, notes);
    if (settings.melodiaTrick)
        notesFromEnergy(frames, energy, settings, notes);
    addBends(activations, notes);
    return notes;
}

double frameToSeconds(std::size_t frame)
{
    const double original = static_cast<double>(frame) * hop / sampleRate;
    const double window = std::floor(static_cast<double>(frame) / static_cast<double>(windowFrames));
    const double offset =
        ((hop / sampleRate) * (static_cast<double>(windowFrames) - (windowSamples / hop))) + windowTimeCorrection;
    return original - (offset * window);
}
} // namespace sideman::engine::transcribe
