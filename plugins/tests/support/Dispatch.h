#pragma once

#include <juce_events/juce_events.h>

namespace sideman::test
{
// Runs the message loop until `done()` holds or `timeoutMs` has passed, and returns whether it held. Tests wait for
// what they check this way, not for a fixed time, which sanitizer builds and busy machines can outlast.
template <typename Condition>
bool dispatchUntil(const Condition& done, int timeoutMs = 10'000)
{
    const double end = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
    while (!done())
    {
        if (juce::Time::getMillisecondCounterHiRes() >= end)
            return false;
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    }
    return true;
}
} // namespace sideman::test
