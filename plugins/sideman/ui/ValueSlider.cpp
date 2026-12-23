#include "ui/ValueSlider.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float disabledOpacity = 0.4f;
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float readoutGap = tokens::spacing::s;
constexpr float hoverHalo = 0.12f; // the halo's opacity on hover; twice that while dragging

class SliderValue final : public juce::AccessibilityValueInterface
{
public:
    explicit SliderValue(ValueSlider& owner)
        : slider(&owner)
    {
    }

    [[nodiscard]] bool isReadOnly() const override { return !slider->isEnabled(); }

    [[nodiscard]] double getCurrentValue() const override { return slider->value(); }

    void setValue(double newValue) override { slider->setValue(newValue, juce::sendNotification); }

    [[nodiscard]] juce::String getCurrentValueAsString() const override { return slider->readout(); }

    void setValueAsString(const juce::String& newValue) override { setValue(newValue.getDoubleValue()); }

    [[nodiscard]] AccessibleValueRange getRange() const override
    {
        const auto& range = slider->range();
        return {{.min = range.minimum, .max = range.maximum}, range.step};
    }

private:
    ValueSlider* slider; // the slider owns the handler that owns this
};
} // namespace

ValueSlider::ValueSlider(const juce::String& name, Range range, Formatter formatter, Clock clock)
    : limits(range)
    , format(std::move(formatter))
    , now(std::move(clock))
    , current(range.minimum)
    , frames(this,
             [this]
             {
                 if (!hover.finished(now()))
                     repaint();
             })
{
    setTitle(name);
    setWantsKeyboardFocus(true);
    setSize(240, tokens::layout::hitTarget);
}

ValueSlider::~ValueSlider() = default;

double ValueSlider::snapped(double value, double step) const noexcept
{
    const double clamped = std::clamp(value, limits.minimum, limits.maximum);
    if (step <= 0.0)
        return clamped;
    const double snappedValue = limits.minimum + (std::round((clamped - limits.minimum) / step) * step);
    return std::clamp(snappedValue, limits.minimum, limits.maximum);
}

void ValueSlider::setValue(double value, juce::NotificationType notification)
{
    const double next = snapped(value, limits.fineStep);
    if (next == current)
        return;
    current = next;
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
    repaint();
    if (notification != juce::dontSendNotification && changed)
        changed(current);
}

juce::String ValueSlider::readout() const
{
    return format ? format(current) : juce::String(current);
}

int ValueSlider::readoutWidth() const
{
    const juce::Font font(lookOf(*this, &fallbackLook.get()).typography().font(tokens::type::numeric));
    float width = 0.0f;
    for (const double end : {limits.minimum, limits.maximum, limits.minimum + limits.fineStep})
    {
        const auto text = format ? format(end) : juce::String(end);
        width = std::max(width, juce::GlyphArrangement::getStringWidth(font, text));
    }
    return static_cast<int>(std::ceil(width));
}

juce::Rectangle<float> ValueSlider::trackBounds() const
{
    // The thumb's halo stays inside the component at both ends.
    const float inset = haloDiameter / 2.0f;
    const float right = static_cast<float>(getWidth()) - static_cast<float>(readoutWidth()) - readoutGap - inset;
    return {inset, (static_cast<float>(getHeight()) - trackHeight) / 2.0f, std::max(0.0f, right - inset), trackHeight};
}

juce::Rectangle<float> ValueSlider::thumbBounds() const
{
    const auto track = trackBounds();
    const double span = limits.maximum - limits.minimum;
    const auto proportion = static_cast<float>(span > 0.0 ? (current - limits.minimum) / span : 0.0);
    return juce::Rectangle<float>(thumbDiameter, thumbDiameter)
        .withCentre({track.getX() + (track.getWidth() * proportion), track.getCentreY()});
}

float ValueSlider::haloAmount() const
{
    if (dragging)
        return 1.0f;
    const float progress = hover.progress(now());
    return 0.5f * (hovered ? progress : 1.0f - progress);
}

