#include "audio/KeyEstimator.h"

#include "audio/Resampler.h"
#include "common/Json.h"

#include <signalsmith-linear/fft.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <numeric>
#include <utility>

namespace sideman::engine
{
namespace
{
using notation::Key;
using notation::PitchClassProfile;

// Plan §8.11 audio chroma.
constexpr int analysisRate = 22'050;
constexpr std::size_t windowSize = 8192; // ≈ 372 ms
constexpr std::size_t hopSize = 2048;    // ≈ 93 ms
constexpr std::size_t medianLength = 17; // harmonic–percussive separation, frames and bins
constexpr double maxSeconds = 240.0;
constexpr double tuningLow = 100.0;
constexpr double tuningHigh = 2000.0;
constexpr double chromaLow = 55.0;
constexpr double chromaHigh = 5000.0;
constexpr double bassLow = 50.0;
constexpr double bassHigh = 250.0;
// 12·log2(h) for h = 1…8: how many semitones the h-th harmonic lies above its fundamental.
constexpr std::array<double, 8> harmonicOffsets{
    0.0, 12.0, 19.019550008653873, 24.0, 27.863137138648348, 31.019550008653873, 33.688259064691245, 36.0};
constexpr double harmonicDecay = 0.6;
constexpr double spreadSemitones = 2.0 / 3.0;
constexpr double energyGateDb = -40.0;
constexpr double peakFloor = 1e-3;   // −60 dB
constexpr double maxNoteShare = 0.7; // MIDI notes weigh at most this much (plan §8.11)
constexpr int bassNoteLimit = 52;    // notes below it feed the bass profile
constexpr double barsPerWindow = 4.0;
constexpr double unknownWindowSeconds = 8.0;
constexpr double mainKeyCoverage = 0.8; // below it the section changes key

struct Spectrogram
{
    std::size_t frames = 0;
    std::size_t bins = 0;
    std::vector<float> magnitudes; // frame-major

    [[nodiscard]] float at(std::size_t frame, std::size_t bin) const { return magnitudes[(frame * bins) + bin]; }
};

std::vector<float> monoAtAnalysisRate(const AudioBuffer& song)
{
    AudioBuffer mono{.sampleRate = song.sampleRate, .channels = 1, .samples = {}};
    const auto frames =
        std::min(static_cast<std::size_t>(song.frames()), static_cast<std::size_t>(maxSeconds * song.sampleRate));
    const auto channels = static_cast<std::size_t>(std::max(song.channels, 1));
    mono.samples.resize(frames);
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        float sum = 0.0F;
        for (std::size_t channel = 0; channel < channels; ++channel)
            sum += song.samples[(frame * channels) + channel];
        mono.samples[frame] = sum / static_cast<float>(channels);
    }
    if (mono.sampleRate <= 0 || mono.samples.empty())
        return {};
    auto converted = resample(mono, analysisRate, ResampleQuality::analysis);
    return converted.ok() ? std::move(converted.value().samples) : std::vector<float>{};
}

Spectrogram spectrogram(const std::vector<float>& signal)
{
    Spectrogram result;
    result.bins = static_cast<std::size_t>(std::ceil(chromaHigh * windowSize / analysisRate)) + 2;
    if (signal.size() < windowSize)
        return result;
    result.frames = ((signal.size() - windowSize) / hopSize) + 1;
    result.magnitudes.resize(result.frames * result.bins);
    std::vector<float> window(windowSize);
    for (std::size_t i = 0; i < windowSize; ++i)
        window[i] =
            static_cast<float>(0.5 - (0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / windowSize)));
    signalsmith::linear::RealFFT<float> fft(windowSize);
    std::vector<float> frame(windowSize);
    std::vector<std::complex<float>> spectrum(windowSize / 2);
    for (std::size_t index = 0; index < result.frames; ++index)
    {
        const auto start = index * hopSize;
        for (std::size_t i = 0; i < windowSize; ++i)
            frame[i] = signal[start + i] * window[i];
        fft.fft(frame.data(), spectrum.data());
        for (std::size_t bin = 0; bin < result.bins; ++bin)
            result.magnitudes[(index * result.bins) + bin] = std::abs(spectrum[bin]);
    }
    return result;
}

// A running median over a window of `medianLength` values centred on each position (truncated at the ends), kept as a
// small sorted array: one insertion and one removal per step.
class RunningMedian
{
public:
    void clear() { size = 0; }

    void add(float value)
    {
        auto* const end = window.data() + size;
        auto* const at = std::upper_bound(window.data(), end, value);
        std::copy_backward(at, end, end + 1);
        *at = value;
        ++size;
    }

    void remove(float value)
    {
        auto* const end = window.data() + size;
        auto* const at = std::lower_bound(window.data(), end, value);
        std::copy(at + 1, end, at);
        --size;
    }

    [[nodiscard]] float median() const { return window[size / 2]; }

private:
    std::array<float, medianLength + 1> window{};
    std::size_t size = 0;
};

// The median-filtered sequence of `count` values read every `stride` from `values`.
void medianFilter(const float* values, std::size_t count, std::size_t stride, std::vector<float>& out)
{
    constexpr std::size_t half = medianLength / 2;
    out.resize(count);
    RunningMedian running;
    for (std::size_t i = 0; i < std::min(half, count); ++i)
        running.add(values[i * stride]);
    for (std::size_t i = 0; i < count; ++i)
    {
        if (i + half < count)
            running.add(values[(i + half) * stride]);
        if (i > half)
            running.remove(values[(i - half - 1) * stride]);
        out[i] = running.median();
    }
}

// Harmonic–percussive separation by median filtering with soft masks of power 2 (plan §8.11 step 3): the harmonic
// part of the spectrogram.
Spectrogram harmonicPart(const Spectrogram& full)
{
    Spectrogram harmonic = full;
    std::vector<float> alongTime(full.frames * full.bins);
    std::vector<float> filtered;
    for (std::size_t bin = 0; bin < full.bins; ++bin)
    {
        medianFilter(full.magnitudes.data() + bin, full.frames, full.bins, filtered);
        for (std::size_t frame = 0; frame < full.frames; ++frame)
            alongTime[(frame * full.bins) + bin] = filtered[frame];
    }
    for (std::size_t frame = 0; frame < full.frames; ++frame)
    {
        medianFilter(full.magnitudes.data() + (frame * full.bins), full.bins, 1, filtered);
        for (std::size_t bin = 0; bin < full.bins; ++bin)
        {
            const float h = alongTime[(frame * full.bins) + bin];
            const float p = filtered[bin];
            const float h2 = h * h;
            const float p2 = p * p;
            const float mask = (h2 + p2) > 0.0F ? h2 / (h2 + p2) : 0.0F;
            harmonic.magnitudes[(frame * full.bins) + bin] *= mask;
        }
    }
    return harmonic;
}

struct Peak
{
    double frequency = 0.0;
    double magnitude = 0.0;
};

// Local maxima of one frame between `low` and `high` Hz, placed by parabolic interpolation of their log magnitudes;
// peaks more than 60 dB below the frame's strongest carry no weight and are left out.
std::vector<Peak> peaksOf(const Spectrogram& spectrum, std::size_t frame, double low, double high)
{
    std::vector<Peak> peaks;
    float strongest = 0.0F;
    for (std::size_t bin = 0; bin < spectrum.bins; ++bin)
        strongest = std::max(strongest, spectrum.at(frame, bin));
    const double floor = static_cast<double>(strongest) * peakFloor;
    const double binHz = static_cast<double>(analysisRate) / windowSize;
    const auto first = std::max<std::size_t>(1, static_cast<std::size_t>(low / binHz));
    const auto last = std::min(spectrum.bins - 2, static_cast<std::size_t>(high / binHz) + 1);
    for (std::size_t bin = first; bin <= last; ++bin)
    {
        const auto centre = static_cast<double>(spectrum.at(frame, bin));
        const auto before = static_cast<double>(spectrum.at(frame, bin - 1));
        const auto after = static_cast<double>(spectrum.at(frame, bin + 1));
        if (centre <= floor || centre <= before || centre < after)
            continue;
        const double a = std::log(before + 1e-12);
        const double b = std::log(centre);
        const double c = std::log(after + 1e-12);
        const double curvature = a - (2.0 * b) + c;
        const double offset = curvature < 0.0 ? std::clamp(0.5 * (a - c) / curvature, -0.5, 0.5) : 0.0;
        const double frequency = (static_cast<double>(bin) + offset) * binHz;
        if (frequency >= low && frequency <= high)
            peaks.push_back({.frequency = frequency, .magnitude = std::exp(b - (0.25 * (a - c) * offset))});
    }
    return peaks;
}

