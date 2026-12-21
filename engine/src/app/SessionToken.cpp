#include "app/SessionToken.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#if defined(_WIN32)
#include <windows.h>

#include <bcrypt.h> // needs <windows.h> first
#elif defined(__APPLE__)
#include <cstdlib>
#else
#include <cerrno>
#include <sys/random.h>
#endif

namespace sideman::engine
{
namespace
{
constexpr std::size_t tokenBytes = 32;

bool fillRandom(std::array<std::uint8_t, tokenBytes>& bytes) noexcept
{
#if defined(_WIN32)
    return BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG)
           == 0;
#elif defined(__APPLE__)
    arc4random_buf(bytes.data(), bytes.size());
    return true;
#else
    std::size_t filled = 0;
    while (filled < bytes.size())
    {
        const auto count = ::getrandom(bytes.data() + filled, bytes.size() - filled, 0);
        if (count < 0)
        {
            if (errno == EINTR)
                continue;
            return false;
        }
        filled += static_cast<std::size_t>(count);
    }
    return true;
#endif
}
} // namespace

Result<std::string> generateSessionToken()
{
    std::array<std::uint8_t, tokenBytes> bytes{};
    if (!fillRandom(bytes))
        return makeError("random_unavailable", "The operating system's secure random number generator failed");

    constexpr std::string_view digits = "0123456789abcdef";
    std::string token;
    token.reserve(tokenBytes * 2);
    for (const auto byte : bytes)
    {
        token.push_back(digits[byte >> 4U]);
        token.push_back(digits[byte & 0x0FU]);
    }
    return token;
}
} // namespace sideman::engine
