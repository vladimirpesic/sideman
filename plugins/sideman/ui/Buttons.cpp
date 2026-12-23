#include "ui/Buttons.h"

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
    if (kind == Kind::icon)
        setTooltip(label);
    setSize(idealWidth(), idealHeight());
}

void SidemanButton::setSmall(bool shouldBeSmall)
{
    small = shouldBeSmall && buttonKind != Kind::text;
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
    case Kind::icon:
        break;
    }
    return tokens::layout::hitTarget;
}

void SidemanButton::setBusy(bool shouldBeBusy)
{
    busy = shouldBeBusy && buttonKind == Kind::primary;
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
    return static_cast<int>(
        std::ceil(juce::GlyphArrangement::getStringWidth(font, getButtonText()) + padding + (2.0f * focusRing)));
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
    if (busy)
    {
        paintSpinner(g, area);
        return;
    }
    g.setColour(primary ? palette.onAccent : palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(labelStyle())));
    g.drawText(getButtonText(), area, juce::Justification::centred, true);
}

void SidemanButton::paintText(juce::Graphics& g, juce::Rectangle<float> area, bool down) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const juce::Font font(look.typography().font(tokens::type::body));
    g.setColour(down ? palette.accentPressed : palette.accentText.interpolatedWith(palette.accentHover, hoverAmount()));
    g.setFont(font);
    g.drawText(getButtonText(), area, juce::Justification::centredLeft, true);
    if (hoverAmount() > 0.0f)
    {
        const float width = std::min(area.getWidth(), juce::GlyphArrangement::getStringWidth(font, getButtonText()));
        const float baseline = area.getCentreY() + (font.getAscent() / 2.0f) + 1.0f;
        g.setOpacity(hoverAmount());
        g.fillRect(area.getX(), baseline, width, 1.0f);
    }
}

void SidemanButton::paintIcon(juce::Graphics& g, juce::Rectangle<float> area, bool down) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    if (getToggleState() || hoverAmount() > 0.0f || down)
    {
        const float amount = getToggleState() || down ? 1.0f : hoverAmount();
        g.setColour(palette.surface2.withMultipliedAlpha(amount));
        g.fillRoundedRectangle(area, tokens::radius::small);
    }
    const auto tint = getToggleState() ? palette.accentText : palette.textPrimary;
    if (const auto drawable = ui::icon(icon, tint))
    {
        const float pixels = small ? smallIconPixels : iconPixels;
        drawable->drawWithin(g, area.withSizeKeepingCentre(pixels, pixels), juce::RectanglePlacement::centred, 1.0f);
    }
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
    g.setColour(look.palette().onAccent);
    g.strokePath(arc, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace sideman::ui
