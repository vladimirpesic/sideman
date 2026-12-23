#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// The progress ring (UX_SPEC §4, §12, task P6.5): a track and an accent arc. Determinate, it fills to the fraction in
// 200 ms (easeInOutCubic) with the percentage inside (rings of 24 px and more); indeterminate, a 30 % arc turns once
// per 1.2 s; done, the full ring with a tick; cancelled, the arc keeps the last progress in secondary text. With Reduce
// motion & effects the fill jumps and the arc stands still. The large ring replaces Generate while generating, where
// Esc with the ring focused asks to cancel; small rings sit on the ♪ chip and on take cards being fitted.
class ProgressRing final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    enum class State
    {
        determinate,
        indeterminate,
        done,
        cancelled,
    };

    static constexpr float largeDiameter = 40.0f;
    static constexpr float smallDiameter = 16.0f;

    using Clock = std::function<double()>; // milliseconds

    explicit ProgressRing(
        float diameter = largeDiameter, Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~ProgressRing() override;

    ProgressRing(const ProgressRing&) = delete;
    ProgressRing& operator=(const ProgressRing&) = delete;
    ProgressRing(ProgressRing&&) = delete;
    ProgressRing& operator=(ProgressRing&&) = delete;

    // Determinate progress, 0 … 1 (clamped).
    void setProgress(double fraction);
    void setIndeterminate();
    void setDone();
    void setCancelled();

    [[nodiscard]] State state() const noexcept { return current; }

    // The fraction set last, and the fraction drawn now (it eases towards the last one).
    [[nodiscard]] double target() const noexcept { return goal; }

    [[nodiscard]] double shownFraction() const;
    // The indeterminate arc's start, in turns (0 … 1).
    [[nodiscard]] double sweepTurns() const;
    // "42%" while determinate and large enough, else empty.
    [[nodiscard]] juce::String percentText() const;

    // Esc while the ring has keyboard focus (UX_SPEC D19).
    void onCancel(std::function<void()> handler) { cancelRequested = std::move(handler); }

    // The tooltip, also the accessible description.
    void setTooltip(const juce::String& tooltip) override;

    [[nodiscard]] float strokeWidth() const noexcept;

    void paint(juce::Graphics& g) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void changeTo(State next, double fraction);
    [[nodiscard]] bool animating() const;

    float diameter;
    Clock now;
    State current = State::determinate;
    double from = 0.0;
    double goal = 0.0;
    TransitionClock fill;
    juce::VBlankAttachment frames;
    std::function<void()> cancelRequested;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
