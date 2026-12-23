#include "ui/SegmentedControl.h"

#include "ui/Accessible.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float disabledOpacity = 0.4f;
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float border = 1.0f;
constexpr float inset = border + 2.0f; // the track's border and the pill's gap
constexpr float pillRadius = tokens::radius::small - 2.0f;
constexpr float pillTint = 0.24f; // the pill: 24 % accent over surface 2

float segmentHeight(SegmentedControl::Size size) noexcept
{
    return size == SegmentedControl::Size::regular ? 26.0f : 22.0f;
}

float labelPadding(SegmentedControl::Size size) noexcept
{
    return size == SegmentedControl::Size::regular ? tokens::spacing::m : tokens::spacing::s;
}
} // namespace

// One segment: a radio button for screen readers, a mouse target with its hover, and its tooltip. The control draws
// it.
class SegmentedControl::Segment final
    : public juce::Component
    , public juce::TooltipClient
{
public:
    Segment(SegmentedControl& control, int position, const juce::String& text)
        : owner(control)
        , index(position)
        , label(text)
    {
        setTitle(text);
        setWantsKeyboardFocus(false);
    }

    [[nodiscard]] const juce::String& text() const noexcept { return label; }

    juce::String getTooltip() override
    {
        const auto& own = owner.segmentTips[static_cast<std::size_t>(index)];
        return own.isNotEmpty() ? own : owner.getTooltip();
    }

    // 0 … 1: how far the hover brightening has gone.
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
        if (owner.isEnabled() && getLocalBounds().contains(event.getPosition()))
            owner.choose(index);
    }

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<CheckableAccessibilityHandler>(
            *this, juce::AccessibilityRole::radioButton,
            juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press,
                                                   [this] { owner.choose(index); }),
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

    SegmentedControl& owner;
    int index;
    juce::String label;
    bool hovered = false;
    TransitionClock hover;
};

SegmentedControl::SegmentedControl(const juce::String& name, const juce::StringArray& labels, Size segmentSize,
                                   Clock clock)
    : size(segmentSize)
    , now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (animating())
                     repaint();
             })
{
    setTitle(name);
    setWantsKeyboardFocus(true);
    for (int i = 0; i < labels.size(); ++i)
    {
        auto& part = *parts.emplace_back(std::make_unique<Segment>(*this, i, labels[i]));
        addAndMakeVisible(part);
        segmentTips.emplace_back();
    }
    setSize(idealWidth(), idealHeight());
}

SegmentedControl::~SegmentedControl() = default;

void SegmentedControl::setSelected(int index, juce::NotificationType notification)
{
    if (index < 0 || index >= segments() || index == chosen)
        return;
    pillFrom = pillBounds();
    slide.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::stateChange));
    chosen = index;
    for (auto& part : parts)
    {
        if (auto* handler = part->getAccessibilityHandler())
            handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
    }
    repaint();
    if (notification != juce::dontSendNotification && changed)
        changed(index);
}

void SegmentedControl::setTooltip(const juce::String& tooltip)
{
    juce::SettableTooltipClient::setTooltip(tooltip);
    setDescription(tooltip);
}

void SegmentedControl::setSegmentTooltip(int index, const juce::String& tooltip)
{
    if (index < 0 || index >= segments())
        return;
    segmentTips[static_cast<std::size_t>(index)] = tooltip;
    parts[static_cast<std::size_t>(index)]->setDescription(tooltip);
}

int SegmentedControl::idealWidth() const
{
    const juce::Font font(lookOf(*this, &fallbackLook.get()).typography().font(tokens::type::captionStrong));
    float width = 2.0f * (focusRing + inset);
    for (const auto& part : parts)
        width += std::ceil(juce::GlyphArrangement::getStringWidth(font, part->text()) + (2.0f * labelPadding(size)));
    return static_cast<int>(std::ceil(width));
}

int SegmentedControl::idealHeight() const noexcept
{
    return static_cast<int>(segmentHeight(size) + (2.0f * (inset + focusRing)));
}

juce::Rectangle<float> SegmentedControl::trackBounds() const
{
    const float height = segmentHeight(size) + (2.0f * inset);
    const float width = static_cast<float>(idealWidth()) - (2.0f * focusRing);
    return {focusRing, (static_cast<float>(getHeight()) - height) / 2.0f, width, height};
}

