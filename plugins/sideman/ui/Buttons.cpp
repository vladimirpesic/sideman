#include "ui/Buttons.h"

#include "ui/Theme.h"

#include <cmath>
#include <numbers>

namespace sideman::ui
{
namespace
{
constexpr float disabledOpacity = 0.4f;
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float iconPixels = static_cast<float>(tokens::layout::iconSize);
constexpr float smallIconPixels = 14.0f; // the prototype's small icon button (banners)
constexpr float spinnerDiameter = 14.0f;
constexpr float spinnerArc = 1.5f * std::numbers::pi_v<float>;
constexpr double spinnerPeriodMs = 1000.0;
constexpr float filledHeight = 32.0f;
constexpr float textHeight = 24.0f; // the prototype's text-button minimum
constexpr float textIconPixels = 14.0f;
constexpr float toggleHeight = 26.0f; // the prototype's toggle-button
constexpr float togglePadding = 8.0f; // spacing-s on either side
constexpr float pillTint = 0.24f;     // while on: 24 % accent over surface 2, as the segmented control's pill
constexpr float toggleBorder = 0.6f;  // while on: the border in the accent at 60 %
constexpr float textIconGap = 6.0f;
constexpr float shortcutGap = 8.0f;
constexpr float shortcutOpacity = 0.8f;
} // namespace

SidemanButton::SidemanButton(Kind kind, const juce::String& label, std::string_view iconName, Clock clock)
    : juce::Button(label)
    , buttonKind(kind)
    , icon(iconName)
    , now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (busy || !hoverClock.finished(now()))
                     repaint();
             })
{
    setTitle(label);
    setWantsKeyboardFocus(true);
    setClickingTogglesState(kind == Kind::toggle);
    if (kind == Kind::icon)
        setTooltip(label);
    setSize(idealWidth(), idealHeight());
}

void SidemanButton::setSmall(bool shouldBeSmall)
{
    small = shouldBeSmall && buttonKind != Kind::text;
    repaint();
}

void SidemanButton::setQuiet(bool shouldBeQuiet)
{
    quiet = shouldBeQuiet;
    repaint();
}

void SidemanButton::setFilled(bool shouldBeFilled)
{
    filled = shouldBeFilled && buttonKind == Kind::icon;
    repaint();
}

void SidemanButton::setTrailingIcon(std::string_view name)
{
    trailing = name;
    repaint();
}

void SidemanButton::setTrailingFlipped(bool flipped)
{
    trailingFlipped = flipped;
    repaint();
}

void SidemanButton::setShortcut(const juce::String& keys)
{
    shortcut = keys;
    repaint();
}

int SidemanButton::idealHeight() const noexcept
{
    switch (buttonKind)
    {
    case Kind::primary:
    case Kind::secondary:
        return static_cast<int>((small ? static_cast<float>(tokens::layout::hitTarget) : filledHeight)
                                + (2.0f * focusRing));
    case Kind::text:
        return static_cast<int>(textHeight + (2.0f * focusRing));
    case Kind::toggle:
        return static_cast<int>(toggleHeight + (2.0f * focusRing));
    case Kind::icon:
        break;
    }
    return tokens::layout::hitTarget;
}

void SidemanButton::setBusy(bool shouldBeBusy)
{
    busy = shouldBeBusy && (buttonKind == Kind::primary || buttonKind == Kind::secondary);
    setEnabled(!busy);
    repaint();
}

float SidemanButton::hoverAmount() const
{
    const float progress = hoverClock.progress(now());
    return hovered ? progress : 1.0f - progress;
}

void SidemanButton::buttonStateChanged()
{
    const bool nowHovered = isOver() || isDown();
    if (nowHovered != hovered)
    {
        hovered = nowHovered;
        hoverClock.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::hoverPress));
    }
    repaint();
}

const tokens::TextStyle& SidemanButton::labelStyle() const noexcept
{
    if (buttonKind == Kind::text)
        return tokens::type::body;
    if (buttonKind == Kind::toggle)
        return tokens::type::captionStrong;
    return small ? tokens::type::captionStrong : tokens::type::bodyStrong;
}

int SidemanButton::idealWidth() const
{
    if (buttonKind == Kind::icon)
        return tokens::layout::hitTarget;
    const auto& look = lookOf(*this, &fallbackLook.get());
    const juce::Font font(look.typography().font(labelStyle()));
    // The label is drawn inside the focus ring's inset; filled buttons add their padding inside the pill.
    const float padding = buttonKind == Kind::text ? 0.0f : 2.0f * (small ? tokens::spacing::m : tokens::spacing::l);
    float extra = 0.0f;
    if (buttonKind == Kind::toggle)
        return static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(font, getButtonText())
                                          + (icon.empty() ? 0.0f : textIconPixels + textIconGap)
                                          + (2.0f * togglePadding) + (2.0f * focusRing)));
    if (buttonKind == Kind::text)
        extra = (icon.empty() ? 0.0f : textIconPixels + textIconGap)
                + (trailing.empty() ? 0.0f : textIconGap + textIconPixels);
    else if (shortcut.isNotEmpty())
        extra = shortcutGap
                + juce::GlyphArrangement::getStringWidth(juce::Font(look.typography().font(tokens::type::caption)),
                                                         shortcut);
    if (busy && buttonKind == Kind::secondary)
        extra += spinnerDiameter + textIconGap; // the spinner before the label
    return static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(font, getButtonText()) + padding + extra
                                      + (2.0f * focusRing)));
}

