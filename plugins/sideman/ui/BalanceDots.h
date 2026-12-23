#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace sideman::ui
{
// The description balance dots (UX_SPEC §4, §7.1, task P6.5): Sound, Playing, Feel, Style, each empty (outline) or lit
// (accent fill, 200 ms; at once with Reduce motion & effects). Clicking an empty dot asks for that dimension's menu;
// the tooltip names what is covered and what could be added; screen readers hear the coverage when it changes, at most
// every two seconds.
class BalanceDots final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    static constexpr int dimensions = 4;
    static constexpr float dotDiameter = 8.0f;

    using Clock = std::function<double()>; // milliseconds

    explicit BalanceDots(Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~BalanceDots() override;

    BalanceDots(const BalanceDots&) = delete;
    BalanceDots& operator=(const BalanceDots&) = delete;
    BalanceDots(BalanceDots&&) = delete;
    BalanceDots& operator=(BalanceDots&&) = delete;

    // Coverage from the description check (POST /v1/prompts/check): sound, playing, feel, style.
    void setCoverage(const std::array<bool, dimensions>& covered);

    [[nodiscard]] const std::array<bool, dimensions>& coverage() const noexcept { return lit; }

    // How lit each dot is drawn now (0…1), for the animation and its tests.
    [[nodiscard]] float fill(int dimension) const;

    // Called with the dimension of an empty dot the user clicked (0 sound … 3 style).
    void onEmptyDotClicked(std::function<void(int dimension)> handler) { emptyDotClicked = std::move(handler); }

    [[nodiscard]] juce::String coverageText() const;
    [[nodiscard]] juce::Rectangle<float> dotBounds(int dimension) const;
    // The width the four dots and their labels take.
    [[nodiscard]] int idealWidth() const;
    // The empty dot (with its label) at `position`, or -1.
    [[nodiscard]] int emptyDotAt(juce::Point<float> position) const;

    void paint(juce::Graphics& g) override;
    void mouseUp(const juce::MouseEvent& event) override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void updateTooltip();
    void announce();
    [[nodiscard]] bool animating() const;

    Clock now;
    std::array<bool, dimensions> lit{};
    std::array<TransitionClock, dimensions> fills{};
    double lastAnnouncementMs = -1e9;
    std::function<void(int)> emptyDotClicked;
    juce::VBlankAttachment frames;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