double framesEnergy(const Spectrogram& spectrum, std::size_t frame)
{
    double energy = 0.0;
    for (std::size_t bin = 0; bin < spectrum.bins; ++bin)
        energy += static_cast<double>(spectrum.at(frame, bin)) * static_cast<double>(spectrum.at(frame, bin));
    return energy;
}

// Plan §8.11 step 4: the deviation from A4 = 440 Hz equal temperament, the magnitude-weighted circular mean of the
// peaks' deviations, in cents.
double tuningOf(const Spectrogram& harmonic, const std::vector<std::size_t>& frames)
{
    double x = 0.0;
    double y = 0.0;
    for (const auto frame : frames)
    {
        for (const auto& peak : peaksOf(harmonic, frame, tuningLow, tuningHigh))
        {
            const double cents = 1200.0 * std::log2(peak.frequency / 440.0);
            const double deviation = cents - (100.0 * std::round(cents / 100.0));
            const double angle = 2.0 * std::numbers::pi * deviation / 100.0;
            x += peak.magnitude * std::cos(angle);
            y += peak.magnitude * std::sin(angle);
        }
    }
    if (x == 0.0 && y == 0.0)
        return 0.0;
    return std::atan2(y, x) * 100.0 / (2.0 * std::numbers::pi);
}

// Spreads a pitch (in semitones, any octave) over the pitch classes within 2/3 of a semitone with a cos² window: the
// two classes either side of it are the only ones that can be that close.
void addPitch(PitchClassProfile& profile, double semitones, double weight)
{
    const double pitchClass = std::fmod(std::fmod(semitones, 12.0) + 12.0, 12.0);
    const auto below = static_cast<int>(std::floor(pitchClass));
    for (const int pc : {below, below + 1})
    {
        const double distance = pitchClass - pc;
        if (std::abs(distance) >= spreadSemitones)
            continue;
        const double shape = std::cos(std::numbers::pi / 2.0 * distance / spreadSemitones);
        profile[static_cast<std::size_t>(pc % 12)] += weight * shape * shape;
    }
}

void normaliseToMaximum(PitchClassProfile& profile)
{
    const double maximum = *std::ranges::max_element(profile);
    if (maximum > 0.0)
    {
        for (auto& value : profile)
            value /= maximum;
    }
}

void normaliseToUnitLength(PitchClassProfile& profile)
{
    const double length = std::sqrt(std::inner_product(profile.begin(), profile.end(), profile.begin(), 0.0));
    if (length > 0.0)
    {
        for (auto& value : profile)
            value /= length;
    }
}

bool isZero(const PitchClassProfile& profile)
{
    return std::ranges::all_of(profile, [](double value) { return value == 0.0; });
}

// The harmonic and bass pitch-class profiles of every frame that is loud enough (plan §8.11 steps 5–6).
struct FrameProfiles
{
    std::vector<double> times; // frame centres in seconds
    std::vector<PitchClassProfile> chroma;
    std::vector<PitchClassProfile> bass;
    double tuningCents = 0.0;
};

