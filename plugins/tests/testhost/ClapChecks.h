// sideman-testhost's checks for the CLAP format (plan §10.2 T5, task P0.9).
#pragma once

#include "common/StorageLocations.h"

#include <juce_core/juce_core.h>

namespace sideman::testhost
{
// Loads the Sideman CLAP at `clap` (a .clap file in its Sideman/ folder, or a .clap bundle on macOS) through the CLAP C
// API and checks it the way the VST3 is checked: descriptor, audio ports including "Song", latency and tail,
// parameters, bit-exact pass-through and the song monitor, a state round trip and, when `storage` is given, that the
// editor starts the engine. Returns the test host's exit status (0 passed, 1 a check failed, 2 the plugin cannot be
// loaded).
int runClapChecks(const juce::File& clap, const StorageLocations* storage);
} // namespace sideman::testhost
