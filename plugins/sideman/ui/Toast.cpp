#include "ui/Toast.h"

#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float padding = 14.0f;
constexpr float iconSize = 18.0f;
constexpr float gap = 10.0f;
constexpr int tickMs = 100;
} // namespace

Toast::Toast(Clock clock)
    : now(std::move(clock))
    , actionButton(SidemanButton::Kind::text, {}, {}, now)
    , frames(this, [this] { frame(); })
{
    actionButton.setSmall(true);
    actionButton.onClick = [this]
    {
        auto action = onAction;
        hide();
        if (action)
            action();
    };
    addChildComponent(actionButton);
    setInterceptsMouseClicks(true, true);
    setVisible(false);
}

Toast::~Toast()
{
    stopTimer();
}

void Toast::show(const juce::String& message, const juce::String& actionLabel, std::function<void()> action,
                 double durationMs)
{
    copy = message;
    setTitle(message);
    onAction = std::move(action);
    actionButton.setButtonText(actionLabel);
    actionButton.setTooltip(actionLabel); // Undo, Show in folder: the action says what it does
    actionButton.setVisible(actionLabel.isNotEmpty());
    remainingMs = durationMs;
    lastTickMs = now();
    shown = true;
    fadingOut = false;
    const auto& look = lookOf(*this, &fallbackLook.get());
    fade.start(now(), look.motion(Transition::toast));
    setAlpha(0.0f);
    setVisible(true);
    toFront(false);
    resized();
    repaint();
    startTimer(tickMs);
    juce::AccessibilityHandler::postAnnouncement(message, juce::AccessibilityHandler::AnnouncementPriority::low);
}

void Toast::hide()
{
    if (!shown)
        return;
    shown = false;
    stopTimer();
    fadingOut = true;
    fade.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::toast));
}

void Toast::timerCallback()
{
    const double time = now();
    if (!hovered)
        remainingMs -= time - lastTickMs;
    lastTickMs = time;
    if (remainingMs <= 0.0)
        hide();
}

void Toast::frame()
{
    const float progress = fade.progress(now());
    const float alpha = fadingOut ? 1.0f - progress : progress;
    if (!juce::approximatelyEqual(alpha, getAlpha()))
        setAlpha(alpha);
    if (fadingOut && fade.finished(now()) && isVisible())
    {
        fadingOut = false;
        setVisible(false);
    }
}

void Toast::mouseEnter(const juce::MouseEvent& /*event*/)
{
    hovered = true;
}

void Toast::mouseExit(const juce::MouseEvent& /*event*/)
{
    hovered = false;
}

int Toast::idealWidth() const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const juce::Font font(look.typography().font(tokens::type::body));
    const float text = juce::GlyphArrangement::getStringWidth(font, copy);
    const float action = actionButton.isVisible() ? static_cast<float>(actionButton.idealWidth()) + gap : 0.0f;
    return static_cast<int>(std::ceil(padding + iconSize + gap + text + gap + action + padding));
}

void Toast::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto box = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(palette.surface2.withAlpha(1.0f));
    g.fillRoundedRectangle(box, tokens::radius::medium);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(box, tokens::radius::medium, 1.0f);
    auto content = box.reduced(padding, 0.0f);
    if (const auto drawable = icon(tokens::icons::success, palette.success))
    {
        drawable->drawWithin(g, content.removeFromLeft(iconSize).withSizeKeepingCentre(iconSize, iconSize),
                             juce::RectanglePlacement::centred, 1.0f);
    }
    content.removeFromLeft(gap);
    if (actionButton.isVisible())
        content.setRight(static_cast<float>(actionButton.getX()) - gap);
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(tokens::type::body)));
    g.drawText(copy, content, juce::Justification::centredLeft, true);
}

void Toast::resized()
{
    const int width = actionButton.idealWidth();
    actionButton.setBounds(getWidth() - static_cast<int>(padding) - width + 6,
                           (getHeight() - actionButton.idealHeight()) / 2, width, actionButton.idealHeight());
}
} // namespace sideman::ui
