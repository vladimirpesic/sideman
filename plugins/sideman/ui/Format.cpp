#include "ui/Format.h"

#include "ui/Strings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace sideman::ui
{
namespace
{
constexpr double thousand = 1000.0;
constexpr double oneDecimalBelow = 10.0;
constexpr double minute = 60.0;
constexpr int minutesPerHour = 60;
constexpr int secondsPerMinute = 60;

juce::String scaled(double value, std::span<const char* const> units)
{
    std::size_t unit = 0;
    while (value >= thousand && unit + 1 < units.size())
    {
        value /= thousand;
        ++unit;
    }
    // Rounding may reach the next unit ("999.96 MB" is "1.0 GB").
    if (unit + 1 < units.size() && std::round(value) >= thousand)
    {
        value /= thousand;
        ++unit;
    }
    const auto number = unit > 0 && value < oneDecimalBelow ? juce::String(value, 1) : juce::String(std::lround(value));
    return number + " " + units[unit];
}
} // namespace

juce::String sizeText(std::int64_t bytes)
{
    static constexpr std::array<const char*, 5> units{"bytes", "kB", "MB", "GB", "TB"};
    return scaled(static_cast<double>(std::max<std::int64_t>(bytes, 0)), units);
}

juce::String speedText(double bytesPerSecond)
{
    static constexpr std::array<const char*, 4> units{"B/s", "kB/s", "MB/s", "GB/s"};
    return scaled(std::max(bytesPerSecond, 0.0), units);
}

juce::String etaText(double seconds)
{
    if (seconds < minute)
        return juce::String::fromUTF8(strings::editor::etaUnderMinute);
    const auto minutes = static_cast<int>(std::lround(seconds / minute));
    if (minutes < minutesPerHour)
        return juce::String::fromUTF8(strings::editor::etaMinutes).replace("{n}", juce::String(minutes));
    return juce::String::fromUTF8(strings::editor::etaHours)
        .replace("{h}", juce::String(minutes / minutesPerHour))
        .replace("{m}", juce::String(minutes % minutesPerHour));
}

juce::String minutesAndSeconds(double seconds)
{
    const auto whole = static_cast<int>(std::lround(std::max(seconds, 0.0)));
    return juce::String(whole / secondsPerMinute) + ":" + juce::String(whole % secondsPerMinute).paddedLeft('0', 2);
}

juce::String percentText(double fraction)
{
    constexpr double hundred = 100.0;
    return juce::String(static_cast<int>(std::floor(std::clamp(fraction, 0.0, 1.0) * hundred))) + "%";
}
} // namespace sideman::ui
