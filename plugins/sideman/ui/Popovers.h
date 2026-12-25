#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace sideman::ui
{
// Popovers (UX_SPEC §3.3) are separate windows, so that they can reach past a small plugin window, and close with the
// plugin window that opened them (ADR-069): a popover never outlives the instance whose session it shows. Message
// thread only.
class Popovers final
{
public:
    // A plugin window: the popovers opened from components inside it close when it does.
    static void addOwner(juce::Component& window);
    // Closes, at once, every popover opened from `window` and forgets the window.
    static void closeAll(juce::Component& window);

    // Opens `content` in a popover pointing at `anchor`, or at `screenArea` near `opener`.
    static juce::CallOutBox& open(std::unique_ptr<juce::Component> content, juce::Component& anchor);
    static juce::CallOutBox& open(std::unique_ptr<juce::Component> content, juce::Rectangle<int> screenArea,
                                  juce::Component& opener);

    // The popovers open now that were opened from `window` (for its tests).
    [[nodiscard]] static int openFrom(const juce::Component& window);
};
} // namespace sideman::ui
