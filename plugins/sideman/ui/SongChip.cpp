#include "ui/SongChip.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float padding = tokens::spacing::s;
constexpr float gap = 6.0f;
constexpr float iconPixels = 14.0f;
constexpr float skeletonWidth = 72.0f;
constexpr float wideSkeletonWidth = 132.0f;
constexpr float hoverTint = 0.08f;   // hover: 8 % primary text over surface 2
constexpr float shimmerTint = 0.10f; // the shimmer's highlight: 10 % primary text over surface 2
// The value: caption size in the numeric style's weight with tabular figures, as in the prototype.
constexpr tokens::TextStyle valueStyle{.size = tokens::type::caption.size,
                                       .lineHeight = tokens::type::caption.lineHeight,
                                       .weight = tokens::type::numeric.weight,
                                       .opticalSize = tokens::type::numeric.opticalSize,
                                       .tracking = 0.0f,
                                       .uppercase = false,
                                       .tabular = true};
} // namespace

SongChip::SongChip(Clock clock)
    : now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (shimmerPosition() >= 0.0f || !hover.finished(now()))
                     repaint();
             })
{
    setWantsKeyboardFocus(true);
    setSize(idealWidth(), idealHeight());
}

SongChip::~SongChip() = default;

void SongChip::setValue(const juce::String& value, std::string_view symbol)
{
    text = value;
    iconName = symbol;
    loading = false;
    setTitle(value);
    setSize(idealWidth(), idealHeight());
    repaint();
}

void SongChip::setLoading(Skeleton width)
{
    loading = true;
    skeleton = width;
    setSize(idealWidth(), idealHeight());
    repaint();
}

void SongChip::setWarning(bool shouldWarn)
{
    warning = shouldWarn;
    setSize(idealWidth(), idealHeight());
    repaint();
}

void SongChip::setInteractive(bool shouldBeInteractive)
{
    interactive = shouldBeInteractive;
    setMouseCursor(interactive ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    invalidateAccessibilityHandler();
    repaint();
}

void SongChip::setTooltip(const juce::String& tooltip)
{
    juce::SettableTooltipClient::setTooltip(tooltip);
    setDescription(tooltip);
}

int SongChip::idealWidth() const
{
    if (loading)
        return static_cast<int>((skeleton == Skeleton::wide ? wideSkeletonWidth : skeletonWidth) + (2.0f * focusRing));
    const juce::Font font(lookOf(*this, &fallbackLook.get()).typography().font(valueStyle));
    float width = (2.0f * padding) + std::ceil(juce::GlyphArrangement::getStringWidth(font, text));
    if (!iconName.empty())
        width += iconPixels + gap;
    if (warning)
        width += gap + iconPixels;
    return static_cast<int>(std::min(width + 2.0f, maximumWidth) + (2.0f * focusRing)); // + the hairline
}

int SongChip::idealHeight() noexcept
{
    return static_cast<int>(pillHeight + (2.0f * focusRing));
}

float SongChip::shimmerPosition() const
{
    if (!loading || lookOf(*this, &fallbackLook.get()).reduceMotion())
        return -1.0f;
    const double period = tokens::motion::shimmerPeriodMs;
    return static_cast<float>(std::fmod(now(), period) / period);
}

float SongChip::hoverAmount() const
{
    const float progress = hover.progress(now());
    return hovered ? progress : 1.0f - progress;
}

void SongChip::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto pill = getLocalBounds().toFloat().reduced(focusRing).withSizeKeepingCentre(
        static_cast<float>(getWidth()) - (2.0f * focusRing), pillHeight);
    const float radius = tokens::radius::small;
    if (loading)
    {
        g.setColour(palette.surface2);
        g.fillRoundedRectangle(pill, radius);
        if (const float position = shimmerPosition(); position >= 0.0f)
        {
            // A highlight as wide as the pill sweeps from its right edge to past its left (the prototype's gradient).
            const float centre = pill.getRight() - (position * 2.0f * pill.getWidth()) + (pill.getWidth() / 2.0f);
            const auto highlight = palette.surface2.interpolatedWith(palette.textPrimary, shimmerTint);
            juce::ColourGradient gradient(palette.surface2, centre - (pill.getWidth() / 2.0f), 0.0f, palette.surface2,
                                          centre + (pill.getWidth() / 2.0f), 0.0f, false);
            gradient.addColour(0.5, highlight);
            g.setGradientFill(gradient);
            g.fillRoundedRectangle(pill, radius);
        }
        return;
    }
    const auto fill =
        palette.surface2.interpolatedWith(palette.textPrimary, hoverTint * (interactive ? hoverAmount() : 0.0f));
    g.setColour(fill);
    g.fillRoundedRectangle(pill, radius);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(pill.reduced(0.5f), radius, 1.0f);
    auto content = pill.reduced(padding, 0.0f);
    if (!iconName.empty())
    {
        if (const auto drawable = icon(iconName, palette.textSecondary))
        {
            drawable->drawWithin(g, content.removeFromLeft(iconPixels).withSizeKeepingCentre(iconPixels, iconPixels),
                                 juce::RectanglePlacement::centred, 1.0f);
        }
        content.removeFromLeft(gap);
    }
    if (warning)
    {
        if (const auto drawable = icon(tokens::icons::warning, palette.warning))
        {
            drawable->drawWithin(g, content.removeFromRight(iconPixels).withSizeKeepingCentre(iconPixels, iconPixels),
                                 juce::RectanglePlacement::centred, 1.0f);
        }
        content.removeFromRight(gap);
    }
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(valueStyle)));
    g.drawText(text, content, juce::Justification::centredLeft, true);
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(pill.expanded(focusRing / 2.0f), radius + (focusRing / 2.0f), focusRing);
    }
}

void SongChip::setHovered(bool shouldBeHovered)
{
    if (hovered == shouldBeHovered)
        return;
    hovered = shouldBeHovered;
    hover.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::hoverPress));
    repaint();
}

void SongChip::mouseEnter(const juce::MouseEvent& /*event*/)
{
    setHovered(true);
}

void SongChip::mouseExit(const juce::MouseEvent& /*event*/)
{
    setHovered(false);
}

void SongChip::mouseUp(const juce::MouseEvent& event)
{
    if (getLocalBounds().contains(event.getPosition()) && !event.mods.isPopupMenu())
        open();
}

bool SongChip::keyPressed(const juce::KeyPress& key)
{
    if (!interactive || loading || (key != juce::KeyPress::spaceKey && key != juce::KeyPress::returnKey))
        return false;
    open();
    return true;
}

void SongChip::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void SongChip::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> SongChip::createAccessibilityHandler()
{
    if (!interactive)
        return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::staticText);
    return std::make_unique<juce::AccessibilityHandler>(
        *this, juce::AccessibilityRole::button,
        juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press, [this] { open(); }));
}

void SongChip::open()
{
    if (interactive && !loading && opened)
        opened();
}
} // namespace sideman::ui
