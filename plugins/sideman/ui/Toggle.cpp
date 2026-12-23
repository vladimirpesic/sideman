#include "ui/Toggle.h"

#include "ui/Accessible.h"

#include <cmath>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float disabledOpacity = 0.4f;
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float thumbInset = (Toggle::trackHeight - Toggle::thumbDiameter) / 2.0f;
constexpr float labelGap = tokens::spacing::m;
} // namespace

Toggle::Toggle(const juce::String& label, Clock clock)
    : text(label)
    , now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (!slide.finished(now()))
                     repaint();
             })
{
    setTitle(label);
    setWantsKeyboardFocus(true);
    setSize(idealWidth(), tokens::layout::hitTarget);
}

Toggle::~Toggle() = default;

void Toggle::setOn(bool shouldBeOn, juce::NotificationType notification)
{
    if (shouldBeOn == on)
        return;
    on = shouldBeOn;
    slide.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::hoverPress));
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
    repaint();
    if (notification != juce::dontSendNotification && changed)
        changed(on);
}

float Toggle::onAmount() const
{
    const float progress = slide.progress(now());
    return on ? progress : 1.0f - progress;
}

void Toggle::setTooltip(const juce::String& tooltip)
{
    juce::SettableTooltipClient::setTooltip(tooltip);
    setDescription(tooltip);
}

int Toggle::idealWidth() const
{
    const juce::Font font(lookOf(*this, &fallbackLook.get()).typography().font(tokens::type::body));
    return static_cast<int>(
        std::ceil(juce::GlyphArrangement::getStringWidth(font, text) + labelGap + trackWidth + (2.0f * focusRing)));
}

juce::Rectangle<float> Toggle::trackBounds() const
{
    const auto bounds = getLocalBounds().toFloat();
    return {bounds.getRight() - focusRing - trackWidth, bounds.getCentreY() - (trackHeight / 2.0f), trackWidth,
            trackHeight};
}

juce::Rectangle<float> Toggle::thumbBounds() const
{
    const auto track = trackBounds();
    const float travel = trackWidth - thumbDiameter - (2.0f * thumbInset);
    return {track.getX() + thumbInset + (travel * onAmount()), track.getY() + thumbInset, thumbDiameter, thumbDiameter};
}

void Toggle::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const float amount = onAmount();
    const auto track = trackBounds();
    const float radius = trackHeight / 2.0f;
    if (!isEnabled())
        g.beginTransparencyLayer(disabledOpacity);
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(tokens::type::body)));
    g.drawText(text, getLocalBounds().toFloat().withRight(track.getX() - labelGap), juce::Justification::centredLeft,
               true);
    g.setColour(palette.surface2.interpolatedWith(palette.accentFill, amount));
    g.fillRoundedRectangle(track, radius);
    if (amount < 1.0f)
    {
        g.setColour(palette.hairline.withMultipliedAlpha(1.0f - amount));
        g.drawRoundedRectangle(track.reduced(0.5f), radius - 0.5f, 1.0f);
    }
    g.setColour(palette.textSecondary.interpolatedWith(palette.onAccent, amount));
    g.fillEllipse(thumbBounds());
    if (!isEnabled())
        g.endTransparencyLayer();
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(track.expanded(focusRing / 2.0f), radius + (focusRing / 2.0f), focusRing);
    }
}

void Toggle::mouseUp(const juce::MouseEvent& event)
{
    if (isEnabled() && getLocalBounds().contains(event.getPosition()) && !event.mods.isPopupMenu())
        flip();
}

bool Toggle::keyPressed(const juce::KeyPress& key)
{
    if (!isEnabled() || (key != juce::KeyPress::spaceKey && key != juce::KeyPress::returnKey))
        return false;
    flip();
    return true;
}

void Toggle::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void Toggle::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

void Toggle::enablementChanged()
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> Toggle::createAccessibilityHandler()
{
    return std::make_unique<CheckableAccessibilityHandler>(
        *this, juce::AccessibilityRole::toggleButton,
        juce::AccessibilityActions().addAction(juce::AccessibilityActionType::toggle,
                                               [this]
                                               {
                                                   if (isEnabled())
                                                       flip();
                                               }),
        [this] { return on; });
}

void Toggle::flip()
{
    setOn(!on, juce::sendNotification);
}
} // namespace sideman::ui
