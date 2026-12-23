#pragma once

#include "ui/Strings.h"

#include <juce_core/juce_core.h>

namespace sideman::ui
{
// A catalogue tooltip as the text tooltips show: the title, then the body, then the tip line (UX_SPEC §8).
inline juce::String tooltipText(const strings::Tooltip& tooltip)
{
    auto text = juce::String::fromUTF8(tooltip.title) + "\n" + juce::String::fromUTF8(tooltip.body);
    if (tooltip.hint != nullptr)
        text << "\n" << juce::String::fromUTF8(tooltip.hint);
    return text;
}
} // namespace sideman::ui
