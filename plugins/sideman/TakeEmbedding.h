#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <string>

namespace sideman
{
// *Embed takes in project* (plan §8.9, task P6.4): a take's audio as 24-bit FLAC, base64-encoded for the session
// state, and back to a 32-bit float WAV file.
constexpr std::int64_t embeddedTakesWarningBytes = std::int64_t{50} << 20; // the size Settings warns above

// Errors "take_missing", "take_unreadable".
Result<std::string> embedTake(const juce::File& wav);
// Writes the embedded audio to `wav`; errors "embedded_take_unreadable", "write_failed".
Result<void> restoreEmbeddedTake(const std::string& data, const juce::File& wav);
} // namespace sideman
