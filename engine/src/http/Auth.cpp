#include "http/Auth.h"

#include <cstddef>

namespace sideman::engine
{
std::optional<std::string_view> bearerToken(std::string_view authorizationHeader) noexcept
{
    constexpr std::string_view scheme = "Bearer ";
    if (authorizationHeader.size() <= scheme.size() || !authorizationHeader.starts_with(scheme))
        return std::nullopt;
    const auto token = authorizationHeader.substr(scheme.size());
    if (token.find(' ') != std::string_view::npos)
        return std::nullopt;
    return token;
}

bool tokensEqual(std::string_view expected, std::string_view presented) noexcept
{
    if (expected.size() != presented.size())
        return false;
    unsigned int difference = 0;
    for (std::size_t index = 0; index < expected.size(); ++index)
        difference |= static_cast<unsigned int>(static_cast<unsigned char>(expected[index])
                                                ^ static_cast<unsigned char>(presented[index]));
    return difference == 0;
}
} // namespace sideman::engine
