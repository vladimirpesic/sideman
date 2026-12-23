#include "ui/NotesChip.h"

#include "ui/Strings.h"
#include "ui/Theme.h"

namespace sideman::ui
{
namespace
{
constexpr int dragThreshold = 6;
constexpr float iconPixels = 13.0f;
} // namespace

NotesChip::NotesChip()
{
    setWantsKeyboardFocus(true);
    setTitle(strings::tips::notes.title);
    ring.setIndeterminate();
    ring.setInterceptsMouseClicks(false, false);
    addChildComponent(ring);
}

void NotesChip::setState(State state)
{
    current = state;
    ring.setVisible(state == State::writing);
    repaint();
}

void NotesChip::setTooltip(const juce::String& tooltip)
{
    SettableTooltipClient::setTooltip(tooltip);
    ring.setTooltip(tooltip);
    setDescription(tooltip);
}

void NotesChip::paint(juce::Graphics& g)
{
    const auto& palette = lookOf(*this, &fallbackLook.get()).palette();
    const auto pill = getLocalBounds().toFloat().reduced(1.0f);
    const float radius = pill.getHeight() / 2.0f;
    auto ink = palette.textPrimary;
    switch (current)
    {
    case State::ready:
        g.setColour(palette.surface1);
        g.fillRoundedRectangle(pill, radius);
        g.setColour(palette.hairline);
        g.drawRoundedRectangle(pill, radius, 1.0f);
        break;
    case State::showing:
        g.setColour(palette.accentFill);
        g.fillRoundedRectangle(pill, radius);
        ink = palette.onAccent;
        break;
    case State::failed:
        g.setColour(palette.warning.withAlpha(0.18f));
        g.fillRoundedRectangle(pill, radius);
        g.setColour(palette.warning);
        g.drawRoundedRectangle(pill, radius, 1.0f);
        ink = palette.warning;
        break;
    case State::notWritten:
    case State::writing:
        g.setColour(palette.hairline);
        g.drawRoundedRectangle(pill, radius, 1.0f);
        ink = palette.textSecondary;
        break;
    }
    if (current != State::writing)
    {
        if (const auto drawable = icon(tokens::icons::notes, ink))
            drawable->drawWithin(g, pill.withSizeKeepingCentre(iconPixels, iconPixels),
                                 juce::RectanglePlacement::centred, 1.0f);
    }
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), radius + 0.5f, 1.5f);
    }
}

void NotesChip::resized()
{
    ring.setBounds(getLocalBounds().withSizeKeepingCentre(static_cast<int>(ProgressRing::smallDiameter),
                                                          static_cast<int>(ProgressRing::smallDiameter)));
}

void NotesChip::mouseDown(const juce::MouseEvent& /*event*/)
{
    dragging = false;
}

void NotesChip::mouseDrag(const juce::MouseEvent& event)
{
    if (dragging || event.getDistanceFromDragStart() < dragThreshold)
        return;
    dragging = true;
    if (dragStarted)
        dragStarted();
}

void NotesChip::mouseUp(const juce::MouseEvent& event)
{
    if (!dragging && getLocalBounds().contains(event.getPosition()) && clicked)
        clicked();
    dragging = false;
}

bool NotesChip::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
    {
        if (clicked)
            clicked();
        return true;
    }
    return false;
}
} // namespace sideman::ui
