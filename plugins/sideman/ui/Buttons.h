#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <string>
#include <string_view>

namespace sideman::ui
{
// The buttons of UX_SPEC §4 (task P6.5): primary (accent fill; busy replaces the label with a spinner), secondary
// (surface-2 fill, hairline border), both 32 px tall (28 px small, with caption text, as in banners), text (accent
// label, underlined on hover) and icon (28 × 28 target and hover square, 16 px icon, toggled state; always with a
// tooltip and an accessible name). Hover and press change in 120 ms (at once with Reduce motion & effects); keyboard
// focus draws a 2 px accent ring outside the shape (inside an icon button's square); disabled draws at 40 % opacity.
class SidemanButton final : public juce::Button
{
public:
    enum class Kind
    {
        primary,
        secondary,
        text,
        icon,
        toggle, // on or off with an icon and a label (Compare): hairline-bordered, accent-tinted while on
    };

    using Clock = std::function<double()>; // milliseconds

    // `label` is the visible text, or for an icon button its accessible name and tooltip title.
    SidemanButton(
        Kind kind, const juce::String& label, std::string_view iconName = {},
        Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });

    void setBusy(bool busy);

    [[nodiscard]] bool isBusy() const noexcept { return busy; }

    [[nodiscard]] Kind kind() const noexcept { return buttonKind; }

    // The small primary or secondary button (28 px tall, caption text, 12 px padding) or icon button (14 px icon).
    void setSmall(bool small);

    [[nodiscard]] bool isSmall() const noexcept { return small; }

    // A text button in the secondary text colour, primary on hover (the dimension menus, More options); otherwise
    // text buttons use the accent colour.
    void setQuiet(bool quiet);

    [[nodiscard]] bool isQuiet() const noexcept { return quiet; }

    // An icon button filled with the accent colour, beside a primary button (Grab's track picker, UX_SPEC §6.2).
    void setFilled(bool filled);

    // A text button's icon after its label (More options' chevron), turned over while `flipped` (its popover open).
    void setTrailingIcon(std::string_view name);
    void setTrailingFlipped(bool flipped);
    // The shortcut a filled button shows after its label ("Ctrl+Enter", "⌘↩").
    void setShortcut(const juce::String& keys);

    [[nodiscard]] const juce::String& shortcutText() const noexcept { return shortcut; }

    // How far the hover state is drawn now (0…1).
    [[nodiscard]] float hoverAmount() const;
    // The width the button needs for its label (text and primary/secondary), or the icon target.
    [[nodiscard]] int idealWidth() const;
    // The height the button needs, with the focus ring's margin outside primary, secondary and text buttons.
    [[nodiscard]] int idealHeight() const noexcept;

protected:
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;
    void buttonStateChanged() override;

private:
    void paintFilled(juce::Graphics& g, juce::Rectangle<float> area, bool down) const;
    void paintText(juce::Graphics& g, juce::Rectangle<float> area, bool down) const;
    void paintIcon(juce::Graphics& g, juce::Rectangle<float> area, bool down) const;
    void paintToggle(juce::Graphics& g, juce::Rectangle<float> area, bool down) const;
    void paintSpinner(juce::Graphics& g, juce::Rectangle<float> area) const;
    [[nodiscard]] const tokens::TextStyle& labelStyle() const noexcept;

    Kind buttonKind;
    std::string icon;
    Clock now;
    std::string trailing;
    juce::String shortcut;
    bool busy = false;
    bool small = false;
    bool quiet = false;
    bool filled = false;
    bool trailingFlipped = false;
    bool hovered = false;
    TransitionClock hoverClock;
    juce::VBlankAttachment frames;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
