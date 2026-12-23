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
    // Choice lists (Settings), their menus and scroll bars in the theme's colours.
    setColour(juce::ComboBox::backgroundColourId, colours.surface2);
    setColour(juce::ComboBox::textColourId, colours.textPrimary);
    setColour(juce::ComboBox::outlineColourId, colours.hairline);
    setColour(juce::ComboBox::arrowColourId, colours.textSecondary);
    setColour(juce::ComboBox::focusedOutlineColourId, colours.accent);
    setColour(juce::PopupMenu::backgroundColourId, colours.surface1.withAlpha(1.0f));
    setColour(juce::PopupMenu::textColourId, colours.textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colours.accentFill);
    setColour(juce::PopupMenu::highlightedTextColourId, colours.textPrimary);
    setColour(juce::ScrollBar::thumbColourId, colours.textSecondary.withAlpha(0.5f));
}

juce::Font SidemanLookAndFeel::getComboBoxFont(juce::ComboBox& /*box*/)
{
    return {fonts->font(tokens::type::body)};
}

juce::Font SidemanLookAndFeel::getPopupMenuFont()
{
    return {fonts->font(tokens::type::body)};
}

void SidemanLookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    constexpr int inset = 10;
    constexpr int arrowSpace = 28;
    label.setBounds(inset, 1, box.getWidth() - inset - arrowSpace, box.getHeight() - 2);
    label.setFont(getComboBoxFont(box));
}

const SidemanLookAndFeel& lookOf(const juce::Component& component, const SidemanLookAndFeel* fallback)
{
    if (const auto* look = dynamic_cast<const SidemanLookAndFeel*>(&component.getLookAndFeel()))
        return *look;
    return *fallback;
}
} // namespace sideman::ui
