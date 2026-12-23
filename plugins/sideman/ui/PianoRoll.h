#pragma once

#include "Notes.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace sideman::ui
{
// The notes preview of a take card (UX_SPEC §6.12): the played notes as bars over the take's length, pitch upwards
// (at least an octave tall), and the playhead when it is inside the take.
void paintPianoRoll(juce::Graphics& g, juce::Rectangle<float> area, const notation::Notes& notes, double lengthSeconds,
                    std::optional<double> playheadSeconds, const Palette& palette);
} // namespace sideman::ui
