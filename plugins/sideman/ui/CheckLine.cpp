#include "ui/CheckLine.h"

#include "ui/Strings.h"

#include <ranges>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr int iconSize = tokens::layout::iconSize;
constexpr int gap = static_cast<int>(tokens::spacing::s);
constexpr int smallGap = static_cast<int>(tokens::spacing::xs);
constexpr int hintGap = static_cast<int>(tokens::spacing::l);

juce::String text(const char* utf8)
{
    return juce::String::fromUTF8(utf8);
}
} // namespace

// One shown hint: icon, text, fix buttons and ×; its tooltip is the full text.
class CheckLine::Row final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    Row(CheckHint shown, const CheckLine::Clock& clock)
        : hint(std::move(shown))
        , dismiss(SidemanButton::Kind::icon, text(strings::guide::dismissTitle), tokens::icons::close, clock)
    {
        setTooltip(hint.message);
        setTitle(hint.message);
        for (int i = 0; i < std::min(hint.fixLabels.size(), 2); ++i)
        {
            auto& button = *fixes.emplace_back(std::make_unique<SidemanButton>(
                SidemanButton::Kind::text, hint.fixLabels[i], std::string_view{}, clock));
            button.setTooltip(text(strings::guide::fixBody));
            addAndMakeVisible(button);
        }
        dismiss.setTooltip(text(strings::guide::dismissTitle) + "\n" + text(strings::guide::dismissBody));
        addAndMakeVisible(dismiss);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        dismiss.setBounds(area.removeFromRight(tokens::layout::hitTarget));
        area.removeFromRight(smallGap);
        for (const auto& button : fixes | std::views::reverse)
        {
            button->setBounds(area.removeFromRight(button->idealWidth()));
            area.removeFromRight(gap);
        }
        iconArea = area.removeFromLeft(iconSize).withSizeKeepingCentre(iconSize, iconSize);
        area.removeFromLeft(gap);
        textArea = area;
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = lookOf(*this, &fallback.get());
        const auto& palette = look.palette();
        const auto tint = hint.warning ? palette.warning : palette.textSecondary;
        if (const auto drawable = icon(hint.warning ? tokens::icons::warning : tokens::icons::tip, tint))
            drawable->drawWithin(g, iconArea.toFloat(), juce::RectanglePlacement::centred, 1.0f);
        g.setColour(palette.textPrimary);
        g.setFont(juce::Font(look.typography().font(tokens::type::body)));
        g.drawText(hint.message, textArea, juce::Justification::centredLeft, true); // truncated with an ellipsis
    }

    [[nodiscard]] const CheckHint& shown() const noexcept { return hint; }

    [[nodiscard]] SidemanButton* fix(int index) const
    {
        return index >= 0 && std::cmp_less(index, fixes.size()) ? fixes[static_cast<std::size_t>(index)].get()
                                                                : nullptr;
    }

    [[nodiscard]] SidemanButton& dismissButton() noexcept { return dismiss; }

    [[nodiscard]] int fixCount() const noexcept { return static_cast<int>(fixes.size()); }

private:
    CheckHint hint;
    std::vector<std::unique_ptr<SidemanButton>> fixes;
    SidemanButton dismiss;
    juce::Rectangle<int> iconArea;
    juce::Rectangle<int> textArea;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallback;
};

CheckLine::CheckLine(Clock clock)
    : now(std::move(clock))
    , frames(this, [this] { updateOpacity(); })
{
    setInterceptsMouseClicks(false, true);
}

CheckLine::~CheckLine() = default;

void CheckLine::setHints(std::vector<CheckHint> hints)
{
    if (hints.size() > shownHints)
        hints.resize(shownHints);
    const bool same =
        hints.size() == rows.size()
        && std::equal(hints.begin(), hints.end(), rows.begin(), [](const CheckHint& a, const std::unique_ptr<Row>& b)
                      { return a.id == b->shown().id && a.message == b->shown().message; });
    if (same)
        return;
    rows.clear();
    for (std::size_t i = 0; i < hints.size(); ++i)
    {
        auto& row = *rows.emplace_back(std::make_unique<Row>(hints[i], now));
        const auto index = static_cast<int>(i);
        for (int f = 0; f < row.fixCount(); ++f)
        {
            if (auto* button = row.fix(f))
            {
                button->onClick = [this, index, f]
                {
                    if (fixPressed)
                        fixPressed(index, f);
                };
            }
        }
        row.dismissButton().onClick = [this, index]
        {
            if (dismissPressed)
                dismissPressed(index);
        };
        addAndMakeVisible(row);
        // Screen readers hear a new warning once (UX_SPEC §7.4).
        const auto key = hints[i].id + "\n" + hints[i].message;
        if (hints[i].warning && !announced.contains(key))
        {
            announced.add(key);
            juce::AccessibilityHandler::postAnnouncement(
                text(strings::guide::hintAnnouncement).replace("{hint}", hints[i].message),
                juce::AccessibilityHandler::AnnouncementPriority::medium);
        }
    }
    fadeIn.start(now(), lookOf(*this, &fallbackLook.get()).motion(Transition::stateChange));
    updateOpacity();
    resized();
}

float CheckLine::opacity() const
{
    return fadeIn.progress(now());
}

juce::Component* CheckLine::row(int hint) const
{
    return hint >= 0 && hint < visibleHints() ? rows[static_cast<std::size_t>(hint)].get() : nullptr;
}

SidemanButton* CheckLine::fixButton(int hint, int fix) const
{
    return hint >= 0 && hint < visibleHints() ? rows[static_cast<std::size_t>(hint)]->fix(fix) : nullptr;
}

SidemanButton* CheckLine::dismissButton(int hint) const
{
    return hint >= 0 && hint < visibleHints() ? &rows[static_cast<std::size_t>(hint)]->dismissButton() : nullptr;
}

void CheckLine::resized()
{
    // Two hints share the line; the reserved height never changes, so the editor and Generate never move.
    auto area = getLocalBounds().withSizeKeepingCentre(getWidth(), std::min(getHeight(), lineHeight));
    const int count = visibleHints();
    if (count == 0)
        return;
    const int width = (area.getWidth() - ((count - 1) * hintGap)) / count;
    for (auto& row : rows)
    {
        row->setBounds(area.removeFromLeft(width));
        area.removeFromLeft(hintGap);
    }
}

void CheckLine::updateOpacity()
{
    const float alpha = opacity();
    for (auto& row : rows)
    {
        if (row->getAlpha() != alpha)
            row->setAlpha(alpha);
    }
}
} // namespace sideman::ui
