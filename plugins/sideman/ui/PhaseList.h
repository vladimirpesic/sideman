#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// The phase list next to the progress ring (UX_SPEC §4, §9.2, task P6.5): three lines of the phases that apply, the
// current one with the one before it when there is one. A finished phase has a tick (success colour), the current one
// is in caption strong and primary text with its ellipsis counting up every 300 ms (it stands still with Reduce
// motion & effects), upcoming ones have a bullet and secondary text. Screen readers hear each new current phase, at
// most every two seconds.
class PhaseList final : public juce::Component
{
public:
    static constexpr int shownLines = 3;
    static constexpr int lineHeight = 16;

    enum class LineState
    {
        done,
        current,
        upcoming,
    };

    using Clock = std::function<double()>; // milliseconds

    explicit PhaseList(Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~PhaseList() override;

    PhaseList(const PhaseList&) = delete;
    PhaseList& operator=(const PhaseList&) = delete;
    PhaseList(PhaseList&&) = delete;
    PhaseList& operator=(PhaseList&&) = delete;

    // The phases that apply, in order (their copy, each ending in "…"), and the current one.
    void setPhases(const juce::StringArray& phases, int current);

    // The lines shown: the window of at most three phases around the current one.
    [[nodiscard]] int firstShown() const noexcept;
    [[nodiscard]] int shownCount() const noexcept;
    [[nodiscard]] LineState stateOf(int phase) const noexcept;
    // The text drawn for a phase now: the current phase's ellipsis is animated.
    [[nodiscard]] juce::String textOf(int phase) const;

    [[nodiscard]] static constexpr int idealHeight() noexcept { return shownLines * lineHeight; }

    void paint(juce::Graphics& g) override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void announce(const juce::String& phase);
    [[nodiscard]] int dotsNow() const;

    Clock now;
    juce::StringArray all;
    int currentPhase = 0;
    double lastAnnouncementMs = -1e9;
    int paintedDots = -1;
    juce::VBlankAttachment frames;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
