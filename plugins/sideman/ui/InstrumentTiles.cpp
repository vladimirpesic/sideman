#include "ui/InstrumentTiles.h"

#include "ui/Accessible.h"
#include "ui/Strings.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float gap = tokens::spacing::xs;
constexpr float iconGap = 6.0f;
constexpr float iconPixels = static_cast<float>(tokens::layout::tileIconSize);
constexpr float hoverTint = 0.08f;    // hover: 8 % primary text over surface 2
constexpr float contentMargin = 2.0f; // the least space left between the content and the tile's edge

juce::String utf8(const char* copy)
{
    return juce::String::fromUTF8(copy);
}
} // namespace

// One tile: a radio button for screen readers, a mouse target with its hover and its tooltip. The row draws it.
class InstrumentTiles::Tile final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    Tile(InstrumentTiles& row, int position, Instrument shown)
        : owner(row)
        , index(position)
        , instrument(std::move(shown))
    {
        setTitle(instrument.name);
        setWantsKeyboardFocus(false);
        setTooltip(instrument.name + "\n" + utf8(strings::describe::instrumentBody));
        setDescription(utf8(strings::describe::instrumentBody));
    }

    [[nodiscard]] const Instrument& shown() const noexcept { return instrument; }

    [[nodiscard]] float hoverAmount() const
    {
        const float progress = hover.progress(owner.now());
        return hovered ? progress : 1.0f - progress;
    }

    [[nodiscard]] bool hoverRunning() const { return !hover.finished(owner.now()); }

    void mouseEnter(const juce::MouseEvent& /*event*/) override { setHovered(true); }

    void mouseExit(const juce::MouseEvent& /*event*/) override { setHovered(false); }

    void mouseUp(const juce::MouseEvent& event) override
    {
        if (getLocalBounds().contains(event.getPosition()) && !event.mods.isPopupMenu())
        {
            owner.focusIndex = index;
            owner.select(index);
        }
    }

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<CheckableAccessibilityHandler>(
            *this, juce::AccessibilityRole::radioButton,
            juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press,
                                                   [this] { owner.select(index); }),
            [this] { return owner.selected() == index; });
    }

    void setHovered(bool shouldBeHovered)
    {
        if (hovered == shouldBeHovered)
            return;
        hovered = shouldBeHovered;
        hover.start(owner.now(), lookOf(owner, &owner.fallbackLook.get()).motion(Transition::hoverPress));
        owner.repaint();
    }

    InstrumentTiles& owner;
    int index;
    Instrument instrument;
    bool hovered = false;
    TransitionClock hover;
};

InstrumentTiles::InstrumentTiles(const std::vector<Instrument>& instruments, Clock clock)
    : now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (std::ranges::any_of(parts, [](const auto& part) { return part->hoverRunning(); }))
                     repaint();
             })
{
    // The group's own tooltip (it takes the keyboard focus for the arrow keys); each tile has its own.
    setTooltip(utf8(strings::describe::instrumentGroup) + "\n" + utf8(strings::describe::instrumentBody));
    setTitle(utf8(strings::describe::instrumentGroup));
    setWantsKeyboardFocus(true);
    for (std::size_t i = 0; i < instruments.size(); ++i)
    {
        auto& part = *parts.emplace_back(std::make_unique<Tile>(*this, static_cast<int>(i), instruments[i]));
        addAndMakeVisible(part);
    }
    setSize(idealWidth(), idealHeight());
}

InstrumentTiles::~InstrumentTiles() = default;

void InstrumentTiles::setSelected(int index, juce::NotificationType notification)
{
    const int next = index >= 0 && index < tiles() ? index : -1;
    if (next == chosen)
        return;
    chosen = next;
    if (chosen >= 0)
        focusIndex = chosen;
    for (auto& part : parts)
    {
        if (auto* handler = part->getAccessibilityHandler())
            handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
    }
    repaint();
    if (notification != juce::dontSendNotification && chosen >= 0 && selectedHandler)
        selectedHandler(chosen);
}

void InstrumentTiles::setShort(bool isShort)
{
    shortTiles = isShort;
    resized();
    repaint();
}

int InstrumentTiles::idealWidth() const noexcept
{
    const auto count = static_cast<float>(parts.size());
    return static_cast<int>(
        std::ceil((count * minimumTileWidth) + (std::max(0.0f, count - 1.0f) * gap) + (2.0f * focusRing)));
}

