#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace sideman
{
// The take that plays with the song (plan §8.5, task P7.6): its audio at the host's sample rate, placed at its start
// time in the project, and read by the audio thread without locks or allocation. The message thread swaps takes in
// (setTake); a take the audio thread may still be reading is freed later, on the message thread (collectGarbage),
// once the audio thread has finished two blocks since the swap. While the host is stopped, nothing plays.
class TakePlayer
{
public:
    // Planar audio at the host's rate; one channel plays on both sides.
    struct Take
    {
        std::vector<std::vector<float>> channels;
        double startSeconds = 0.0;
        double sampleRate = 48'000.0;

        [[nodiscard]] std::int64_t frames() const noexcept
        {
            return channels.empty() ? 0 : static_cast<std::int64_t>(channels.front().size());
        }
    };

    TakePlayer() = default;
    ~TakePlayer();

    TakePlayer(const TakePlayer&) = delete;
    TakePlayer& operator=(const TakePlayer&) = delete;
    TakePlayer(TakePlayer&&) = delete;
    TakePlayer& operator=(TakePlayer&&) = delete;

    // Message thread: plays `take` from now on (nothing when null).
    void setTake(std::unique_ptr<const Take> take);
    // Message thread: frees the takes the audio thread can no longer be reading.
    void collectGarbage();

    // Audio thread: adds the take to `buffer`'s first `channels` channels at `gain` for the block that starts at
    // `hostSeconds` (the host's position) while the host plays.
    void render(juce::AudioBuffer<float>& buffer, int channels, bool playing, double hostSeconds, float gain) noexcept;

    // A take's audio converted to `hostRate` (48 kHz takes, any host rate), for setTake.
    [[nodiscard]] static std::unique_ptr<Take> prepare(const juce::AudioBuffer<float>& audio, double audioRate,
                                                       double hostRate, double startSeconds);

private:
    std::atomic<const Take*> current{nullptr};
    std::atomic<std::uint64_t> blocks{0};
    std::unique_ptr<const Take> playing;                                        // owns `current`
    std::vector<std::pair<std::unique_ptr<const Take>, std::uint64_t>> retired; // with the block count at the swap
};
} // namespace sideman
