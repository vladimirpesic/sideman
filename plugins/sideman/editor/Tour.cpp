#include "editor/Tour.h"

#include "ui/Strings.h"

#include <utility>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int bubbleWidth = 320;
constexpr int bubbleHeight = 116;
constexpr int padding = 14;
constexpr int margin = 12;
constexpr float dotSize = 6.0f;
constexpr float scrimAlpha = 0.6f;
} // namespace

Tour::Tour()
    : nextButton(ui::SidemanButton::Kind::primary, utf8(strings::tour::next))
    , skipButton(ui::SidemanButton::Kind::text, utf8(strings::tour::skip))
{
    setTitle(utf8(strings::tour::title));
    nextButton.setTooltip(utf8(strings::tour::next));
    skipButton.setTooltip(utf8(strings::tour::skip));
    nextButton.onClick = [this]
    {
        next();
    };
    skipButton.onClick = [this]
    {
        stop();
    };
    addAndMakeVisible(nextButton);
    addAndMakeVisible(skipButton);
    setVisible(false);
    setAlwaysOnTop(true);
}

void Tour::start(std::vector<Step> tourSteps, std::function<void()> finished)
{
    if (tourSteps.empty())
        return;
    steps = std::move(tourSteps);
    current = 0;
    done = std::move(finished);
    setVisible(true);
    toFront(true);
    resized();
    repaint();
    nextButton.grabKeyboardFocus();
}

void Tour::stop()
{
    setVisible(false);
    if (auto finished = std::exchange(done, nullptr))
        finished();
}

void Tour::next()
{
    if (current + 1 >= steps.size())
    {
        stop();
        return;
    }
    ++current;
    resized();
    repaint();
}

bool Tour::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        stop();
        return true;
    }
    return false;
}

juce::Rectangle<int> Tour::bubbleBounds() const
{
    if (steps.empty())
        return {};
    const auto highlight = steps[current].highlight;
    // Below the region when there is room, else above it; never off the window.
    const int y = highlight.getBottom() + margin + bubbleHeight <= getHeight()
                      ? highlight.getBottom() + margin
                      : highlight.getY() - margin - bubbleHeight;
    const int x = std::clamp(highlight.getX() + margin, margin, std::max(margin, getWidth() - bubbleWidth - margin));
    return {x, std::max(margin, y), bubbleWidth, bubbleHeight};
}

void Tour::paint(juce::Graphics& g)
{
    if (steps.empty())
        return;
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto highlight = steps[current].highlight;
    {
        // Everything but the highlighted region is dimmed.
        const juce::Graphics::ScopedSaveState saved(g);
        g.excludeClipRegion(highlight);
        g.setColour(palette.scrim.withAlpha(scrimAlpha));
        g.fillRect(getLocalBounds());
    }
    g.setColour(palette.accent);
    g.drawRoundedRectangle(highlight.toFloat().reduced(1.0f), ui::tokens::radius::medium, 2.0f);

    const auto bubble = bubbleBounds();
    g.setColour(palette.surface1.withAlpha(1.0f));
    g.fillRoundedRectangle(bubble.toFloat(), ui::tokens::radius::medium);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(bubble.toFloat().reduced(0.5f), ui::tokens::radius::medium, 1.0f);
    auto content = bubble.reduced(padding);
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
    g.drawFittedText(steps[current].text, content.removeFromTop(content.getHeight() - nextButton.idealHeight() - 4),
                     juce::Justification::topLeft, 3, 1.0f);
    // Step dots.
    auto dots = content.removeFromLeft(static_cast<int>(steps.size()) * 12).toFloat();
    for (std::size_t i = 0; i < steps.size(); ++i)
    {
        g.setColour(i == current ? palette.accent : palette.hairline);
        g.fillEllipse(juce::Rectangle<float>(dotSize, dotSize)
                          .withCentre({dots.getX() + 4.0f + (static_cast<float>(i) * 12.0f), dots.getCentreY()}));
    }
}

void Tour::resized()
{
    if (steps.empty())
        return;
    nextButton.setButtonText(utf8(current + 1 == steps.size() ? strings::tour::done : strings::tour::next));
    const auto content = bubbleBounds().reduced(padding);
    auto row = content.withTop(content.getBottom() - nextButton.idealHeight());
    nextButton.setBounds(row.removeFromRight(nextButton.idealWidth()));
    row.removeFromRight(4);
    skipButton.setBounds(row.removeFromRight(skipButton.idealWidth()));
    skipButton.setVisible(current + 1 < steps.size());
}
} // namespace sideman
