#include "ui/SuggestionCard.h"

#include "ui/Skeleton.h"
#include "ui/Strings.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float padding = tokens::spacing::m;
constexpr float lineGap = 2.0f;
constexpr float hoverTint = 0.08f;    // hover: 8 % primary text over surface 2
constexpr float loadedOutline = 1.5f; // the accent outline of the loaded card, inside its edge

juce::String utf8(const char* copy)
{
    return juce::String::fromUTF8(copy);
}
} // namespace

SuggestionCard::SuggestionCard(Clock clock)
    : now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (loading || !hover.finished(now()) || !swap.finished(now()))
                     repaint();
             })
{
    setWantsKeyboardFocus(true);
    setSize(240, idealHeight(false));
}

SuggestionCard::~SuggestionCard() = default;

void SuggestionCard::setSuggestion(const juce::String& newTitle, const juce::String& newDescription)
{
    if (!loading && newTitle == heading && newDescription == text)
        return;
    const bool replacing = !loading || heading.isNotEmpty();
    heading = newTitle;
    text = newDescription;
    loading = false;
    if (replacing)
        swap.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::stateChange));
    setTitle(newTitle);
    setDescription(newDescription);
    juce::SettableTooltipClient::setTooltip(newTitle + "\n" + utf8(strings::describe::suggestionBody) + "\n"
                                            + utf8(strings::describe::suggestionTip));
    repaint();
}

void SuggestionCard::setLoading()
{
    loading = true;
    repaint();
}

void SuggestionCard::setLoaded(bool isLoaded)
{
    loaded = isLoaded;
    repaint();
}

void SuggestionCard::setShort(bool isShort)
{
    shortCard = isShort;
    repaint();
}

float SuggestionCard::contentOpacity() const
{
    return swap.progress(now());
}

float SuggestionCard::hoverAmount() const
{
    const float progress = hover.progress(now());
    return hovered ? progress : 1.0f - progress;
}

int SuggestionCard::idealHeight(bool isShort) noexcept
{
    return static_cast<int>((isShort ? shortCardHeight : cardHeight) + (2.0f * focusRing));
}

juce::Rectangle<float> SuggestionCard::cardBounds() const
{
    const auto bounds = getLocalBounds().toFloat().reduced(focusRing);
    return bounds.withSizeKeepingCentre(bounds.getWidth(), shortCard ? shortCardHeight : cardHeight);
}

juce::Rectangle<float> SuggestionCard::titleArea() const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto content = cardBounds().reduced(padding, 0.0f);
    if (shortCard)
    {
        const juce::Font font(look.typography().font(tokens::type::bodyStrong));
        const float width = std::min(content.getWidth() / 2.0f,
                                     std::ceil(juce::GlyphArrangement::getStringWidth(font, heading)) + 1.0f);
        return content.withWidth(width);
    }
    const float titleHeight = tokens::type::bodyStrong.lineHeight;
    const float block = titleHeight + lineGap + tokens::type::caption.lineHeight;
    return content.withSizeKeepingCentre(content.getWidth(), block).withHeight(titleHeight);
}

juce::Rectangle<float> SuggestionCard::descriptionArea() const
{
    const auto content = cardBounds().reduced(padding, 0.0f);
    const auto titleBox = titleArea();
    if (shortCard)
        return content.withLeft(titleBox.getRight() + tokens::spacing::s);
    return content.withTop(titleBox.getBottom() + lineGap).withHeight(tokens::type::caption.lineHeight);
}

void SuggestionCard::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto card = cardBounds();
    const float radius = tokens::radius::medium;
    if (loading)
    {
        paintSkeleton(g, card, radius, palette, shimmerPosition(now(), look.reduceMotion()));
        return;
    }
    g.setColour(palette.surface2.interpolatedWith(palette.textPrimary, hoverTint * hoverAmount()));
    g.fillRoundedRectangle(card, radius);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(card.reduced(0.5f), radius, 1.0f);
    if (loaded)
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(card.reduced(loadedOutline / 2.0f), radius - (loadedOutline / 2.0f), loadedOutline);
    }
    const float alpha = contentOpacity();
    g.setColour(palette.textPrimary.withMultipliedAlpha(alpha));
    g.setFont(juce::Font(look.typography().font(tokens::type::bodyStrong)));
    g.drawText(heading, titleArea(), juce::Justification::centredLeft, true);
    g.setColour(palette.textSecondary.withMultipliedAlpha(alpha));
    g.setFont(juce::Font(look.typography().font(tokens::type::caption)));
    g.drawText(text, descriptionArea(), juce::Justification::centredLeft, true);
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(card.expanded(focusRing / 2.0f), radius + (focusRing / 2.0f), focusRing);
    }
}

void SuggestionCard::setHovered(bool shouldBeHovered)
{
    if (hovered == shouldBeHovered)
        return;
    hovered = shouldBeHovered;
    hover.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::hoverPress));
    repaint();
}

void SuggestionCard::mouseEnter(const juce::MouseEvent& /*event*/)
{
    setHovered(true);
}

void SuggestionCard::mouseExit(const juce::MouseEvent& /*event*/)
{
    setHovered(false);
}

void SuggestionCard::mouseUp(const juce::MouseEvent& event)
{
    if (getLocalBounds().contains(event.getPosition()) && !event.mods.isPopupMenu())
        load();
}

bool SuggestionCard::keyPressed(const juce::KeyPress& key)
{
    if (key != juce::KeyPress::spaceKey && key != juce::KeyPress::returnKey)
        return false;
    load();
    return true;
}

void SuggestionCard::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void SuggestionCard::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> SuggestionCard::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(
        *this, juce::AccessibilityRole::listItem,
        juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press, [this] { load(); }));
}

void SuggestionCard::load()
{
    if (!loading && loadRequested)
        loadRequested();
}
} // namespace sideman::ui
