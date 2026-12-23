#include "ui/Theme.h"

#include <SidemanAssets.h>

#include <array>
#include <utility>

namespace sideman::ui
{
namespace
{
juce::Colour fromArgb(std::uint32_t argb)
{
    return juce::Colour(argb);
}

// An embedded file by its original name.
std::pair<const char*, int> asset(std::string_view fileName)
{
    for (int i = 0; i < SidemanAssets::namedResourceListSize; ++i)
    {
        const auto* resource = SidemanAssets::namedResourceList[i];
        if (fileName == SidemanAssets::getNamedResourceOriginalFilename(resource))
        {
            int size = 0;
            const auto* data = SidemanAssets::getNamedResource(resource, size);
            return {data, size};
        }
    }
    return {nullptr, 0};
}
} // namespace

Palette paletteOf(const tokens::Theme& theme)
{
    const auto& c = theme.colours;
    return Palette{.background = fromArgb(c.background),
                   .surface1 = fromArgb(c.surface1),
                   .surface2 = fromArgb(c.surface2),
                   .hairline = fromArgb(c.hairline),
                   .textPrimary = fromArgb(c.textPrimary),
                   .textSecondary = fromArgb(c.textSecondary),
                   .accent = fromArgb(c.accent),
                   .accentHover = fromArgb(c.accentHover),
                   .accentPressed = fromArgb(c.accentPressed),
                   .accentText = fromArgb(c.accentText),
                   .accentFill = fromArgb(c.accentFill),
                   .accentFillHover = fromArgb(c.accentFillHover),
                   .accentFillPressed = fromArgb(c.accentFillPressed),
                   .onAccent = fromArgb(c.onAccent),
                   .success = fromArgb(c.success),
                   .warning = fromArgb(c.warning),
                   .danger = fromArgb(c.danger),
                   .scrim = fromArgb(c.scrim),
                   .shadow = fromArgb(c.shadow),
                   .glassHighlight = fromArgb(c.glassHighlight)};
}

const tokens::Theme& themeFor(ThemeChoice choice, bool systemIsDark) noexcept
{
    switch (choice)
    {
    case ThemeChoice::light:
        return tokens::light;
    case ThemeChoice::matchSystem:
        return systemIsDark ? tokens::dark : tokens::light;
    case ThemeChoice::dark:
        break;
    }
    return tokens::dark;
}

Typography::Typography()
{
    const auto [data, size] = asset(tokens::type::fontFile);
    if (data != nullptr)
        base = juce::Typeface::createSystemTypefaceFor(data, static_cast<std::size_t>(size));
}

juce::Typeface::Ptr Typography::interAt(float weight, float opticalSize) const
{
    auto& instance = instances[{weight, opticalSize}];
    if (instance == nullptr && base != nullptr)
    {
        const std::array settings{juce::FontVariableSetting("wght", weight),
                                  juce::FontVariableSetting("opsz", opticalSize)};
        instance = base->cloneWithVariableSettings(settings);
    }
    return instance;
}

juce::FontOptions Typography::font(const tokens::TextStyle& style) const
{
    // Options made from the typeface take its name and style, and no variables of their own.
    auto options = juce::FontOptions(interAt(style.weight, style.opticalSize))
                       .withHeight(style.size)
                       .withKerningFactor(style.tracking);
    if (style.tabular)
        options = options.withFeatureEnabled("tnum");
    return options;
}

std::unique_ptr<juce::Drawable> icon(std::string_view name, juce::Colour colour)
{
    const auto [data, size] = asset(name);
    if (data == nullptr)
        return nullptr;
    auto drawable = juce::Drawable::createFromImageData(data, static_cast<std::size_t>(size));
    if (drawable != nullptr)
        drawable->replaceColour(juce::Colours::black, colour); // the icons draw in currentColor, read as black
    return drawable;
}
} // namespace sideman::ui
