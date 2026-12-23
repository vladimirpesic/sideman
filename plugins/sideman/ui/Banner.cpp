#include "ui/Banner.h"

#include "ui/Strings.h"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr float padding = 6.0f; // top, right and bottom (the prototype's banner)
constexpr float leadingPadding = tokens::spacing::m;
constexpr float gap = tokens::spacing::s;
constexpr float fixGap = tokens::spacing::xs;
constexpr float iconSize = static_cast<float>(tokens::layout::iconSize);
constexpr float target = static_cast<float>(tokens::layout::hitTarget);
constexpr float focusRing = static_cast<float>(tokens::layout::focusRingWidth);
constexpr float borderTint = 0.5f; // the border: the level's colour half over the hairline

juce::String utf8(const char* copy)
{
    return juce::String::fromUTF8(copy);
}

juce::Colour levelColour(const Palette& palette, Banner::Level level)
{
    return level == Banner::Level::error ? palette.danger : palette.warning;
}
} // namespace

Banner::Banner(Level level, const juce::String& messageText, const juce::StringArray& fixLabels, Clock clock)
    : kind(level)
    , copy(messageText)
    , now(std::move(clock))
    , dismiss(SidemanButton::Kind::icon, utf8(strings::common::close), tokens::icons::close, now)
    , frames(this,
             [this]
             {
                 if (const float alpha = opacity(); alpha != getAlpha())
                     setAlpha(alpha);
             })
{
    setTitle(messageText);
    for (int i = 0; i < std::min(fixLabels.size(), maximumFixes); ++i)
    {
        auto& button = *fixes.emplace_back(
            std::make_unique<SidemanButton>(SidemanButton::Kind::secondary, fixLabels[i], std::string_view{}, now));
        button.setSmall(true);
        button.onClick = [this, i]
        {
            if (fixPressed)
                fixPressed(i);
        };
        addAndMakeVisible(button);
    }
    dismiss.setSmall(true);
    dismiss.onClick = [this]
    {
        if (dismissPressed)
            dismissPressed();
    };
    addAndMakeVisible(dismiss);
    setSize(560, idealHeight(560));
}

Banner::~Banner() = default;

float Banner::opacity() const
{
    return fadeIn.progress(now());
}

juce::TextLayout Banner::layoutFor(float width) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    juce::AttributedString attributed;
    attributed.setWordWrap(juce::AttributedString::byWord);
    attributed.append(copy, juce::Font(look.typography().font(tokens::type::caption)), look.palette().textPrimary);
    juce::TextLayout layout;
    layout.createLayout(attributed, std::max(1.0f, width));
    return layout;
}

float Banner::buttonsWidth() const
{
    float width = 0.0f;
    for (const auto& button : fixes)
        width += static_cast<float>(button->idealWidth()) - (2.0f * focusRing) + fixGap;
    return fixes.empty() ? 0.0f : width - fixGap + gap;
}

int Banner::idealHeight(int width) const
{
    const float textWidth =
        static_cast<float>(width) - leadingPadding - iconSize - gap - buttonsWidth() - gap - target - padding;
    const float content = std::max(target, std::ceil(layoutFor(textWidth).getHeight()));
    return static_cast<int>(content + (2.0f * padding));
}

SidemanButton* Banner::fixButton(int fix) const
{
    return fix >= 0 && std::cmp_less(fix, fixes.size()) ? fixes[static_cast<std::size_t>(fix)].get() : nullptr;
}

void Banner::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto box = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(palette.surface1.withAlpha(1.0f));
    g.fillRoundedRectangle(box, tokens::radius::medium);
    g.setColour(palette.hairline.interpolatedWith(levelColour(palette, kind), borderTint));
    g.drawRoundedRectangle(box, tokens::radius::medium, 1.0f);
    const auto symbol = kind == Level::error ? tokens::icons::error : tokens::icons::warning;
    if (const auto drawable = icon(symbol, levelColour(palette, kind)))
        drawable->drawWithin(g, iconArea, juce::RectanglePlacement::centred, 1.0f);
    layoutFor(text.getWidth()).draw(g, text);
}

void Banner::resized()
{
    auto content =
        getLocalBounds().toFloat().withTrimmedLeft(leadingPadding).reduced(0.0f, padding).withTrimmedRight(padding);
    const auto centred = [&content](float width, float height)
    {
        return juce::Rectangle<float>(width, height).withCentre({0.0f, content.getCentreY()});
    };
    dismiss.setBounds(centred(target, target).withX(content.getRight() - target).getSmallestIntegerContainer());
    content.removeFromRight(target + gap);
    for (const auto& fix : fixes | std::views::reverse)
    {
        auto& button = *fix;
        const float visual = static_cast<float>(button.idealWidth()) - (2.0f * focusRing);
        // The button's focus-ring margin reaches into the banner's padding.
        button.setBounds(centred(visual, target)
                             .withX(content.getRight() - visual)
                             .expanded(focusRing)
                             .getSmallestIntegerContainer());
        content.removeFromRight(visual + fixGap);
    }
    if (!fixes.empty())
        content.removeFromRight(gap - fixGap);
    iconArea = centred(iconSize, iconSize).withX(content.getX());
    content.removeFromLeft(iconSize + gap);
    const float textHeight = std::ceil(layoutFor(content.getWidth()).getHeight());
    text = content.withSizeKeepingCentre(content.getWidth(), std::min(content.getHeight(), textHeight));
}

void Banner::parentHierarchyChanged()
{
    if (getParentComponent() == nullptr)
        return;
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& raised = look.raisedShadow();
    shadow = std::make_unique<juce::DropShadower>(juce::DropShadow(look.palette().shadow.withAlpha(raised.opacity),
                                                                   static_cast<int>(raised.blur),
                                                                   {0, static_cast<int>(raised.offsetY)}));
    shadow->setOwner(this);
    if (announced)
        return;
    // It appears: fade in and tell screen readers what is wrong (a11y.error, the banner's copy).
    announced = true;
    fadeIn.start(now(), look.motion(Transition::stateChange));
    setAlpha(opacity());
    juce::AccessibilityHandler::postAnnouncement(copy, juce::AccessibilityHandler::AnnouncementPriority::medium);
}

std::unique_ptr<juce::AccessibilityHandler> Banner::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
}
} // namespace sideman::ui
