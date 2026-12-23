#pragma once

#include "ui/Buttons.h"
#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace sideman::ui
{
// A banner (UX_SPEC §3.3, §4, task P6.5): an error or a warning that needs an action, over the top edge of its region
// in reserved space. Its icon (danger or warning colour), the copy (what, why and the fix, wrapped), up to two small
// secondary fix buttons and ×, on an opaque surface 1 with a border tinted by the level and the level-2 shadow (level 1
// with reduced effects). It fades in over 200 ms (80 ms with Reduce motion & effects) and screen readers hear its copy
// when it appears (§9.5).
class Banner final : public juce::Component
{
public:
    enum class Level
    {
        warning,
        error,
    };

    static constexpr int maximumFixes = 2;

    using Clock = std::function<double()>; // milliseconds

    Banner(
        Level level, const juce::String& message, const juce::StringArray& fixLabels,
        Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~Banner() override;

    Banner(const Banner&) = delete;
    Banner& operator=(const Banner&) = delete;
    Banner(Banner&&) = delete;
    Banner& operator=(Banner&&) = delete;

    [[nodiscard]] Level level() const noexcept { return kind; }

    [[nodiscard]] const juce::String& message() const noexcept { return copy; }

    // A fix button was pressed (its index), or ×.
    void onFix(std::function<void(int fix)> handler) { fixPressed = std::move(handler); }

    void onDismiss(std::function<void()> handler) { dismissPressed = std::move(handler); }

    // How far it has faded in (0 … 1).
    [[nodiscard]] float opacity() const;

    // The height the banner needs at `width`: the copy wraps, the buttons keep their size.
    [[nodiscard]] int idealHeight(int width) const;

    [[nodiscard]] SidemanButton* fixButton(int fix) const;

    [[nodiscard]] SidemanButton& dismissButton() noexcept { return dismiss; }

    [[nodiscard]] juce::Rectangle<float> textArea() const noexcept { return text; }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    [[nodiscard]] juce::TextLayout layoutFor(float width) const;
    [[nodiscard]] float buttonsWidth() const;

    Level kind;
    juce::String copy;
    Clock now;
    std::vector<std::unique_ptr<SidemanButton>> fixes;
    SidemanButton dismiss;
    juce::Rectangle<float> iconArea;
    juce::Rectangle<float> text;
    TransitionClock fadeIn;
    bool announced = false;
    std::unique_ptr<juce::DropShadower> shadow; // the raised shadow, made for the look once parented
    juce::VBlankAttachment frames;
    std::function<void(int)> fixPressed;
    std::function<void()> dismissPressed;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
