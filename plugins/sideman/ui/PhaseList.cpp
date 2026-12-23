#include "ui/PhaseList.h"

#include "ui/Strings.h"

#include <algorithm>
#include <cmath>

namespace sideman::ui
{
namespace
{
constexpr float markerWidth = 12.0f; // the tick or bullet column
constexpr float tickSize = 12.0f;
constexpr float bulletDiameter = 4.0f;
constexpr float bulletOpacity = 0.6f;
constexpr float markerGap = 6.0f;
constexpr double announcementIntervalMs = 2000.0;
// The current phase's ellipsis shows 0 … 3 dots, one step per quarter of the shimmer period.
constexpr int ellipsisSteps = 4;

juce::String ellipsis()
{
    return juce::String::fromUTF8("…");
}
} // namespace

PhaseList::PhaseList(Clock clock)
    : now(std::move(clock))
    , frames(this,
             [this]
             {
                 // Repaint when the current phase's ellipsis steps on.
                 if (const int dots = dotsNow(); dots != paintedDots)
                 {
                     paintedDots = dots;
                     repaint();
                 }
             })
{
    setSize(240, idealHeight());
}

PhaseList::~PhaseList() = default;

void PhaseList::setPhases(const juce::StringArray& phases, int current)
{
    const auto previous = all.isEmpty() ? juce::String() : all[currentPhase];
    all = phases;
    currentPhase = std::clamp(current, 0, std::max(0, phases.size() - 1));
    const auto phase = all.isEmpty() ? juce::String() : all[currentPhase];
    if (phase != previous)
    {
        setTitle(phase);
        if (previous.isNotEmpty() && phase.isNotEmpty())
            announce(phase);
    }
    repaint();
}

int PhaseList::firstShown() const noexcept
{
    // The phase before the current one, then the current one and what follows, within the list.
    return std::max(0, std::min(currentPhase - 1, all.size() - shownLines));
}

int PhaseList::shownCount() const noexcept
{
    return std::min(shownLines, all.size() - firstShown());
}

PhaseList::LineState PhaseList::stateOf(int phase) const noexcept
{
    if (phase < currentPhase)
        return LineState::done;
    return phase == currentPhase ? LineState::current : LineState::upcoming;
}

int PhaseList::dotsNow() const
{
    // The current phase counts its dots up; with Reduce motion & effects its ellipsis stands still (-1).
    if (all.isEmpty() || !all[currentPhase].endsWith(ellipsis()) || lookOf(*this, &fallbackLook.get()).reduceMotion())
        return -1;
    const double period = tokens::motion::shimmerPeriodMs;
    return static_cast<int>(std::fmod(now(), period) / (period / ellipsisSteps));
}

juce::String PhaseList::textOf(int phase) const
{
    const auto& copy = all[phase];
    const int dots = dotsNow();
    if (stateOf(phase) != LineState::current || dots < 0)
        return copy;
    return copy.dropLastCharacters(1) + juce::String::repeatedString(".", dots);
}

void PhaseList::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const juce::Font regular(look.typography().font(tokens::type::caption));
    const juce::Font strong(look.typography().font(tokens::type::captionStrong));
    const int first = firstShown();
    for (int line = 0; line < shownCount(); ++line)
    {
        const int phase = first + line;
        const auto row = juce::Rectangle<float>(0.0f, static_cast<float>(line * lineHeight),
                                                static_cast<float>(getWidth()), static_cast<float>(lineHeight));
        const auto marker = row.withWidth(markerWidth);
        const auto state = stateOf(phase);
        if (state == LineState::done)
        {
            if (const auto tick = icon(tokens::icons::check, palette.success))
            {
                tick->drawWithin(g, marker.withSizeKeepingCentre(tickSize, tickSize), juce::RectanglePlacement::centred,
                                 1.0f);
            }
        }
        else
        {
            const auto colour = state == LineState::current ? palette.textPrimary : palette.textSecondary;
            g.setColour(colour.withMultipliedAlpha(bulletOpacity));
            g.fillEllipse(marker.withSizeKeepingCentre(bulletDiameter, bulletDiameter));
        }
        g.setColour(state == LineState::current ? palette.textPrimary : palette.textSecondary);
        g.setFont(state == LineState::current ? strong : regular);
        g.drawText(textOf(phase), row.withTrimmedLeft(markerWidth + markerGap), juce::Justification::centredLeft, true);
    }
}

std::unique_ptr<juce::AccessibilityHandler> PhaseList::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::staticText);
}

void PhaseList::announce(const juce::String& phase)
{
    const double time = now();
    if (time - lastAnnouncementMs < announcementIntervalMs)
        return;
    lastAnnouncementMs = time;
    juce::AccessibilityHandler::postAnnouncement(
        juce::String::fromUTF8(strings::phase::announcement).replace("{phase}", phase),
        juce::AccessibilityHandler::AnnouncementPriority::low);
}
} // namespace sideman::ui
