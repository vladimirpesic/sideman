#pragma once

#include "common/Result.h"

#include <string>

namespace sideman::engine
{
// A new 256-bit session token from the operating system's cryptographically secure random number generator, as 64
// lower-case hexadecimal digits (plan §8.3).
Result<std::string> generateSessionToken();
} // namespace sideman::engine
