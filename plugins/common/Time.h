#pragma once

#include <chrono>
#include <string>

namespace sideman
{
// "YYYY-MM-DDThh:mm:ss.mmmZ" (ISO 8601, UTC, millisecond precision); independent of the locale and time zone.
std::string iso8601Utc(std::chrono::system_clock::time_point time);
} // namespace sideman