void SidemanButton::paintButton(juce::Graphics& g, bool /*highlighted*/, bool down)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    // An icon button's square fills its target; the others keep the focus ring's margin outside their shape.
    const auto bounds =
        buttonKind == Kind::icon ? getLocalBounds().toFloat() : getLocalBounds().toFloat().reduced(focusRing);
    if (!isEnabled() && !busy)
        g.beginTransparencyLayer(disabledOpacity);
    switch (buttonKind)
    {
    case Kind::primary:
    case Kind::secondary:
        paintFilled(g, bounds, down);
        break;
    case Kind::text:
        paintText(g, bounds, down);
        break;
    case Kind::icon:
        paintIcon(g, bounds, down);
        break;
    case Kind::toggle:
        paintToggle(g, bounds, down);
        break;
    }
    if (!isEnabled() && !busy)
        g.endTransparencyLayer();
    if (hasKeyboardFocus(true))
    {
        g.setColour(look.palette().accent);
        if (buttonKind == Kind::icon)
            g.drawRoundedRectangle(bounds.reduced(focusRing / 2.0f), tokens::radius::small - (focusRing / 2.0f),
                                   focusRing);
        else
            g.drawRoundedRectangle(bounds.expanded(focusRing / 2.0f), tokens::radius::small + (focusRing / 2.0f),
                                   focusRing);
    }
}

void SidemanButton::paintFilled(juce::Graphics& g, juce::Rectangle<float> area, bool down) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const bool primary = buttonKind == Kind::primary;
    const auto rest = primary ? palette.accentFill : palette.surface2;
    const auto hover = primary ? palette.accentFillHover : palette.surface2.brighter(0.08f);
    const auto pressed = primary ? palette.accentFillPressed : palette.surface2.darker(0.08f);
    g.setColour(down ? pressed : rest.interpolatedWith(hover, hoverAmount()));
    g.fillRoundedRectangle(area, tokens::radius::small);
    if (!primary)
    {
        g.setColour(palette.hairline);
        g.drawRoundedRectangle(area.reduced(0.5f), tokens::radius::small, 1.0f);
    }
    if (busy && primary)
    {
        paintSpinner(g, area); // the label gives way to the spinner
        return;
    }
    if (busy)
    {
        // A secondary button keeps its label ("Polishing…") with the spinner before it.
        const juce::Font font(look.typography().font(labelStyle()));
        const float label = juce::GlyphArrangement::getStringWidth(font, getButtonText());
        auto row = area.withSizeKeepingCentre(std::min(area.getWidth(), spinnerDiameter + textIconGap + label),
                                              area.getHeight());
        paintSpinner(g, row.removeFromLeft(spinnerDiameter));
        row.removeFromLeft(textIconGap);
        g.setColour(palette.textPrimary);
        g.setFont(font);
        g.drawText(getButtonText(), row, juce::Justification::centredLeft, true);
        return;
    }
    g.setColour(primary ? palette.onAccent : palette.textPrimary);
    const juce::Font font(look.typography().font(labelStyle()));
    g.setFont(font);
    if (shortcut.isEmpty())
    {
        g.drawText(getButtonText(), area, juce::Justification::centred, true);
        return;
    }
    // The label, then the shortcut in caption type, centred together.
    const juce::Font caption(look.typography().font(tokens::type::caption));
    const float label = juce::GlyphArrangement::getStringWidth(font, getButtonText());
    const float hint = juce::GlyphArrangement::getStringWidth(caption, shortcut);
    auto row = area.withSizeKeepingCentre(std::min(area.getWidth(), label + shortcutGap + hint), area.getHeight());
    g.drawText(getButtonText(), row.removeFromLeft(label), juce::Justification::centredLeft, true);
    row.removeFromLeft(shortcutGap);
    g.setFont(caption);
    g.setOpacity(shortcutOpacity);
    g.drawText(shortcut, row, juce::Justification::centredLeft, true);
}

