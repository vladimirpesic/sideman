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

    [[nodiscard]] const Palette& palette() const noexcept { return colours; }

    [[nodiscard]] const tokens::Theme& theme() const noexcept { return *current; }

    [[nodiscard]] const Typography& typography() const noexcept { return *fonts; }

    [[nodiscard]] bool reduceMotion() const noexcept { return reducedMotion; }

    [[nodiscard]] MotionSpec motion(Transition transition) const noexcept
    {
        return motionFor(transition, reducedMotion);
    }

private:
    const tokens::Theme* current = &tokens::dark;
    Palette colours;
    juce::SharedResourcePointer<Typography> fonts;
    bool reducedMotion = false;
};

// The look a component is drawn with: its own or an ancestor's SidemanLookAndFeel, else `fallback` (each component
// keeps a juce::SharedResourcePointer<SidemanLookAndFeel> for that, so no look outlives the UI).
const SidemanLookAndFeel& lookOf(const juce::Component& component, const SidemanLookAndFeel* fallback);
} // namespace sideman::ui
