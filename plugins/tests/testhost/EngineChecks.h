// The check that the plugin's editor starts the engine, shared by every plugin format sideman-testhost loads.
#pragma once

#include "Checks.h"
#include "common/StorageLocations.h"

#include <juce_core/juce_core.h>

#include <chrono>
#include <functional>

namespace sideman::testhost
{
// How the check drives the plugin's editor through the plugin format being tested.
struct EditorControl
{
    std::function<bool()> open;                          // opens the editor; false when the plugin has none
    std::function<void()> close;                         // closes it again
    std::function<void(std::chrono::milliseconds)> wait; // runs the host for a while
};

// Opening the editor must start the engine that the plugin package contains at `engine` (plan §8.3, §9.5), the engine
// must be healthy and report the plugin's version, and it must shut down on request.
void checkEditorStartsEngine(const juce::File& engine, const StorageLocations& storage, const EditorControl& editor,
                             Checks& checks);
} // namespace sideman::testhost
