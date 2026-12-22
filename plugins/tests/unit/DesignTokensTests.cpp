// The generated design values (plugins/sideman/ui/DesignTokens.h from design/tokens.json, plan §5.5) as the plugin
// sees them: contrast in both themes, the layout of the default window, and the motion limits.
#include "sideman/ui/DesignTokens.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace
{
namespace tokens = sideman::ui::tokens;

struct Rgb
{
    double red;
    double green;
    double blue;
};

double channel(std::uint32_t argb, int shift)
{
    return static_cast<double>((argb >> static_cast<unsigned>(shift)) & 0xFFU) / 255.0;
}

double alpha(std::uint32_t argb)
{
    return channel(argb, 24);
}

// `argb` composited over an opaque colour.
Rgb over(std::uint32_t argb, Rgb below)
{
    const double a = alpha(argb);
    return {.red = (channel(argb, 16) * a) + (below.red * (1.0 - a)),
            .green = (channel(argb, 8) * a) + (below.green * (1.0 - a)),
            .blue = (channel(argb, 0) * a) + (below.blue * (1.0 - a))};
}

double linear(double value)
{
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double luminance(Rgb colour)
{
    return (0.2126 * linear(colour.red)) + (0.7152 * linear(colour.green)) + (0.0722 * linear(colour.blue));
}

// WCAG 2 contrast ratio of `foreground` on `background`, both composited over the theme's page background.
double contrast(const tokens::Theme& theme, std::uint32_t foreground, std::uint32_t background)
{
    const Rgb page = over(theme.colours.background, {.red = 0.0, .green = 0.0, .blue = 0.0});
    const Rgb below = over(background, page);
    const double first = luminance(over(foreground, below));
    const double second = luminance(below);
    return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
}

void checkTextContrast(const tokens::Theme& theme)
{
    const auto& c = theme.colours;
    for (const std::uint32_t surface : {c.background, c.surface1, c.surface2})
    {
        for (const std::uint32_t text : {c.textPrimary, c.textSecondary, c.accentText, c.success, c.warning, c.danger})
            CHECK(contrast(theme, text, surface) >= 4.5);
        CHECK(contrast(theme, c.accent, surface) >= 3.0);
    }
    for (const std::uint32_t fill : {c.accentFill, c.accentFillHover, c.accentFillPressed})
        CHECK(contrast(theme, c.onAccent, fill) >= 4.5);
}

// Inter's variable axes: weight 100–900, optical size 14–32.
void checkTextStyle(const tokens::TextStyle& style)
{
    CHECK(style.lineHeight >= style.size);
    CHECK(style.weight >= 100.0f);
    CHECK(style.weight <= 900.0f);
    CHECK(style.opticalSize >= 14.0f);
    CHECK(style.opticalSize <= 32.0f);
}
} // namespace

TEST_CASE("Text in both themes meets WCAG AA contrast", "[design]")
{
    SECTION("dark")
    {
        checkTextContrast(tokens::dark);
    }
    SECTION("light")
    {
        checkTextContrast(tokens::light);
    }
}

TEST_CASE("The regions fill the default window and the sizes are ordered", "[design]")
{
    using namespace tokens::layout;
    CHECK(regionHeader + regionListen + regionDescribe + regionGenerate + regionTakes == windowDefaultHeight);
    CHECK(windowMinimumWidth <= windowDefaultWidth);
    CHECK(windowDefaultWidth <= windowMaximumWidth);
    CHECK(windowMinimumHeight <= windowDefaultHeight);
    CHECK(windowDefaultHeight <= windowMaximumHeight);
    CHECK(windowMinimumWidth < narrowWidth);
    CHECK(narrowWidth < wideWidth);
    CHECK(hitTarget >= 24);
    CHECK(tokens::radius::small < tokens::radius::medium);
    CHECK(tokens::radius::medium < tokens::radius::large);
}

TEST_CASE("Motion stays within its maximum duration", "[design]")
{
    using namespace tokens::motion;
    for (const int duration : {quickMs, stateMs, panelMs, staggerMs, reducedFadeMs, springResponseMs})
    {
        CHECK(duration > 0);
        CHECK(duration <= maximumMs);
    }
}

TEST_CASE("Text styles use the embedded variable font within its axes", "[design]")
{
    using namespace tokens::type;
    CHECK(fontFile == "InterVariable.ttf");
    for (const auto& style :
         std::array{caption, captionStrong, sectionHeading, body, bodyStrong, numeric, title, heading})
        checkTextStyle(style);
    CHECK(numeric.tabular);
}
