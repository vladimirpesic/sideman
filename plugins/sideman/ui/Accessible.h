#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <deque>
#include <functional>
#include <utility>

namespace sideman::ui
{
// The accessibility handler of a control that is on or off (toggle, description chip, a segment of a segmented
// control): screen readers hear whether it is checked, read from the control when they ask.
class CheckableAccessibilityHandler final : public juce::AccessibilityHandler
{
public:
    CheckableAccessibilityHandler(juce::Component& control, juce::AccessibilityRole controlRole,
                                  juce::AccessibilityActions controlActions, std::function<bool()> checked)
        : juce::AccessibilityHandler(control, controlRole, std::move(controlActions))
        , isChecked(std::move(checked))
    {
    }

    [[nodiscard]] juce::AccessibleState getCurrentState() const override
    {
        const auto state = juce::AccessibilityHandler::getCurrentState().withCheckable();
        return isChecked() ? state.withChecked() : state;
    }

private:
    std::function<bool()> isChecked;
};

// A container that screen readers know as a list, of the items in it (the suggestion carousel, the take tray: UX_SPEC
// §11).
class ListContainer final : public juce::Component
{
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::list);
    }
};

// Polite screen-reader announcements (UX_SPEC §9.5): never more than one every 2 seconds; a later one waits its turn.
// Shared by the window's regions (juce::SharedResourcePointer). Message thread only.
class Announcer final : private juce::Timer
{
public:
    static constexpr int intervalMs = 2000;

    void say(const juce::String& text)
    {
        if (text.isEmpty())
            return;
        waiting.push_back(text);
        if (!isTimerRunning())
            next();
    }

private:
    void timerCallback() override { next(); }

    void next()
    {
        if (waiting.empty())
        {
            stopTimer();
            return;
        }
        juce::AccessibilityHandler::postAnnouncement(waiting.front(),
                                                     juce::AccessibilityHandler::AnnouncementPriority::medium);
        waiting.pop_front();
        startTimer(intervalMs);
    }

    std::deque<juce::String> waiting;
};
} // namespace sideman::ui
