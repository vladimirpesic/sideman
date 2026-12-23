#pragma once

#include "ui/Buttons.h"
#include "ui/Motion.h"
#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// A toast (UX_SPEC §3.3, §4): a confirmation in one line with an optional action (Undo, Show in folder), at the bottom
// centre above the tray. It stays 6 s, or 10 s when it carries Undo; hovering pauses the timer; a new one replaces the
// old one. It fades in and out (the toast transition) and screen readers hear it when it appears.
class Toast final
    : public juce::Component
    , private juce::Timer
{
public:
    using Clock = std::function<double()>; // milliseconds

    static constexpr double shortMs = 6000.0;
    static constexpr double longMs = 10'000.0; // with Undo
    static constexpr int height = 44;

    explicit Toast(Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~Toast() override;

    Toast(const Toast&) = delete;
    Toast& operator=(const Toast&) = delete;
    Toast(Toast&&) = delete;
    Toast& operator=(Toast&&) = delete;

    // Shows `message`, with an action button when `actionLabel` is not empty; `durationMs` is shortMs or longMs.
    void show(const juce::String& message, const juce::String& actionLabel = {}, std::function<void()> action = {},
              double durationMs = shortMs);
    void hide();

    [[nodiscard]] bool showing() const noexcept { return shown; }

    [[nodiscard]] const juce::String& message() const noexcept { return copy; }

    // The width the copy and the action need.
    [[nodiscard]] int idealWidth() const;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;

private:
    void timerCallback() override;
    void frame();

    Clock now;
    juce::String copy;
    SidemanButton actionButton;
    std::function<void()> onAction;
    bool shown = false;
    bool hovered = false;
    double remainingMs = 0.0;
    double lastTickMs = 0.0;
    TransitionClock fade;
    bool fadingOut = false;
    juce::VBlankAttachment frames;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
