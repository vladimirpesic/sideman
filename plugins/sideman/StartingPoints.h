#pragma once

#include "Session.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace sideman
{
// A built-in starting point for a description (UX_SPEC §5.4 "Engine not ready"): a template of the content library with
// its default chips filled in.
struct StartingPoint
{
    std::string title;
    std::string caption;
    std::vector<Session::Chip> chips;
};

// The instrument's first `count` templates of engine/prompts/templates.json, built into the plugin, for the carousel
// when the sound engine has given no suggestions. A phrase whose chip is off by default is left out, as the engine
// fills a template.
[[nodiscard]] std::vector<StartingPoint> startingPoints(std::string_view instrument, std::size_t count);
} // namespace sideman
