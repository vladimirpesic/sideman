#include "ui/DescriptionChip.h"

#include "ui/Accessible.h"
#include "ui/Strings.h"

#include <cmath>

namespace sideman::ui
{
namespace
{
constexpr float padding = tokens::spacing::s;
constexpr float removeSize = 16.0f;
constexpr float removeIcon = 12.0f;
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);

juce::String utf8(const char* copy)
{
    return juce::String::fromUTF8(copy);
}
} // namespace

DescriptionChip::DescriptionChip(const juce::String& phraseText, Clock clock)
    : text(phraseText)
    , now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (!morph.finished(now()))
                     repaint();
             })
{
    setTitle(phraseText);
    setWantsKeyboardFocus(true);
    setSize(idealWidth(), height);
}

DescriptionChip::~DescriptionChip() = default;

void DescriptionChip::setOn(bool shouldBeOn)
{
    if (shouldBeOn == on)
        return;
    on = shouldBeOn;
    morph.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::chipMorph));
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
    repaint();
}

void DescriptionChip::setMenuOpen(bool open)
{
    menuOpen = open;
    repaint();
}

float DescriptionChip::onAmount() const
{
    const float progress = morph.progress(now());
    return on ? progress : 1.0f - progress;
}

int DescriptionChip::idealWidth() const
{
    const juce::Font font(lookOf(*this, &fallbackLook.get()).typography().font(tokens::type::body));
    return static_cast<int>(std::ceil(padding + juce::GlyphArrangement::getStringWidth(font, text) + padding
                                      + removeSize + (padding / 2.0f)));
}

juce::Rectangle<float> DescriptionChip::removeArea() const
{
    const auto bounds = getLocalBounds().toFloat();
    return {bounds.getRight() - removeSize - (padding / 2.0f), bounds.getCentreY() - (removeSize / 2.0f), removeSize,
            removeSize};
}

juce::String DescriptionChip::tooltipAt(juce::Point<float> position) const
{
    if (removeArea().expanded(2.0f).contains(position))
        return utf8(strings::guide::chipRemove).replace("{chip}", phrase());
    return phrase() + "\n" + utf8(strings::guide::chipBody);
}

juce::String DescriptionChip::getTooltip()
{
    return tooltipAt(getMouseXYRelative().toFloat());
}

void DescriptionChip::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const float amount = onAmount();
    const auto pill = getLocalBounds().toFloat().reduced(0.5f);
    const float radius = pill.getHeight() / 2.0f;
    // On: surface 2 with the accent outline while its menu is open; off: an outline only, dimmed.
    g.setColour(palette.surface2.withMultipliedAlpha(amount));
    g.fillRoundedRectangle(pill, radius);
    g.setColour(menuOpen ? palette.accent : palette.hairline);
    g.drawRoundedRectangle(pill, radius, 1.0f);
    const auto textColour = palette.textSecondary.interpolatedWith(palette.textPrimary, amount);
    const juce::Font font(look.typography().font(tokens::type::body));
    const auto textArea = pill.withTrimmedLeft(padding).withTrimmedRight(removeSize + padding);
    g.setColour(textColour);
    g.setFont(font);
    g.drawText(text, textArea, juce::Justification::centredLeft, true);
    if (amount < 1.0f)
    {
        // Struck through as it turns off.
        const float width = std::min(textArea.getWidth(), juce::GlyphArrangement::getStringWidth(font, text));
        g.setOpacity(1.0f - amount);
        g.fillRect(textArea.getX(), textArea.getCentreY(), width, 1.0f);
        g.setOpacity(1.0f);
    }
    if (const auto cross = icon(tokens::icons::close, textColour))
    {
        cross->drawWithin(g, removeArea().withSizeKeepingCentre(removeIcon, removeIcon),
                          juce::RectanglePlacement::centred, 1.0f);
    }
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(pill.expanded(focusRing / 2.0f), radius + (focusRing / 2.0f), focusRing);
    }
}

void DescriptionChip::toggle()
{
    setOn(!on);
    if (toggled)
        toggled(on);
}

void DescriptionChip::mouseUp(const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        if (alternatives)
            alternatives();
        return;
    }
    if (removeArea().expanded(2.0f).contains(event.position))
    {
        if (removed)
            removed();
        return;
    }
    toggle();
}

bool DescriptionChip::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
    {
        toggle();
        return true;
    }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        if (removed)
            removed();
        return true;
    }
    if (key == juce::KeyPress(juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0))
    {
        if (alternatives)
            alternatives();
        return true;
    }
    return false;
}

void DescriptionChip::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void DescriptionChip::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> DescriptionChip::createAccessibilityHandler()
{
    return std::make_unique<CheckableAccessibilityHandler>(
        *this, juce::AccessibilityRole::toggleButton,
        juce::AccessibilityActions().addAction(juce::AccessibilityActionType::toggle, [this] { toggle(); }),
        [this] { return on; });
}
} // namespace sideman::ui
