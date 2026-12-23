#include "ui/PianoRoll.h"

#include <algorithm>

namespace sideman::ui
{
void paintPianoRoll(juce::Graphics& g, juce::Rectangle<float> area, const notation::Notes& notes, double lengthSeconds,
                    std::optional<double> playheadSeconds, const Palette& palette)
{
    constexpr int smallestRange = 12;
    g.setColour(palette.surface1);
    g.fillRoundedRectangle(area, 4.0f);
    if (lengthSeconds <= 0.0)
        return;
    int lowest = 127;
    int highest = 0;
    for (const auto& note : notes.played)
    {
        lowest = std::min(lowest, note.pitch);
        highest = std::max(highest, note.pitch);
    }
    if (lowest > highest)
    {
        lowest = 60;
        highest = 60;
    }
    if (highest - lowest < smallestRange)
    {
        const int grow = smallestRange - (highest - lowest);
        lowest -= grow / 2;
        highest += grow - (grow / 2);
    }
    const auto inner = area.reduced(4.0f, 3.0f);
    const float row = inner.getHeight() / static_cast<float>(highest - lowest + 1);
    const auto xAt = [&](double seconds)
    {
        return inner.getX() + (static_cast<float>(seconds / lengthSeconds) * inner.getWidth());
    };
    g.setColour(palette.accent);
    for (const auto& note : notes.played)
    {
        const float left = std::clamp(xAt(note.startSeconds), inner.getX(), inner.getRight());
        const float right = std::clamp(xAt(note.endSeconds), left + 1.0f, inner.getRight());
        const float top = inner.getBottom() - (static_cast<float>(note.pitch - lowest + 1) * row);
        g.fillRoundedRectangle(left, top, right - left, std::max(1.5f, row - 0.5f), 1.0f);
    }
    if (playheadSeconds && *playheadSeconds >= 0.0 && *playheadSeconds <= lengthSeconds)
    {
        g.setColour(palette.textPrimary);
        const float x = xAt(*playheadSeconds);
        g.drawLine(x, area.getY() + 1.0f, x, area.getBottom() - 1.0f, 1.0f);
    }
}
} // namespace sideman::ui
