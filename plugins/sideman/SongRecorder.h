#pragma once

#include "common/HostContext.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace sideman
{
// Listen while playing (plan §8.5 step 1, UX_SPEC §6.3; task P7.2): records the Song input (the sidechain) from the
// next transport start, stamped with the host's position, until the transport stops, the loop ends (one pass), four
// minutes pass or the user stops it. When the host is already playing it starts at once, or at the next loop start
// while a loop plays. The message thread arms it with a recording allocated up front and swapped in atomically; the
// audio thread writes without locks or allocation; a recording the audio thread may still be writing is freed later,
// on the message thread, like TakePlayer's takes.
class SongRecorder
{
public:
    static constexpr double longestSeconds = 240.0;
    static constexpr double peaksPerSecond = 100.0; // the live waveform's resolution
    static constexpr float signalFloor = 1.0e-4f;   // about −80 dBFS: anything above it is signal

    enum class State
    {
        idle,
        waiting,   // for Play (or the next loop start)
        listening, // recording
        finished,  // waiting for take()
    };

    enum class Ending
    {
        none,
        stopped, // the transport stopped
        loopEnd, // one pass of the loop
        limit,   // four minutes
        user,    // Stop
    };

    struct Capture
    {
        std::vector<std::vector<float>> channels; // the recorded frames of each channel
        double sampleRate = 48'000.0;
        HostPosition start; // where the host was at the first recorded sample
        Ending ending = Ending::none;
        bool heardSignal = false;

        [[nodiscard]] int frames() const noexcept
        {
            return channels.empty() ? 0 : static_cast<int>(channels.front().size());
        }
    };

    SongRecorder() = default;
    ~SongRecorder();

    SongRecorder(const SongRecorder&) = delete;
    SongRecorder& operator=(const SongRecorder&) = delete;
    SongRecorder(SongRecorder&&) = delete;
    SongRecorder& operator=(SongRecorder&&) = delete;

    // --- message thread ---
    // Waits for Play with a new recording for `channels` channels at `sampleRate` (allocated here).
    void arm(double sampleRate, int channels);
    // Back to idle, dropping what was recorded.
    void cancel();
    // Keeps what has been recorded so far (finishes at the next block); while waiting, the same as cancel().
    void stop();
    [[nodiscard]] State state() const noexcept;
    [[nodiscard]] double elapsedSeconds() const noexcept;
    // Whether anything above the silence floor has arrived since listening started.
    [[nodiscard]] bool heardSignal() const noexcept;
    // The peaks recorded so far, one per 1/peaksPerSecond s.
    [[nodiscard]] std::vector<float> peaks() const;
    // Once finished: the recording, and the recorder is idle again.
    std::optional<Capture> take();
    // Frees recordings the audio thread can no longer be writing.
    void collectGarbage();

    // --- audio thread ---
    // Records `song` (the Song input's channels) for the block that starts at `position`.
    void process(const juce::AudioBuffer<float>& song, const HostPosition& position) noexcept;

private:
    struct Recording
    {
        Recording(double rate, int channelCount);

        double sampleRate;
        std::vector<std::vector<float>> channels; // preallocated to the longest capture
        std::vector<float> peakList;              // preallocated
        std::int64_t framesPerPeak;
        std::atomic<State> state{State::waiting};
        std::atomic<Ending> ending{Ending::none};
        std::atomic<bool> stopRequested{false};
        std::atomic<bool> signal{false};
        std::atomic<std::int64_t> frames{0};
        std::atomic<std::int64_t> peakCount{0};
        HostPosition start; // written by the audio thread before `state` becomes listening

        // Audio thread only.
        bool firstBlock = true;
        bool waitForLoopStart = false;
        double lastQuarterNotes = 0.0;
        float runningPeak = 0.0f;
        std::int64_t runningFrames = 0;

        [[nodiscard]] std::int64_t capacity() const noexcept
        {
            return channels.empty() ? 0 : static_cast<std::int64_t>(channels.front().size());
        }
    };

    static void startListening(Recording& recording, const HostPosition& position) noexcept;
    static void finish(Recording& recording, Ending ending) noexcept;
    static void write(Recording& recording, const juce::AudioBuffer<float>& song) noexcept;
    void retire(std::unique_ptr<Recording> recording);

    std::atomic<Recording*> active{nullptr};
    std::atomic<std::uint64_t> blocks{0};
    std::unique_ptr<Recording> owned; // owns `active`
    std::vector<std::pair<std::unique_ptr<Recording>, std::uint64_t>> retired;
};
} // namespace sideman