void SidemanButton::paintText(juce::Graphics& g, juce::Rectangle<float> area, bool down) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const juce::Font font(look.typography().font(tokens::type::body));
    // Quiet: secondary text, primary on hover; otherwise the accent colours.
    const auto rest = quiet ? palette.textSecondary : palette.accentText;
    const auto hover = quiet ? palette.textPrimary : palette.accentHover;
    const auto pressed = quiet ? palette.textPrimary : palette.accentPressed;
    const auto colour = down ? pressed : rest.interpolatedWith(hover, hoverAmount());
    auto row = area;
    if (!icon.empty())
    {
        if (auto drawable = ui::icon(icon, colour))
            drawable->drawWithin(
                g, row.removeFromLeft(textIconPixels).withSizeKeepingCentre(textIconPixels, textIconPixels),
                juce::RectanglePlacement::centred, 1.0f);
        row.removeFromLeft(textIconGap);
    }
    if (!trailing.empty())
    {
        auto end = row.removeFromRight(textIconPixels).withSizeKeepingCentre(textIconPixels, textIconPixels);
        row.removeFromRight(textIconGap);
        if (auto drawable = ui::icon(trailing, colour))
        {
            const juce::Graphics::ScopedSaveState state(g);
            if (trailingFlipped)
                g.addTransform(juce::AffineTransform::verticalFlip(end.getY() + end.getBottom()));
            drawable->drawWithin(g, end, juce::RectanglePlacement::centred, 1.0f);
        }
    }
    g.setColour(colour);
    g.setFont(font);
    g.drawText(getButtonText(), row, juce::Justification::centredLeft, true);
    if (hoverAmount() > 0.0f)
    {
        const float width = std::min(row.getWidth(), juce::GlyphArrangement::getStringWidth(font, getButtonText()));
        const float baseline = row.getCentreY() + (font.getAscent() / 2.0f) + 1.0f;
        g.setOpacity(hoverAmount());
        g.fillRect(row.getX(), baseline, width, 1.0f);
    }
}

void SidemanButton::paintIcon(juce::Graphics& g, juce::Rectangle<float> area, bool down) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    if (filled)
    {
        g.setColour(down ? palette.accentFillPressed
                         : palette.accentFill.interpolatedWith(palette.accentFillHover, hoverAmount()));
        g.fillRoundedRectangle(area, tokens::radius::small);
    }
    else if (getToggleState() || hoverAmount() > 0.0f || down)
    {
        const float amount = getToggleState() || down ? 1.0f : hoverAmount();
        g.setColour(palette.surface2.withMultipliedAlpha(amount));
        g.fillRoundedRectangle(area, tokens::radius::small);
    }
    auto tint = getToggleState() ? palette.accentText : palette.textPrimary;
    if (filled)
        tint = palette.onAccent;
    if (const auto drawable = ui::icon(icon, tint))
    {
        const float pixels = small ? smallIconPixels : iconPixels;
        drawable->drawWithin(g, area.withSizeKeepingCentre(pixels, pixels), juce::RectanglePlacement::centred, 1.0f);
    }
}

void SidemanButton::paintToggle(juce::Graphics& g, juce::Rectangle<float> area, bool down) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const bool on = getToggleState();
    auto fill = on ? palette.surface2.interpolatedWith(palette.accent, pillTint) : palette.surface2;
    fill = fill.interpolatedWith(fill.brighter(0.08f), down ? 1.0f : hoverAmount());
    g.setColour(fill);
    g.fillRoundedRectangle(area, tokens::radius::small);
    g.setColour(on ? palette.accent.withAlpha(toggleBorder) : palette.hairline);
    g.drawRoundedRectangle(area.reduced(0.5f), tokens::radius::small, 1.0f);
    auto row = area.reduced(togglePadding, 0.0f);
    if (!icon.empty())
    {
        if (auto drawable = ui::icon(icon, palette.textPrimary))
            drawable->drawWithin(
                g, row.removeFromLeft(textIconPixels).withSizeKeepingCentre(textIconPixels, textIconPixels),
                juce::RectanglePlacement::centred, 1.0f);
        row.removeFromLeft(textIconGap);
    }
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(labelStyle())));
    g.drawText(getButtonText(), row, juce::Justification::centredLeft, true);
}

void SidemanButton::paintSpinner(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto circle = area.withSizeKeepingCentre(spinnerDiameter, spinnerDiameter);
    // With Reduce motion & effects the ring stands still (UX_SPEC §12).
    const auto turns = look.reduceMotion() ? 0.0 : std::fmod(now(), spinnerPeriodMs) / spinnerPeriodMs;
    const auto start = static_cast<float>(turns * 2.0 * std::numbers::pi);
    juce::Path arc;
    arc.addCentredArc(circle.getCentreX(), circle.getCentreY(), spinnerDiameter / 2.0f, spinnerDiameter / 2.0f, 0.0f,
                      start, start + spinnerArc, true);
    g.setColour(buttonKind == Kind::primary ? look.palette().onAccent : look.palette().textPrimary);
    g.strokePath(arc, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace sideman::ui
