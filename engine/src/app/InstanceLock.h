#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <memory>

namespace sideman::engine
{
// An exclusive, process-lifetime lock on a file, so that only one engine per protocol runs for a user (plan §8.3).
// The operating system releases the lock when the process ends, also after a crash.
class InstanceLock
{
public:
    // Error code "already_running" when another process holds the lock.
    static Result<std::unique_ptr<InstanceLock>> acquire(const juce::File& file);

    ~InstanceLock();

    InstanceLock(const InstanceLock&) = delete;
    InstanceLock& operator=(const InstanceLock&) = delete;
    InstanceLock(InstanceLock&&) = delete;
    InstanceLock& operator=(InstanceLock&&) = delete;

private:
#if defined(_WIN32)
    using Handle = void*;
#else
    using Handle = int;
#endif

    explicit InstanceLock(Handle lockHandle) noexcept
        : handle(lockHandle)
    {
    }

    Handle handle;
};
} // namespace sideman::engine