FrameProfiles frameProfiles(const AudioBuffer& song)
{
    FrameProfiles result;
    const auto signal = monoAtAnalysisRate(song);
    const auto full = spectrogram(signal);
    if (full.frames == 0)
        return result;
    const auto harmonic = harmonicPart(full);

    std::vector<double> energies(harmonic.frames);
    for (std::size_t frame = 0; frame < harmonic.frames; ++frame)
        energies[frame] = framesEnergy(harmonic, frame);
    double loudest = 0.0;
    for (const auto energy : energies)
        loudest = std::max(loudest, energy);
    if (loudest <= 0.0)
        return result;
    std::vector<std::size_t> kept;
    for (std::size_t frame = 0; frame < harmonic.frames; ++frame)
    {
        if (energies[frame] >= loudest * std::pow(10.0, energyGateDb / 10.0))
            kept.push_back(frame);
    }
    result.tuningCents = tuningOf(harmonic, kept);
    const double reference = 440.0 * std::pow(2.0, result.tuningCents / 1200.0);
    for (const auto frame : kept)
    {
        PitchClassProfile chroma{};
        const auto peaks = peaksOf(harmonic, frame, bassLow, chromaHigh);
        for (const auto& peak : peaks)
        {
            if (peak.frequency < chromaLow)
                continue;
            // The peak's pitch, and its fundamental candidates f/h an octave-and-a-bit lower each.
            const double pitch = (12.0 * std::log2(peak.frequency / reference)) + 69.0;
            double weight = peak.magnitude;
            for (std::size_t h = 0; h < harmonicOffsets.size(); ++h, weight *= harmonicDecay)
                addPitch(chroma, pitch - harmonicOffsets[h], weight);
        }
        PitchClassProfile bass{};
        for (const auto& peak : peaks)
        {
            if (peak.frequency <= bassHigh)
                addPitch(bass, (12.0 * std::log2(peak.frequency / reference)) + 69.0, peak.magnitude);
        }
        normaliseToMaximum(chroma);
        normaliseToMaximum(bass);
        result.times.push_back((static_cast<double>(frame * hopSize) + (windowSize / 2.0)) / analysisRate);
        result.chroma.push_back(chroma);
        result.bass.push_back(bass);
    }
    return result;
}

// The mean of the frame profiles whose centres lie in [from, to), unit length; both zero when none does.
std::pair<PitchClassProfile, PitchClassProfile> meanProfiles(const FrameProfiles& frames, double from, double to)
{
    PitchClassProfile chroma{};
    PitchClassProfile bass{};
    for (std::size_t i = 0; i < frames.times.size(); ++i)
    {
        if (frames.times[i] < from || frames.times[i] >= to)
            continue;
        for (std::size_t pc = 0; pc < 12; ++pc)
        {
            chroma[pc] += frames.chroma[i][pc];
            bass[pc] += frames.bass[i][pc];
        }
    }
    normaliseToUnitLength(chroma);
    normaliseToUnitLength(bass);
    return {chroma, bass};
}

// The notes' profiles in [from, to) and the seconds they cover there (plan §8.11 MIDI notes).
struct NoteProfiles
{
    PitchClassProfile chroma{};
    PitchClassProfile bass{};
    double coveredSeconds = 0.0;
};

NoteProfiles noteProfiles(const std::vector<NoteEvent>& notes, double from, double to)
{
    NoteProfiles result;
    std::vector<std::pair<double, double>> spans;
    for (const auto& note : notes)
    {
        const double start = std::max(note.startSeconds, from);
        const double end = std::min(note.endSeconds, to);
        if (end <= start)
            continue;
        const double weight = (end - start) * std::clamp(note.velocity, 1, 127);
        result.chroma[static_cast<std::size_t>(((note.pitch % 12) + 12) % 12)] += weight;
        if (note.pitch < bassNoteLimit)
            result.bass[static_cast<std::size_t>(((note.pitch % 12) + 12) % 12)] += weight;
        spans.emplace_back(start, end);
    }
    std::ranges::sort(spans);
    double reach = from;
    for (const auto& [start, end] : spans)
    {
        result.coveredSeconds += std::max(0.0, end - std::max(start, reach));
        reach = std::max(reach, end);
    }
    normaliseToUnitLength(result.chroma);
    normaliseToUnitLength(result.bass);
    return result;
}

