#include "ui/SidemanLookAndFeel.h"

#include <cmath>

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

namespace
{
constexpr float tooltipWidth = 300.0f;
constexpr float tooltipPadding = 10.0f;
constexpr int tooltipOffset = 18; // below the pointer
} // namespace

juce::TextLayout SidemanLookAndFeel::tooltipLayout(const juce::String& text, float width) const
{
    const auto lines = juce::StringArray::fromLines(text);
    juce::AttributedString attributed;
    attributed.setWordWrap(juce::AttributedString::byWord);
    const juce::Font title(fonts->font(tokens::type::bodyStrong));
    const juce::Font body(fonts->font(tokens::type::caption));
    for (int i = 0; i < lines.size(); ++i)
    {
        const bool tipLine = i >= 2;
        if (tipLine && !tipsShown)
            break;
        if (i > 0)
            attributed.append("\n", body, colours.textPrimary);
        attributed.append(lines[i], i == 0 ? title : body, tipLine ? colours.accent : colours.textPrimary);
    }
    juce::TextLayout layout;
    layout.createLayout(attributed, width);
    return layout;
}

juce::Rectangle<int> SidemanLookAndFeel::getTooltipBounds(const juce::String& text, juce::Point<int> screenPosition,
                                                          juce::Rectangle<int> parentArea)
{
    const auto layout = tooltipLayout(text, tooltipWidth);
    const auto width = static_cast<int>(std::ceil(layout.getWidth() + (2.0f * tooltipPadding)));
    const auto height = static_cast<int>(std::ceil(layout.getHeight() + (2.0f * tooltipPadding)));
    return juce::Rectangle<int>(screenPosition.x - (width / 2), screenPosition.y + tooltipOffset, width, height)
        .constrainedWithin(parentArea);
}

void SidemanLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto box = juce::Rectangle<int>(width, height).toFloat();
    g.setColour(colours.surface2.withAlpha(1.0f));
    g.fillRoundedRectangle(box, tokens::radius::small);
    g.setColour(colours.hairline);
    g.drawRoundedRectangle(box.reduced(0.5f), tokens::radius::small, 1.0f);
    tooltipLayout(text, tooltipWidth).draw(g, box.reduced(tooltipPadding));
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
