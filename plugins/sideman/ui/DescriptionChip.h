#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// A description chip (UX_SPEC §4, §6.7, task P6.5): its phrase and ×. On, or off (dimmed, struck through), morphing in
// 120 ms (at once with Reduce motion & effects). Click or Space/Enter toggles it, × or Delete removes it, right-click
// or Shift+F10 asks for its alternatives.
class DescriptionChip final
    : public juce::Component
    , public juce::TooltipClient
{
public:
    static constexpr int height = 24;

    using Clock = std::function<double()>; // milliseconds

    explicit DescriptionChip(
        const juce::String& phrase, Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~DescriptionChip() override;

    DescriptionChip(const DescriptionChip&) = delete;
    DescriptionChip& operator=(const DescriptionChip&) = delete;
    DescriptionChip(DescriptionChip&&) = delete;
    DescriptionChip& operator=(DescriptionChip&&) = delete;

    void setOn(bool on);

    [[nodiscard]] bool isOn() const noexcept { return on; }

    void setMenuOpen(bool open);

    [[nodiscard]] bool isMenuOpen() const noexcept { return menuOpen; }

    // How "on" the chip is drawn now (0 off … 1 on).
    [[nodiscard]] float onAmount() const;

    [[nodiscard]] const juce::String& phrase() const noexcept { return text; }

    [[nodiscard]] int idealWidth() const;
    // The × target.
    [[nodiscard]] juce::Rectangle<float> removeArea() const;

    void onToggle(std::function<void(bool on)> handler) { toggled = std::move(handler); }

    void onRemove(std::function<void()> handler) { removed = std::move(handler); }

    void onAlternatives(std::function<void()> handler) { alternatives = std::move(handler); }

    // Over ×: "Remove “…”"; elsewhere the phrase and how to use the chip.
    [[nodiscard]] juce::String tooltipAt(juce::Point<float> position) const;
    juce::String getTooltip() override;

    void paint(juce::Graphics& g) override;
    void mouseUp(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void toggle();

    juce::String text;
    Clock now;
    bool on = true;
    bool menuOpen = false;
    TransitionClock morph;
    juce::VBlankAttachment frames;
    std::function<void(bool)> toggled;
    std::function<void()> removed;
    std::function<void()> alternatives;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
