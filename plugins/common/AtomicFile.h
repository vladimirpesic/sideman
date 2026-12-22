#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <string_view>

namespace sideman
{
// Replaces `file` with `content` so that readers see either the old or the new file, never a partial one: the content
// goes to a temporary sibling file, which is flushed to disk and then renamed over `file`. On POSIX the file is
// readable and writable by its owner only (mode 0600). Error code "io_error".
Result<void> writeFileAtomically(const juce::File& file, std::string_view content);
} // namespace sideman
