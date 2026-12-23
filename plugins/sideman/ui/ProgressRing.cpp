#include "ui/ProgressRing.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr double sweepArc = 0.3;   // the indeterminate arc, in turns (the prototype's 70 % dash offset)
constexpr float trackTint = 0.12f; // the track: 12 % primary text
constexpr float percentMinimum = 24.0f;
constexpr float tickShare = 0.45f; // the tick's size in the ring
// The percentage inside the large ring: caption strong at 10 px with tabular figures, as in the prototype.
constexpr tokens::TextStyle percentStyle{.size = 10.0f,
                                         .lineHeight = 12.0f,
                                         .weight = tokens::type::captionStrong.weight,
                                         .opticalSize = tokens::type::captionStrong.opticalSize,
                                         .tracking = 0.0f,
                                         .uppercase = false,
                                         .tabular = true};

// The fraction-th part of the circle from `startTurns`, clockwise from 12 o'clock.
juce::Path arc(juce::Rectangle<float> circle, double startTurns, double turns)
{
    const auto start = static_cast<float>(startTurns * 2.0 * std::numbers::pi);
    const auto end = static_cast<float>((startTurns + turns) * 2.0 * std::numbers::pi);
    juce::Path path;
    path.addCentredArc(circle.getCentreX(), circle.getCentreY(), circle.getWidth() / 2.0f, circle.getHeight() / 2.0f,
                       0.0f, start, end, true);
    return path;
}

class RingValue final : public juce::AccessibilityRangedNumericValueInterface
{
public:
    explicit RingValue(const ProgressRing& owner)
        : ring(&owner)
    {
    }

    [[nodiscard]] bool isReadOnly() const override { return true; }

    [[nodiscard]] double getCurrentValue() const override
    {
        return ring->state() == ProgressRing::State::done ? 1.0 : ring->target();
    }

    void setValue(double /*newValue*/) override {}

    [[nodiscard]] AccessibleValueRange getRange() const override { return {{.min = 0.0, .max = 1.0}, 0.01}; }

private:
    const ProgressRing* ring; // the ring owns the handler that owns this
};
} // namespace

ProgressRing::ProgressRing(float ringDiameter, Clock clock)
    : diameter(ringDiameter)
    , now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (animating())
                     repaint();
             })
{
    const int side = static_cast<int>(std::ceil(diameter + (2.0f * focusRing)));
    setSize(side, side);
}

ProgressRing::~ProgressRing() = default;

void ProgressRing::setProgress(double fraction)
{
    changeTo(State::determinate, std::clamp(fraction, 0.0, 1.0));
}

void ProgressRing::setIndeterminate()
{
    changeTo(State::indeterminate, goal);
}

void ProgressRing::setDone()
{
    changeTo(State::done, 1.0);
}

void ProgressRing::setCancelled()
{
    // The arc keeps the last progress it was given (it finishes easing there) and turns secondary.
    changeTo(State::cancelled, current == State::indeterminate ? 0.0 : goal);
}

void ProgressRing::changeTo(State next, double fraction)
{
    if (next == current && fraction == goal)
        return;
    from = shownFraction();
    current = next;
    goal = fraction;
    fill.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::stateChange));
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
    repaint();
}

double ProgressRing::shownFraction() const
{
    // With Reduce motion & effects the ring shows the value at once ("static ring with percentage").
    if (lookOf(*this, &fallbackLook.get()).reduceMotion())
        return goal;
    return from + ((goal - from) * static_cast<double>(fill.progress(now())));
}

double ProgressRing::sweepTurns() const
{
    if (lookOf(*this, &fallbackLook.get()).reduceMotion())
        return 0.0;
    const double period = tokens::motion::shimmerPeriodMs;
    return std::fmod(now(), period) / period;
}

juce::String ProgressRing::percentText() const
{
    if (current != State::determinate || diameter < percentMinimum)
        return {};
    return juce::String(juce::roundToInt(shownFraction() * 100.0)) + "%";
}

void ProgressRing::setTooltip(const juce::String& tooltip)
{
    juce::SettableTooltipClient::setTooltip(tooltip);
    setDescription(tooltip);
}

float ProgressRing::strokeWidth() const noexcept
{
    return diameter > percentMinimum ? 3.0f : 2.0f;
}

void ProgressRing::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const float stroke = strokeWidth();
    const auto bounds = getLocalBounds().toFloat().withSizeKeepingCentre(diameter, diameter);
    const auto circle = bounds.reduced(stroke / 2.0f);
    const juce::PathStrokeType line(stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour(palette.textPrimary.withAlpha(trackTint));
    g.drawEllipse(circle, stroke);
    switch (current)
    {
    case State::determinate:
    case State::cancelled:
        if (const double shown = shownFraction(); shown > 0.0)
        {
            g.setColour(current == State::cancelled ? palette.textSecondary : palette.accent);
            g.strokePath(arc(circle, 0.0, shown), line);
        }
        break;
    case State::indeterminate:
        g.setColour(palette.accent);
        g.strokePath(arc(circle, sweepTurns(), sweepArc), line);
        break;
    case State::done:
        g.setColour(palette.accent);
        g.strokePath(arc(circle, 0.0, 1.0), line);
        if (const auto tick = icon(tokens::icons::check, palette.accent))
        {
            const float side = diameter * tickShare;
            tick->drawWithin(g, bounds.withSizeKeepingCentre(side, side), juce::RectanglePlacement::centred, 1.0f);
        }
        break;
    }
    if (const auto percent = percentText(); percent.isNotEmpty())
    {
        g.setColour(palette.textPrimary);
        g.setFont(juce::Font(look.typography().font(percentStyle)));
        g.drawText(percent, bounds, juce::Justification::centred, false);
    }
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawEllipse(bounds.expanded(focusRing / 2.0f), focusRing);
    }
}

bool ProgressRing::keyPressed(const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey || !cancelRequested)
        return false;
    cancelRequested();
    return true;
}

void ProgressRing::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void ProgressRing::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> ProgressRing::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(
        *this, juce::AccessibilityRole::progressBar, juce::AccessibilityActions(),
        juce::AccessibilityHandler::Interfaces{std::make_unique<RingValue>(*this)});
}

bool ProgressRing::animating() const
{
    if (current == State::indeterminate)
        return !lookOf(*this, &fallbackLook.get()).reduceMotion();
    return !fill.finished(now());
}
} // namespace sideman::ui
