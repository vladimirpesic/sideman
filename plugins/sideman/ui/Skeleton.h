#pragma once

#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace sideman::ui
{
// The skeleton of something still loading (UX_SPEC §4, §12): surface 2 with a highlight of 10 % primary text that
// crosses it from right to left once per 1.2 s (the prototype's shimmer); a still surface 2 with Reduce motion &
// effects.

// Where the highlight is now (0 … 1), or -1 when it stands still.
float shimmerPosition(double nowMs, bool reducedMotion) noexcept;

// Fills `area` (rounded by `radius`) as a skeleton with the highlight at `position` (-1: none).
void paintSkeleton(juce::Graphics& g, juce::Rectangle<float> area, float radius, const Palette& palette,
                   float position);
} // namespace sideman::ui