juce::Rectangle<float> SegmentedControl::segmentBounds(int index) const
{
    if (index < 0 || index >= segments())
        return {};
    const juce::Font font(lookOf(*this, &fallbackLook.get()).typography().font(tokens::type::captionStrong));
    const auto track = trackBounds();
    float x = track.getX() + inset;
    float width = 0.0f;
    for (int i = 0; i <= index; ++i)
    {
        x += width;
        width = std::ceil(juce::GlyphArrangement::getStringWidth(font, parts[static_cast<std::size_t>(i)]->text())
                          + (2.0f * labelPadding(size)));
    }
    return {x, track.getY() + inset, width, segmentHeight(size)};
}

juce::Rectangle<float> SegmentedControl::pillBounds() const
{
    const auto target = segmentBounds(chosen);
    if (slide.finished(now()) || lookOf(*this, &fallbackLook.get()).reduceMotion())
        return target;
    const float progress = slide.progress(now());
    const auto mix = [progress](float from, float to)
    {
        return from + ((to - from) * progress);
    };
    return {mix(pillFrom.getX(), target.getX()), target.getY(), mix(pillFrom.getWidth(), target.getWidth()),
            target.getHeight()};
}

float SegmentedControl::pillOpacity() const
{
    // With Reduce motion & effects the pill does not travel: it fades in at the chosen segment.
    if (lookOf(*this, &fallbackLook.get()).reduceMotion())
        return slide.progress(now());
    return 1.0f;
}

float SegmentedControl::labelBrightness(int index) const
{
    if (index == chosen)
        return 1.0f;
    const auto* part = dynamic_cast<const Segment*>(segment(index));
    return part != nullptr ? part->hoverAmount() : 0.0f;
}

juce::Component* SegmentedControl::segment(int index) const
{
    return index >= 0 && index < segments() ? parts[static_cast<std::size_t>(index)].get() : nullptr;
}

void SegmentedControl::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto track = trackBounds();
    if (!isEnabled())
        g.beginTransparencyLayer(disabledOpacity);
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(track, tokens::radius::small);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(track.reduced(border / 2.0f), tokens::radius::small, border);
    g.setColour(palette.surface2.interpolatedWith(palette.accent, pillTint).withMultipliedAlpha(pillOpacity()));
    g.fillRoundedRectangle(pillBounds(), pillRadius);
    g.setFont(juce::Font(look.typography().font(tokens::type::captionStrong)));
    for (int i = 0; i < segments(); ++i)
    {
        g.setColour(palette.textSecondary.interpolatedWith(palette.textPrimary, labelBrightness(i)));
        g.drawText(parts[static_cast<std::size_t>(i)]->text(), segmentBounds(i), juce::Justification::centred, true);
    }
    if (!isEnabled())
        g.endTransparencyLayer();
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(track.expanded(focusRing / 2.0f), tokens::radius::small + (focusRing / 2.0f), focusRing);
    }
}

void SegmentedControl::resized()
{
    for (int i = 0; i < segments(); ++i)
        parts[static_cast<std::size_t>(i)]->setBounds(segmentBounds(i).getSmallestIntegerContainer());
}

bool SegmentedControl::keyPressed(const juce::KeyPress& key)
{
    if (!isEnabled())
        return false;
    const int last = segments() - 1;
    if (key == juce::KeyPress::leftKey)
        choose(std::max(0, chosen - 1));
    else if (key == juce::KeyPress::rightKey)
        choose(std::min(last, chosen + 1));
    else if (key == juce::KeyPress::homeKey)
        choose(0);
    else if (key == juce::KeyPress::endKey)
        choose(last);
    else
        return false;
    return true;
}

void SegmentedControl::focusGained(FocusChangeType /*cause*/)
{
    repaint();
}

void SegmentedControl::focusLost(FocusChangeType /*cause*/)
{
    repaint();
}

void SegmentedControl::enablementChanged()
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> SegmentedControl::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
}

void SegmentedControl::choose(int index)
{
    if (isEnabled())
        setSelected(index, juce::sendNotification);
}

bool SegmentedControl::animating() const
{
    if (!slide.finished(now()))
        return true;
    return std::ranges::any_of(parts, [](const auto& part) { return part->hoverRunning(); });
}
} // namespace sideman::ui
