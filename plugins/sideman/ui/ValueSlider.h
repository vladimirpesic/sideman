#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// A slider (UX_SPEC §4, task P6.5): a 4 px track filled in the accent up to a 14 px thumb, and the value read out at
// the right in numeric text (Memory budget in GB, take level in dB). Click or drag on the track sets it in steps (in
// fine steps with Shift); arrow keys step, Shift+arrow steps finer, Home and End go to the ends. A halo shows hover
// (120 ms, at once with Reduce motion & effects) and grows while dragging. Screen readers see a slider that reads its
// value as the readout.
class ValueSlider final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    struct Range
    {
        double minimum = 0.0;
        double maximum = 1.0;
        double step = 0.1;     // arrow keys and dragging
        double fineStep = 0.1; // Shift+arrow and dragging with Shift
    };

    using Formatter = std::function<juce::String(double)>;
    using Clock = std::function<double()>; // milliseconds

    static constexpr float trackHeight = 4.0f;
    static constexpr float thumbDiameter = 14.0f;
    static constexpr float haloDiameter = 24.0f;

    ValueSlider(
        const juce::String& name, Range range, Formatter format,
        Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~ValueSlider() override;

    ValueSlider(const ValueSlider&) = delete;
    ValueSlider& operator=(const ValueSlider&) = delete;
    ValueSlider(ValueSlider&&) = delete;
    ValueSlider& operator=(ValueSlider&&) = delete;

    // Clamped to the range and rounded to the fine step; sendNotification calls the change handler.
    void setValue(double value, juce::NotificationType notification);

    [[nodiscard]] double value() const noexcept { return current; }

    [[nodiscard]] const Range& range() const noexcept { return limits; }

    // Called when the user changes it.
    void onChange(std::function<void(double value)> handler) { changed = std::move(handler); }

    // The value as the readout shows it ("−3.5 dB").
    [[nodiscard]] juce::String readout() const;
    // The width the readout needs for any value of the range.
    [[nodiscard]] int readoutWidth() const;

    [[nodiscard]] juce::Rectangle<float> trackBounds() const;
    [[nodiscard]] juce::Rectangle<float> thumbBounds() const;

    [[nodiscard]] bool isDragging() const noexcept { return dragging; }

    // How strongly the halo is drawn (0 none, 0.5 hover, 1 dragging).
    [[nodiscard]] float haloAmount() const;

    // The tooltip, also the accessible description.
    void setTooltip(const juce::String& tooltip) override;

    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;
    void enablementChanged() override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    [[nodiscard]] double snapped(double value, double step) const noexcept;
    [[nodiscard]] double valueAt(float x, bool fine) const;
    void change(double value);
    void setHovered(bool hovered);

    Range limits;
    Formatter format;
    Clock now;
    double current = 0.0;
    bool hovered = false;
    bool dragging = false;
    TransitionClock hover;
    juce::VBlankAttachment frames;
    std::function<void(double)> changed;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