int InstrumentTiles::idealHeight() const noexcept
{
    return static_cast<int>((shortTiles ? shortTileHeight : tileHeight) + (2.0f * focusRing));
}

juce::Component* InstrumentTiles::tile(int index) const
{
    return index >= 0 && index < tiles() ? parts[static_cast<std::size_t>(index)].get() : nullptr;
}

float InstrumentTiles::hoverAmount(int index) const
{
    const auto* part = dynamic_cast<const Tile*>(tile(index));
    return part != nullptr ? part->hoverAmount() : 0.0f;
}

void InstrumentTiles::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const juce::Font font(look.typography().font(tokens::type::captionStrong));
    g.setFont(font);
    for (int i = 0; i < tiles(); ++i)
    {
        const auto& part = *parts[static_cast<std::size_t>(i)];
        const auto box = part.getBounds().toFloat();
        const bool isSelected = i == chosen;
        const float hover = part.hoverAmount();
        if (isSelected)
        {
            g.setColour(palette.accentFill);
            g.fillRoundedRectangle(box, tokens::radius::small);
        }
        else
        {
            g.setColour(palette.surface2.interpolatedWith(palette.textPrimary, hoverTint * hover));
            g.fillRoundedRectangle(box, tokens::radius::small);
            g.setColour(palette.hairline);
            g.drawRoundedRectangle(box.reduced(0.5f), tokens::radius::small, 1.0f);
        }
        const auto colour =
            isSelected ? palette.onAccent : palette.textSecondary.interpolatedWith(palette.textPrimary, hover);
        // The icon and the label, centred together; as in the prototype they may use the tile's padding before the
        // label is truncated.
        const auto& label = part.shown().label;
        const float labelWidth = std::ceil(juce::GlyphArrangement::getStringWidth(font, label));
        const float contentWidth = std::min(box.getWidth() - (2.0f * contentMargin), iconPixels + iconGap + labelWidth);
        auto content = box.withSizeKeepingCentre(contentWidth, box.getHeight());
        if (const auto drawable = icon(part.shown().icon, colour))
        {
            drawable->drawWithin(g, content.removeFromLeft(iconPixels).withSizeKeepingCentre(iconPixels, iconPixels),
                                 juce::RectanglePlacement::centred, 1.0f);
        }
        content.removeFromLeft(iconGap);
        g.setColour(colour);
        g.drawText(label, content, juce::Justification::centredLeft, true);
        if (hasKeyboardFocus(false) && i == focusIndex)
        {
            g.setColour(palette.accent);
            g.drawRoundedRectangle(box.expanded(focusRing / 2.0f), tokens::radius::small + (focusRing / 2.0f),
                                   focusRing);
        }
    }
}

void InstrumentTiles::resized()
{
    if (parts.empty())
        return;
    const auto count = static_cast<float>(parts.size());
    const auto area = getLocalBounds().toFloat().reduced(focusRing);
    const float width = std::max(minimumTileWidth, (area.getWidth() - ((count - 1.0f) * gap)) / count);
    const float height = shortTiles ? shortTileHeight : tileHeight;
    float x = area.getX();
    for (auto& part : parts)
    {
        part->setBounds(juce::Rectangle<float>(x, area.getCentreY() - (height / 2.0f), width, height)
                            .getSmallestIntegerContainer());
        x += width + gap;
    }
}

bool InstrumentTiles::keyPressed(const juce::KeyPress& key)
{
    if (parts.empty())
        return false;
    const int code = key.getKeyCode();
    const int last = tiles() - 1;
    if (code == juce::KeyPress::rightKey || code == juce::KeyPress::downKey)
        focusIndex = std::min(last, focusIndex + 1);
    else if (code == juce::KeyPress::leftKey || code == juce::KeyPress::upKey)
        focusIndex = std::max(0, focusIndex - 1);
    else if (code == juce::KeyPress::homeKey)
        focusIndex = 0;
    else if (code == juce::KeyPress::endKey)
        focusIndex = last;
    else if (code == juce::KeyPress::returnKey || code == juce::KeyPress::spaceKey)
        select(focusIndex);
    else
        return false;
    repaint();
    return true;
}

void InstrumentTiles::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void InstrumentTiles::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> InstrumentTiles::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
}

void InstrumentTiles::select(int index)
{
    setSelected(index, juce::sendNotification);
}
} // namespace sideman::ui
