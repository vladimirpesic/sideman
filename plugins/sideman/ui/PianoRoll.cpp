#include "ui/PianoRoll.h"

#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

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
    // Notes of one pitch less than half a pixel apart merge into one bar, so a long, dense take draws only the bars
    // that can be told apart (plan §10.4: at most 2 ms a frame); bars too short for rounded corners are plain.
    std::vector<std::vector<std::pair<float, float>>> rows(static_cast<std::size_t>(highest - lowest + 1));
    for (const auto& note : notes.played)
    {
        const float left = std::clamp(xAt(note.startSeconds), inner.getX(), inner.getRight());
        const float right = std::clamp(xAt(note.endSeconds), left + 1.0f, inner.getRight());
        rows[static_cast<std::size_t>(note.pitch - lowest)].emplace_back(left, right);
    }
    constexpr float joinWithin = 0.5f;
    constexpr float corner = 1.0f;
    const float height = std::max(1.5f, row - 0.5f);
    g.setColour(palette.accent);
    for (std::size_t pitch = 0; pitch < rows.size(); ++pitch)
    {
        auto& bars = rows[pitch];
        if (bars.empty())
            continue;
        std::ranges::sort(bars);
        const float top = inner.getBottom() - (static_cast<float>(pitch + 1) * row);
        const auto draw = [&g, top, height](float left, float right)
        {
            if (right - left >= 3.0f * corner)
                g.fillRoundedRectangle(left, top, right - left, height, corner);
            else
                g.fillRect(left, top, right - left, height);
        };
        auto [left, right] = bars.front();
        for (std::size_t i = 1; i < bars.size(); ++i)
        {
            if (bars[i].first <= right + joinWithin)
            {
                right = std::max(right, bars[i].second);
                continue;
            }
            draw(left, right);
            std::tie(left, right) = bars[i];
        }
        draw(left, right);
    }
    if (playheadSeconds && *playheadSeconds >= 0.0 && *playheadSeconds <= lengthSeconds)
    {
        g.setColour(palette.textPrimary);
        const float x = xAt(*playheadSeconds);
        g.drawLine(x, area.getY() + 1.0f, x, area.getBottom() - 1.0f, 1.0f);
    }
}
} // namespace sideman::ui
