#include "ui/Skeleton.h"

#include <cmath>

namespace sideman::ui
{
namespace
{
constexpr float shimmerTint = 0.10f; // the highlight: 10 % primary text over surface 2
} // namespace

float shimmerPosition(double nowMs, bool reducedMotion) noexcept
{
    if (reducedMotion)
        return -1.0f;
    const double period = tokens::motion::shimmerPeriodMs;
    return static_cast<float>(std::fmod(nowMs, period) / period);
}

void paintSkeleton(juce::Graphics& g, juce::Rectangle<float> area, float radius, const Palette& palette, float position)
{
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(area, radius);
    if (position < 0.0f)
        return;
    // A highlight as wide as the area sweeps from its right edge to past its left (background-size 200 %).
    const float width = area.getWidth();
    const float centre = area.getRight() - (position * 2.0f * width) + (width / 2.0f);
    juce::ColourGradient gradient(palette.surface2, centre - (width / 2.0f), 0.0f, palette.surface2,
                                  centre + (width / 2.0f), 0.0f, false);
    gradient.addColour(0.5, palette.surface2.interpolatedWith(palette.textPrimary, shimmerTint));
    g.setGradientFill(gradient);
    g.fillRoundedRectangle(area, radius);
}
} // namespace sideman::ui