void ValueSlider::setTooltip(const juce::String& tooltip)
{
    juce::SettableTooltipClient::setTooltip(tooltip);
    setDescription(tooltip);
}

void ValueSlider::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto track = trackBounds();
    const auto thumb = thumbBounds();
    const float radius = trackHeight / 2.0f;
    if (!isEnabled())
        g.beginTransparencyLayer(disabledOpacity);
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(track, radius);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(track.reduced(0.5f), radius - 0.5f, 1.0f);
    g.setColour(palette.accentFill);
    g.fillRoundedRectangle(track.withRight(thumb.getCentreX()), radius);
    if (const float halo = haloAmount(); halo > 0.0f)
    {
        g.setColour(palette.accent.withMultipliedAlpha(2.0f * hoverHalo * halo));
        g.fillEllipse(juce::Rectangle<float>(haloDiameter, haloDiameter).withCentre(thumb.getCentre()));
    }
    g.setColour(palette.accentFill);
    g.fillEllipse(thumb);
    g.setColour(palette.textSecondary);
    g.setFont(juce::Font(look.typography().font(tokens::type::numeric)));
    g.drawText(readout(), getLocalBounds().toFloat().withLeft(static_cast<float>(getWidth() - readoutWidth())),
               juce::Justification::centredRight, false);
    if (!isEnabled())
        g.endTransparencyLayer();
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawEllipse(thumb.expanded(focusRing), focusRing);
    }
}

double ValueSlider::valueAt(float x, bool fine) const
{
    const auto track = trackBounds();
    const float proportion = track.getWidth() > 0.0f ? (x - track.getX()) / track.getWidth() : 0.0f;
    const double raw =
        limits.minimum + ((limits.maximum - limits.minimum) * static_cast<double>(std::clamp(proportion, 0.0f, 1.0f)));
    return snapped(raw, fine ? limits.fineStep : limits.step);
}

void ValueSlider::change(double value)
{
    setValue(value, juce::sendNotification);
}

void ValueSlider::setHovered(bool shouldBeHovered)
{
    if (hovered == shouldBeHovered)
        return;
    hovered = shouldBeHovered;
    hover.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::hoverPress));
    repaint();
}

void ValueSlider::mouseEnter(const juce::MouseEvent& /*event*/)
{
    setHovered(true);
}

void ValueSlider::mouseExit(const juce::MouseEvent& /*event*/)
{
    setHovered(false);
}

void ValueSlider::mouseDown(const juce::MouseEvent& event)
{
    if (!isEnabled())
        return;
    dragging = true;
    change(valueAt(event.position.x, event.mods.isShiftDown()));
}

void ValueSlider::mouseDrag(const juce::MouseEvent& event)
{
    if (dragging)
        change(valueAt(event.position.x, event.mods.isShiftDown()));
}

void ValueSlider::mouseUp(const juce::MouseEvent& /*event*/)
{
    dragging = false;
    repaint();
}

bool ValueSlider::keyPressed(const juce::KeyPress& key)
{
    if (!isEnabled())
        return false;
    const int code = key.getKeyCode();
    const double step = key.getModifiers().isShiftDown() ? limits.fineStep : limits.step;
    if (code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey)
        change(current + step);
    else if (code == juce::KeyPress::leftKey || code == juce::KeyPress::downKey)
        change(current - step);
    else if (code == juce::KeyPress::homeKey)
        change(limits.minimum);
    else if (code == juce::KeyPress::endKey)
        change(limits.maximum);
    else
        return false;
    return true;
}

void ValueSlider::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void ValueSlider::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

void ValueSlider::enablementChanged()
{
    dragging = false;
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> ValueSlider::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(
        *this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
        juce::AccessibilityHandler::Interfaces{std::make_unique<SliderValue>(*this)});
}
} // namespace sideman::ui
