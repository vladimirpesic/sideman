#pragma once

#include "ui/Buttons.h"
#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace sideman
{
// The first-session tour (UX_SPEC §6.16; task P7.9): coach marks over the whole window, each dimming everything but
// one region and saying one sentence, with step dots, Next and Skip (Done on the last). Esc skips. With Reduce motion
// & effects the marks switch without animation.
class Tour final : public juce::Component
{
public:
    struct Step
    {
        juce::Rectangle<int> highlight; // in the tour's own coordinates (the editor's)
        juce::String text;
    };

    Tour();

    // Shows the first step; `finished` runs once, when the tour is done or skipped.
    void start(std::vector<Step> tourSteps, std::function<void()> finished);
    void stop();

    [[nodiscard]] bool running() const noexcept { return isVisible(); }

    [[nodiscard]] std::size_t step() const noexcept { return current; }

    void next();

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    [[nodiscard]] juce::Rectangle<int> bubbleBounds() const;

    std::vector<Step> steps;
    std::size_t current = 0;
    std::function<void()> done;
    ui::SidemanButton nextButton;
    ui::SidemanButton skipButton;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman
