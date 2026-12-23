#pragma once

#include "ui/Motion.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sideman::ui
{
// The editor's look (task P6.5): the theme's palette, the typography and Reduce motion & effects, set on the editor and
// inherited by every Sideman component, which reads it through lookOf().
class SidemanLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit SidemanLookAndFeel(const tokens::Theme& theme = tokens::dark, bool reduced = false);

    void setTheme(const tokens::Theme& theme);

    void setReduceMotion(bool reduced) noexcept { reducedMotion = reduced; }

    // Show tips and hints (UX_SPEC §6.13): the tooltips' tip lines.
    void setShowTips(bool show) noexcept { tipsShown = show; }

    // Tooltips (UX_SPEC §8): the title in bold, the body, then the tip line in the accent colour unless tips are off.
    juce::Rectangle<int> getTooltipBounds(const juce::String& text, juce::Point<int> screenPosition,
                                          juce::Rectangle<int> parentArea) override;
    void drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) override;

    // Choice lists and menus in the body type (Settings).
    juce::Font getComboBoxFont(juce::ComboBox& box) override;
    juce::Font getPopupMenuFont() override;
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override;

    [[nodiscard]] const Palette& palette() const noexcept { return colours; }

    [[nodiscard]] const tokens::Theme& theme() const noexcept { return *current; }

    [[nodiscard]] const Typography& typography() const noexcept { return *fonts; }

    [[nodiscard]] bool reduceMotion() const noexcept { return reducedMotion; }

    // The adaptive quality monitor reduced the effects (until the window opens again).
    void setEffectsDegraded(bool degraded) noexcept { effectsDegraded = degraded; }

    // Glass, noise and level-2 shadows give way to opaque surfaces and the level-1 shadow (UX_SPEC §12): with Reduce
    // motion & effects, or when the adaptive quality monitor degraded them.
    [[nodiscard]] bool reducedEffects() const noexcept { return reducedMotion || effectsDegraded; }

    // The shadow of a raised surface: level 2, or level 1 with reduced effects.
    [[nodiscard]] const tokens::Shadow& raisedShadow() const noexcept
    {
        return reducedEffects() ? current->level1 : current->level2;
    }

    [[nodiscard]] MotionSpec motion(Transition transition) const noexcept
    {
        return motionFor(transition, reducedMotion);
    }

private:
    const tokens::Theme* current = &tokens::dark;
    Palette colours;
    juce::SharedResourcePointer<Typography> fonts;
    bool reducedMotion = false;
    bool tipsShown = true;

    [[nodiscard]] juce::TextLayout tooltipLayout(const juce::String& text, float width) const;
    bool effectsDegraded = false;
};

// The look a component is drawn with: its own or an ancestor's SidemanLookAndFeel, else `fallback` (each component
// keeps a juce::SharedResourcePointer<SidemanLookAndFeel> for that, so no look outlives the UI).
const SidemanLookAndFeel& lookOf(const juce::Component& component, const SidemanLookAndFeel* fallback);
} // namespace sideman::ui
