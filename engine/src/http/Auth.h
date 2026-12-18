#pragma once

#include <optional>
#include <string_view>

namespace sideman::engine
{
// The token from an "Authorization: Bearer <token>" header value; std::nullopt for any other form.
std::optional<std::string_view> bearerToken(std::string_view authorizationHeader) noexcept;

// Compares two tokens in time that depends only on their lengths, so a client cannot learn a token byte by byte.
bool tokensEqual(std::string_view expected, std::string_view presented) noexcept;
} // namespace sideman::engine