// Audio and note profiles combined as (1 − a)·audio + a·notes, a = min(0.7, covered ÷ length).
std::pair<PitchClassProfile, PitchClassProfile> combined(const std::pair<PitchClassProfile, PitchClassProfile>& audio,
                                                         const NoteProfiles& notes, double length)
{
    if (notes.coveredSeconds <= 0.0 || length <= 0.0)
        return audio;
    const double share = isZero(audio.first) ? 1.0 : std::min(maxNoteShare, notes.coveredSeconds / length);
    std::pair<PitchClassProfile, PitchClassProfile> result{};
    for (std::size_t pc = 0; pc < 12; ++pc)
    {
        result.first[pc] = ((1.0 - share) * audio.first[pc]) + (share * notes.chroma[pc]);
        result.second[pc] = ((1.0 - share) * audio.second[pc]) + (share * notes.bass[pc]);
    }
    return result;
}

notation::KeyRanking rank(const std::pair<PitchClassProfile, PitchClassProfile>& profiles,
                          const KeyEstimatorSettings& settings)
{
    const auto* bass = isZero(profiles.second) ? nullptr : &profiles.second;
    return notation::rankKeys(profiles.first, bass, settings.profiles, settings.bassWeight);
}

int keyIndex(Key key)
{
    return key.tonic + (key.minor ? 12 : 0);
}

Key keyAt(int index)
{
    return Key{.tonic = index % 12, .minor = index >= 12};
}

// Viterbi over the 24 keys: the path with the highest total score less `penalty` for every change of key.
std::vector<int> bestPath(const std::vector<std::array<double, 24>>& scores, double penalty)
{
    if (scores.empty())
        return {};
    // Copied element by element (GCC 13's optimiser reads a copy-constructed vector as possibly null).
    std::vector<std::array<double, 24>> total(scores.size());
    for (std::size_t w = 0; w < scores.size(); ++w)
        total[w] = scores[w];
    std::vector<std::array<int, 24>> from(scores.size());
    for (std::size_t w = 1; w < total.size(); ++w)
    {
        const auto& previous = total[w - 1];
        const auto bestBefore = static_cast<std::size_t>(std::ranges::max_element(previous) - previous.begin());
        for (std::size_t k = 0; k < 24; ++k)
        {
            const double stay = previous[k];
            const double change = previous[bestBefore] - penalty;
            from[w][k] = static_cast<int>(stay >= change ? k : bestBefore);
            total[w][k] += std::max(stay, change);
        }
    }
    std::vector<int> path(total.size(), 0);
    const auto& last = total[total.size() - 1];
    path[path.size() - 1] = static_cast<int>(std::ranges::max_element(last) - last.begin());
    for (std::size_t w = path.size() - 1; w > 0; --w)
        path[w - 1] = from[w][static_cast<std::size_t>(path[w])];
    return path;
}

