#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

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
} // namespace sideman::ui
