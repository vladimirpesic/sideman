#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// A toggle (UX_SPEC §4, task P6.5): its label at the left and a 34 × 20 switch at the right. Off: surface 2 with a
// hairline and the thumb in secondary text; on: the accent fill and the thumb in the on-accent colour. The thumb
// slides in 120 ms (at once with Reduce motion & effects). Click anywhere on it, Space or Enter switches it; screen
// readers see a toggle button and hear whether it is on.
class Toggle final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    static constexpr float trackWidth = 34.0f;
    static constexpr float trackHeight = 20.0f;
    static constexpr float thumbDiameter = 16.0f;

    using Clock = std::function<double()>; // milliseconds

    explicit Toggle(const juce::String& label, Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~Toggle() override;

    Toggle(const Toggle&) = delete;
    Toggle& operator=(const Toggle&) = delete;
    Toggle(Toggle&&) = delete;
    Toggle& operator=(Toggle&&) = delete;

    // sendNotification calls the change handler.
    void setOn(bool on, juce::NotificationType notification);

    [[nodiscard]] bool isOn() const noexcept { return on; }

    // Called when the user switches it.
    void onChange(std::function<void(bool on)> handler) { changed = std::move(handler); }

    // How far the thumb is towards on (0 … 1) now.
    [[nodiscard]] float onAmount() const;

    // The tooltip, also the accessible description.
    void setTooltip(const juce::String& tooltip) override;

    // The width the label and the switch need, with the focus ring's margin.
    [[nodiscard]] int idealWidth() const;
    [[nodiscard]] juce::Rectangle<float> trackBounds() const;
    [[nodiscard]] juce::Rectangle<float> thumbBounds() const;

    void paint(juce::Graphics& g) override;
    void mouseUp(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;
    void enablementChanged() override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void flip();

    juce::String text;
    Clock now;
    bool on = false;
    TransitionClock slide;
    juce::VBlankAttachment frames;
    std::function<void(bool)> changed;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
