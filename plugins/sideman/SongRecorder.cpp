#include "SongRecorder.h"

#include <algorithm>
#include <cmath>

namespace sideman
{
namespace
{
constexpr double loopWrapQuarterNotes = 0.25; // a jump back of more than this while looping is the loop's end
constexpr int blocksBeforeFree = 2;
} // namespace

SongRecorder::Recording::Recording(double rate, int channelCount)
    : sampleRate(rate)
    , channels(static_cast<std::size_t>(std::max(1, channelCount)),
               std::vector<float>(static_cast<std::size_t>(std::ceil(longestSeconds * rate))))
    , peakList(static_cast<std::size_t>(std::ceil(longestSeconds * peaksPerSecond)) + 1)
    , framesPerPeak(std::max<std::int64_t>(1, std::llround(rate / peaksPerSecond)))
{
}

SongRecorder::~SongRecorder() = default;

void SongRecorder::retire(std::unique_ptr<Recording> recording)
{
    if (recording != nullptr)
        retired.emplace_back(std::move(recording), blocks.load(std::memory_order_acquire));
}

void SongRecorder::arm(double sampleRate, int channels)
{
    auto next = std::make_unique<Recording>(sampleRate > 0.0 ? sampleRate : 48'000.0, channels);
    active.store(next.get(), std::memory_order_release);
    retire(std::move(owned));
    owned = std::move(next);
    collectGarbage();
}

void SongRecorder::cancel()
{
    active.store(nullptr, std::memory_order_release);
    retire(std::move(owned));
    collectGarbage();
}

void SongRecorder::stop()
{
    if (owned == nullptr)
        return;
    if (owned->state.load(std::memory_order_acquire) == State::waiting)
        cancel();
    else
        owned->stopRequested.store(true, std::memory_order_release);
}

SongRecorder::State SongRecorder::state() const noexcept
{
    return owned == nullptr ? State::idle : owned->state.load(std::memory_order_acquire);
}

double SongRecorder::elapsedSeconds() const noexcept
{
    return owned == nullptr ? 0.0
                            : static_cast<double>(owned->frames.load(std::memory_order_acquire)) / owned->sampleRate;
}

bool SongRecorder::heardSignal() const noexcept
{
    return owned != nullptr && owned->signal.load(std::memory_order_acquire);
}

std::vector<float> SongRecorder::peaks() const
{
    if (owned == nullptr)
        return {};
    const auto count = static_cast<std::size_t>(owned->peakCount.load(std::memory_order_acquire));
    return {owned->peakList.begin(), owned->peakList.begin() + static_cast<std::ptrdiff_t>(count)};
}

std::optional<SongRecorder::Capture> SongRecorder::take()
{
    if (owned == nullptr || owned->state.load(std::memory_order_acquire) != State::finished)
        return std::nullopt;
    // A finished recording is never written again: its audio moves out at once, and the audio thread, which may still
    // hold the pointer for the current block, only reads its state.
    active.store(nullptr, std::memory_order_release);
    auto& recording = *owned;
    const auto frames = static_cast<std::size_t>(recording.frames.load(std::memory_order_acquire));
    Capture capture;
    capture.sampleRate = recording.sampleRate;
    capture.start = recording.start;
    capture.ending = recording.ending.load(std::memory_order_acquire);
    capture.heardSignal = recording.signal.load(std::memory_order_acquire);
    capture.channels = std::move(recording.channels);
    for (auto& channel : capture.channels)
        channel.resize(frames);
    retire(std::move(owned));
    collectGarbage();
    return capture;
}

void SongRecorder::collectGarbage()
{
    const auto now = blocks.load(std::memory_order_acquire);
    std::erase_if(retired, [now](const auto& entry) { return now >= entry.second + blocksBeforeFree; });
}

void SongRecorder::startListening(Recording& recording, const HostPosition& position) noexcept
{
    recording.start = position;
    recording.lastQuarterNotes = position.quarterNotes.value_or(0.0);
    recording.state.store(State::listening, std::memory_order_release);
}

void SongRecorder::finish(Recording& recording, Ending ending) noexcept
{
    recording.ending.store(ending, std::memory_order_release);
    recording.state.store(State::finished, std::memory_order_release);
}

void SongRecorder::write(Recording& recording, const juce::AudioBuffer<float>& song) noexcept
{
    const auto written = recording.frames.load(std::memory_order_relaxed);
    const auto count = std::min<std::int64_t>(song.getNumSamples(), recording.capacity() - written);
    const auto channelCount = static_cast<int>(recording.channels.size());
    for (int channel = 0; channel < channelCount; ++channel)
    {
        auto& target = recording.channels[static_cast<std::size_t>(channel)];
        const auto at = target.begin() + static_cast<std::ptrdiff_t>(written);
        if (song.getNumChannels() == 0)
        {
            std::fill(at, at + static_cast<std::ptrdiff_t>(count), 0.0f);
            continue;
        }
        // A mono Song input fills both channels.
        const auto* source = song.getReadPointer(std::min(channel, song.getNumChannels() - 1));
        std::copy(source, source + count, at);
    }
    for (std::int64_t frame = 0; frame < count; ++frame)
    {
        float peak = 0.0f;
        for (int channel = 0; channel < std::min(channelCount, song.getNumChannels()); ++channel)
            peak = std::max(peak, std::abs(song.getSample(channel, static_cast<int>(frame))));
        recording.runningPeak = std::max(recording.runningPeak, peak);
        if (++recording.runningFrames >= recording.framesPerPeak)
        {
            const auto index = recording.peakCount.load(std::memory_order_relaxed);
            if (std::cmp_less(index, recording.peakList.size()))
            {
                recording.peakList[static_cast<std::size_t>(index)] = recording.runningPeak;
                recording.peakCount.store(index + 1, std::memory_order_release);
            }
            if (recording.runningPeak > signalFloor)
                recording.signal.store(true, std::memory_order_release);
            recording.runningPeak = 0.0f;
            recording.runningFrames = 0;
        }
    }
    recording.frames.store(written + count, std::memory_order_release);
}

void SongRecorder::process(const juce::AudioBuffer<float>& song, const HostPosition& position) noexcept
{
    blocks.fetch_add(1, std::memory_order_acq_rel);
    auto* recording = active.load(std::memory_order_acquire);
    if (recording == nullptr)
        return;
    const auto state = recording->state.load(std::memory_order_acquire);
    if (state == State::finished || state == State::idle)
        return;
    const bool looping = position.looping && position.loopQuarterNotes.has_value() && position.quarterNotes.has_value();
    if (state == State::waiting)
    {
        const bool first = std::exchange(recording->firstBlock, false);
        if (!position.playing)
            return;
        // Armed while a loop was already playing: wait for its next start, so that one whole pass is heard.
        if (first && looping)
            recording->waitForLoopStart = true;
        if (recording->waitForLoopStart)
        {
            const double now = position.quarterNotes.value_or(0.0);
            const bool wrapped = looping && now < recording->lastQuarterNotes - loopWrapQuarterNotes;
            recording->lastQuarterNotes = now;
            if (!wrapped)
                return;
        }
        startListening(*recording, position);
    }
    else
    {
        if (recording->stopRequested.load(std::memory_order_acquire))
        {
            finish(*recording, Ending::user);
            return;
        }
        if (!position.playing)
        {
            finish(*recording, Ending::stopped);
            return;
        }
        if (looping)
        {
            const double now = *position.quarterNotes;
            const bool wrapped = now < recording->lastQuarterNotes - loopWrapQuarterNotes;
            recording->lastQuarterNotes = now;
            if (wrapped)
            {
                finish(*recording, Ending::loopEnd);
                return;
            }
        }
    }
    write(*recording, song);
    if (recording->frames.load(std::memory_order_relaxed) >= recording->capacity())
        finish(*recording, Ending::limit);
}
} // namespace sideman
