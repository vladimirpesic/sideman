#pragma once

#include <juce_core/juce_core.h>

namespace sideman::engine
{
// sideman-engine --estimate-key <wav> [--notes <json>] [--bpm <n> --time-signature <n/d>] (task P4.6): prints the key
// estimate of a song as JSON (the key object of audio.analyze) and returns the process exit code: 0, 1 when a file
// cannot be read, 2 for invalid arguments. For tools/analysis/evaluate_keys.py, --profiles, --bass-weight,
// --threshold and --change-penalty replace the estimator's chosen settings (ADR-048).
int runEstimateKey(const juce::ArgumentList& arguments);
} // namespace sideman::engine