// A change found by the four-bar windows lies within two bars of the bar where it happens: each boundary moves to the
// bar (within two either way, inside both segments) that best separates the keys, scored on one-bar profiles.
void refineBoundaries(std::vector<KeySegment>& segments, const FrameProfiles& frames,
                      const std::vector<NoteEvent>& notes, double step, const KeyEstimatorSettings& settings)
{
    const auto barScore = [&](double from, Key key)
    {
        const auto profiles =
            combined(meanProfiles(frames, from, from + step), noteProfiles(notes, from, from + step), step);
        if (isZero(profiles.first))
            return 0.0;
        for (const auto& candidate : rank(profiles, settings).candidates)
        {
            if (candidate.key == key)
                return candidate.score;
        }
        return 0.0;
    };
    for (std::size_t i = 1; i < segments.size(); ++i)
    {
        auto& before = segments[i - 1];
        auto& after = segments[i];
        const double nominal = step * std::round(after.startSeconds / step);
        double bestBoundary = after.startSeconds;
        double bestScore = -1e9;
        for (int shift = -2; shift <= 2; ++shift)
        {
            const double boundary = nominal + (shift * step);
            if (boundary <= before.startSeconds + 1e-9 || boundary >= after.endSeconds - 1e-9)
                continue;
            double score = 0.0;
            for (int bar = -2; bar < 2; ++bar)
            {
                const double from = nominal + (bar * step);
                if (from < before.startSeconds - 1e-9 || from + step > after.endSeconds + 1e-9)
                    continue;
                score += barScore(from, from < boundary ? before.key : after.key);
            }
            if (score > bestScore)
            {
                bestScore = score;
                bestBoundary = boundary;
            }
        }
        before.endSeconds = bestBoundary;
        after.startSeconds = bestBoundary;
    }
}

// The key timeline (plan §8.11): windows of four bars moved by one bar, a Viterbi path over the 24 keys with a cost
// per change, each window labelling the bar step at its centre.
std::vector<KeySegment> timeline(const FrameProfiles& frames, const std::vector<NoteEvent>& notes, double duration,
                                 const KeyContext& context, const KeyEstimatorSettings& settings)
{
    double windowSeconds = unknownWindowSeconds;
    if (context.bpm && *context.bpm > 0.0 && context.quarterNotesPerBar && *context.quarterNotesPerBar > 0.0)
        windowSeconds = barsPerWindow * *context.quarterNotesPerBar * 60.0 / *context.bpm;
    const double step = windowSeconds / barsPerWindow;
    const auto windows =
        std::max<std::size_t>(1, static_cast<std::size_t>(std::floor(((duration - windowSeconds) / step) + 1e-9)) + 1);
    std::vector<double> starts(duration >= windowSeconds ? windows : 1);
    for (std::size_t w = 0; w < starts.size(); ++w)
        starts[w] = static_cast<double>(w) * step;

    std::vector<std::array<double, 24>> scores(starts.size());
    for (std::size_t w = 0; w < starts.size(); ++w)
    {
        const double end = std::min(duration, starts[w] + windowSeconds);
        const auto profiles =
            combined(meanProfiles(frames, starts[w], end), noteProfiles(notes, starts[w], end), end - starts[w]);
        scores[w].fill(0.0); // a silent window favours no key
        if (isZero(profiles.first))
            continue;
        for (const auto& candidate : rank(profiles, settings).candidates)
            scores[w][static_cast<std::size_t>(keyIndex(candidate.key))] = candidate.score;
    }

    const auto path = bestPath(scores, settings.changePenalty);
    if (path.size() != starts.size())
        return {};

    std::vector<KeySegment> segments;
    for (std::size_t w = 0; w < starts.size(); ++w)
    {
        const double centre = starts[w] + (windowSeconds / 2.0);
        const double labelStart = w == 0 ? 0.0 : centre - (step / 2.0);
        const double labelEnd = w + 1 == starts.size() ? duration : centre + (step / 2.0);
        const auto key = keyAt(path[w]);
        double others = -1e9;
        for (std::size_t k = 0; k < 24; ++k)
        {
            if (std::cmp_not_equal(k, path[w]))
                others = std::max(others, scores[w][k]);
        }
        const double margin = std::clamp(
            (scores[w][static_cast<std::size_t>(path[w])] - others) / notation::fullConfidenceMargin, 0.0, 1.0);
        if (!segments.empty() && segments.back().key == key)
        {
            auto& last = segments.back();
            const double before = last.endSeconds - last.startSeconds;
            const double added = labelEnd - last.endSeconds;
            last.confidence = ((last.confidence * before) + (margin * added)) / std::max(before + added, 1e-9);
            last.endSeconds = labelEnd;
        }
        else
        {
            segments.push_back({.startSeconds = labelStart, .endSeconds = labelEnd, .key = key, .confidence = margin});
        }
    }
    refineBoundaries(segments, frames, notes, step, settings);
    return segments;
}
} // namespace

