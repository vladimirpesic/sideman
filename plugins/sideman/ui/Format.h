#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>

namespace sideman::ui
{
// Numbers in UI copy (UX_SPEC §1.1).

// Sizes in decimal units with one decimal below 10: "4.4 GB", "709 MB", "12 kB".
juce::String sizeText(std::int64_t bytes);
// A transfer speed: "12.3 MB/s".
juce::String speedText(double bytesPerSecond);
// An estimated time: "Less than a minute", "About {n} min", "About {h} h {m} min".
juce::String etaText(double seconds);
// A song position or length: "0:32", "3:05".
juce::String minutesAndSeconds(double seconds);
// A whole percentage: "42%".
juce::String percentText(double fraction);
} // namespace sideman::ui
