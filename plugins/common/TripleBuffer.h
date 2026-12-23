#pragma once

#include <array>
#include <atomic>

namespace sideman
{
// The latest value from one writer thread (the audio thread) for one reader thread (the message thread), without locks
// or allocation (.claude/rules/realtime.md): three slots, each used by one side at a time, exchanged through an atomic.
template <typename T>
class TripleBuffer
{
public:
    // Writer only. Never blocks.
    void write(const T& value) noexcept
    {
        slots[back] = value;
        back = state.exchange(back | freshFlag, std::memory_order_acq_rel) & indexMask;
    }

    // Reader only: the newest value written so far (a default T before the first write).
    const T& read() noexcept
    {
        if ((state.load(std::memory_order_acquire) & freshFlag) != 0U)
            front = state.exchange(front, std::memory_order_acq_rel) & indexMask;
        return slots[front];
    }

private:
    static constexpr unsigned indexMask = 3U;
    static constexpr unsigned freshFlag = 4U;

    std::array<T, 3> slots{};
    std::atomic<unsigned> state{1U}; // the middle slot, and whether it holds a value the reader has not taken
    unsigned back = 0U;              // the writer's slot
    unsigned front = 2U;             // the reader's slot
};
} // namespace sideman
