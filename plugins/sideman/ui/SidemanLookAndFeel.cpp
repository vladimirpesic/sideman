#include "ui/SidemanLookAndFeel.h"

namespace sideman::ui
{
SidemanLookAndFeel::SidemanLookAndFeel(const tokens::Theme& theme, bool reduced)
    : reducedMotion(reduced)
{
    setTheme(theme);
}

void SidemanLookAndFeel::setTheme(const tokens::Theme& theme)
{
    current = &theme;
    colours = paletteOf(theme);
    setColour(juce::ResizableWindow::backgroundColourId, colours.background);
    setColour(juce::Label::textColourId, colours.textPrimary);
    setColour(juce::TooltipWindow::backgroundColourId, colours.surface2);
    setColour(juce::TooltipWindow::textColourId, colours.textPrimary);
    setColour(juce::TooltipWindow::outlineColourId, colours.hairline);
}

const SidemanLookAndFeel& lookOf(const juce::Component& component, const SidemanLookAndFeel* fallback)
{
    if (const auto* look = dynamic_cast<const SidemanLookAndFeel*>(&component.getLookAndFeel()))
        return *look;
    return *fallback;
}
} // namespace sideman::ui
