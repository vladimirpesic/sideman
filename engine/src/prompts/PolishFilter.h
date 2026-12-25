#pragma once

#include "prompts/Vocabulary.h"

#include <string>
#include <string_view>

namespace sideman::engine
{
// Polish filtered to the part (ADR-052, owner decision 2026-12-23). The arranger's format pass writes about a whole
// song; its input is framed as a single part of the chosen instrument, and the phrases of its rewrite that name other
// instruments or vocals are dropped before the text is offered.

// The format pass's input: the description framed as one part of `instrumentLabel` ("Bass").
std::string framePolishInput(std::string_view caption, std::string_view instrumentLabel);

// The rewrite's phrases (split at sentence ends, commas, semicolons and " and ") that name neither another instrument
// than `instrument` nor vocals, joined with ", "; empty when none is left.
std::string keepPart(const Vocabulary& vocabulary, std::string_view rewrite, std::string_view instrument);
} // namespace sideman::engine