KeyEstimate estimateKey(const AudioBuffer& song, const std::vector<NoteEvent>& notes, const KeyContext& context,
                        const KeyEstimatorSettings& settings)
{
    KeyEstimate estimate;
    const double duration = std::min(song.seconds(), maxSeconds);
    const auto frames = frameProfiles(song);
    estimate.tuningCents = frames.tuningCents;
    const auto whole = noteProfiles(notes, 0.0, duration);
    if (whole.coveredSeconds > 0.0)
        estimate.source = "audio+notes";
    const auto profiles = combined(meanProfiles(frames, 0.0, duration + 1.0), whole, duration);
    if (isZero(profiles.first) || duration <= 0.0)
        return estimate; // nothing sounds: no key

    const auto ranking = rank(profiles, settings);
    estimate.segments = timeline(frames, notes, duration, context, settings);
    // The main key covers most of the section (plan §8.11).
    std::array<double, 24> coverage{};
    for (const auto& segment : estimate.segments)
        coverage[static_cast<std::size_t>(keyIndex(segment.key))] += segment.endSeconds - segment.startSeconds;
    const auto main = keyAt(static_cast<int>(std::ranges::max_element(coverage) - coverage.begin()));
    estimate.changesKey = coverage[static_cast<std::size_t>(keyIndex(main))] < mainKeyCoverage * duration;
    estimate.best = main;

    double mainScore = 0.0;
    double bestOther = -1e9;
    for (const auto& candidate : ranking.candidates)
    {
        if (candidate.key == main)
            mainScore = candidate.score;
        else
        {
            bestOther = std::max(bestOther, candidate.score);
            if (estimate.alternatives.size() < 2)
                estimate.alternatives.push_back(candidate);
        }
    }
    estimate.confidence = std::clamp((mainScore - bestOther) / notation::fullConfidenceMargin, 0.0, 1.0);
    if (estimate.confidence >= settings.threshold)
        estimate.key = main;
    return estimate;
}

std::string KeyEstimate::toJson() const
{
    const json::Writer writer;
    auto root = writer.root();
    if (key)
        root.set("keyscale", notation::keyName(*key));
    else
        root.setNull("keyscale");
    root.set("confidence", confidence).set("tuning_cents", tuningCents).set("source", source);
    auto list = root.setArray("alternatives");
    for (const auto& alternative : alternatives)
        list.appendObject().set("keyscale", notation::keyName(alternative.key)).set("score", alternative.score);
    root.set("changes_key", changesKey);
    auto parts = root.setArray("segments");
    for (const auto& segment : segments)
    {
        parts.appendObject()
            .set("start_s", segment.startSeconds)
            .set("end_s", segment.endSeconds)
            .set("keyscale", notation::keyName(segment.key))
            .set("confidence", segment.confidence);
    }
    return writer.toString();
}

Result<std::vector<NoteEvent>> readNotesFile(const juce::File& file)
{
    const auto document = json::Document::parse(file.loadFileAsString().toStdString());
    const auto invalid =
        makeError("invalid_notes", "The notes file " + file.getFullPathName().toStdString() + " is not valid.");
    if (!document.ok())
        return invalid;
    const auto list = document.value().root()["notes"];
    if (!list.isArray())
        return invalid;
    std::vector<NoteEvent> notes;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto entry = list.at(i);
        const auto pitch = entry["pitch"].asInt64();
        const auto start = entry["start_s"].asNumber();
        const auto end = entry["end_s"].asNumber();
        if (!pitch || !start || !end || *pitch < 0 || *pitch > 127 || *end < *start)
            return invalid;
        notes.push_back({.pitch = static_cast<int>(*pitch),
                         .startSeconds = *start,
                         .endSeconds = *end,
                         .velocity = static_cast<int>(entry["velocity"].asInt64().value_or(100))});
    }
    return notes;
}
} // namespace sideman::engine
