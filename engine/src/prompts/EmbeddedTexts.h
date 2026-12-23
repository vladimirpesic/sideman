#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace sideman::engine
{
// A text file built into the engine (engine/prompts/*.json and their schemas, cmake/EmbedText.cmake), stored in
// pieces because one string literal may hold at most 16 KB on MSVC.
struct EmbeddedText
{
    std::string_view name;
    std::span<const std::string_view> chunks;
};

// Every embedded file, in the order the build lists them.
std::span<const EmbeddedText> embeddedTexts() noexcept;

// The whole text of an embedded file by name ("vocabulary.json"); nothing for a name that is not embedded.
std::optional<std::string> embeddedText(std::string_view name);
} // namespace sideman::engine
