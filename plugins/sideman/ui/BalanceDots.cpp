#include "ui/BalanceDots.h"

#include "ui/Strings.h"

#include <cmath>

namespace sideman::ui
{
namespace
{
constexpr double announcementIntervalMs = tokens::timing::announcementIntervalMs;
constexpr float labelGap = tokens::spacing::xs;
constexpr float itemGap = tokens::spacing::m;
constexpr float outlineWidth = 1.5f;

juce::String text(const char* utf8)
{
    return juce::String::fromUTF8(utf8);
}

const std::array<const char*, BalanceDots::dimensions> names{strings::guide::sound, strings::guide::playing,
                                                             strings::guide::feel, strings::guide::style};

juce::String joined(const std::array<bool, BalanceDots::dimensions>& lit, bool wanted)
{
    juce::StringArray parts;
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (lit[i] == wanted)
            parts.add(text(names[i]));
    }
    return parts.joinIntoString(", ");
}
} // namespace

BalanceDots::BalanceDots(Clock clock)
    : now(std::move(clock))
    , frames(this,
             [this]
             {
                 if (animating())
                     repaint();
             })
{
    setTitle(text(strings::guide::balanceTitle));
    setWantsKeyboardFocus(false);
    updateTooltip();
}

BalanceDots::~BalanceDots() = default;

void BalanceDots::setCoverage(const std::array<bool, dimensions>& covered)
{
    if (covered == lit)
        return;
    const auto& look = lookOf(*this, &fallbackLook.get());
    for (std::size_t i = 0; i < lit.size(); ++i)
    {
        if (covered[i] && !lit[i])
            fills[i].start(now(), look.motion(Transition::balanceDot)); // a dot fills
        else if (!covered[i])
            fills[i].start(now(), MotionSpec{}); // and empties at once
    }
    lit = covered;
    updateTooltip();
    announce();
    repaint();
}

float BalanceDots::fill(int dimension) const
{
    const auto index = static_cast<std::size_t>(dimension);
    return lit.at(index) ? fills.at(index).progress(now()) : 0.0f;
}

bool BalanceDots::animating() const
{
    const double time = now();
    return std::ranges::any_of(fills, [time](const TransitionClock& clock) { return !clock.finished(time); });
}

juce::String BalanceDots::coverageText() const
{
    return text(strings::guide::balanceState)
        .replace("{covered}", joined(lit, true))
        .replace("{missing}", joined(lit, false));
}

void BalanceDots::updateTooltip()
{
    // The catalogue text, then what is covered and what could be added when some, but not all, dimensions are lit.
    auto tip = text(strings::guide::balanceBody);
    const auto count = std::ranges::count(lit, true);
    if (count > 0 && count < dimensions)
        tip << "\n" << coverageText();
    tip << "\n" << text(strings::guide::balanceTip);
    setTooltip(tip);
    setDescription(count > 0 ? text(strings::guide::coverageAnnouncement).replace("{covered}", joined(lit, true))
                             : text(strings::guide::balanceBody));
}

void BalanceDots::announce()
{
    const double time = now();
    if (time - lastAnnouncementMs < announcementIntervalMs || std::ranges::count(lit, true) == 0)
        return;
    lastAnnouncementMs = time;
    juce::AccessibilityHandler::postAnnouncement(
        text(strings::guide::coverageAnnouncement).replace("{covered}", joined(lit, true)),
        juce::AccessibilityHandler::AnnouncementPriority::low);
}

juce::Rectangle<float> BalanceDots::dotBounds(int dimension) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const juce::Font font(look.typography().font(tokens::type::caption));
    float x = 0.0f;
    for (int i = 0; i < dimension; ++i)
    {
        x += dotDiameter + labelGap
             + juce::GlyphArrangement::getStringWidth(font, text(names.at(static_cast<std::size_t>(i)))) + itemGap;
    }
    return {x, (static_cast<float>(getHeight()) - dotDiameter) / 2.0f, dotDiameter, dotDiameter};
}

int BalanceDots::idealWidth() const
{
    const juce::Font font(lookOf(*this, &fallbackLook.get()).typography().font(tokens::type::caption));
    const auto last = dotBounds(dimensions - 1);
    return static_cast<int>(std::ceil(last.getRight() + labelGap
                                      + juce::GlyphArrangement::getStringWidth(font, text(names.back())) + 1.0f));
}

void BalanceDots::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const juce::Font font(look.typography().font(tokens::type::caption));
    g.setFont(font);
    for (int i = 0; i < dimensions; ++i)
    {
        const auto dot = dotBounds(i);
        const float amount = fill(i);
        if (amount > 0.0f)
        {
            g.setColour(palette.accent.withMultipliedAlpha(amount));
            g.fillEllipse(dot);
        }
        g.setColour(amount > 0.0f ? palette.accent : palette.textSecondary);
        g.drawEllipse(dot.reduced(outlineWidth / 2.0f), outlineWidth);
        const auto label = text(names.at(static_cast<std::size_t>(i)));
        const auto labelX = dot.getRight() + labelGap;
        g.setColour(lit.at(static_cast<std::size_t>(i)) ? palette.textPrimary : palette.textSecondary);
        g.drawText(label,
                   juce::Rectangle<float>(labelX, 0.0f, juce::GlyphArrangement::getStringWidth(font, label) + 1.0f,
                                          static_cast<float>(getHeight())),
                   juce::Justification::centredLeft, false);
    }
}

int BalanceDots::emptyDotAt(juce::Point<float> position) const
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const juce::Font font(look.typography().font(tokens::type::caption));
    for (int i = 0; i < dimensions; ++i)
    {
        // The dot and its label are one target.
        auto target = dotBounds(i).withHeight(static_cast<float>(getHeight())).withY(0.0f);
        target.setWidth(dotDiameter + labelGap
                        + juce::GlyphArrangement::getStringWidth(font, text(names.at(static_cast<std::size_t>(i)))));
        if (target.contains(position))
            return lit.at(static_cast<std::size_t>(i)) ? -1 : i;
    }
    return -1;
}

void BalanceDots::mouseUp(const juce::MouseEvent& event)
{
    if (const int dimension = emptyDotAt(event.position); dimension >= 0 && emptyDotClicked)
        emptyDotClicked(dimension);
}

std::unique_ptr<juce::AccessibilityHandler> BalanceDots::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
}
} // namespace sideman::ui
