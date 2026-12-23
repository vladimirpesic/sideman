// T1 tests of the theme layer (task P6.5): palettes from the tokens, theme choice, the embedded Inter font at each text
// style's weight and optical size, and every icon the tokens name, embedded and drawn in its tint.

#include "ui/Theme.h"

#include <catch2/catch_test_macros.hpp>

#include <string_view>

using namespace sideman::ui;

namespace
{
// Whether any pixel of `image` is close to `colour` (anti-aliased edges blend into the background).
bool containsColour(const juce::Image& image, juce::Colour colour)
{
    for (int y = 0; y < image.getHeight(); ++y)
    {
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto pixel = image.getPixelAt(x, y);
            if (pixel.getAlpha() > 200 && std::abs(pixel.getRed() - colour.getRed()) < 24
                && std::abs(pixel.getGreen() - colour.getGreen()) < 24
                && std::abs(pixel.getBlue() - colour.getBlue()) < 24)
                return true;
        }
    }
    return false;
}

float variable(const juce::FontOptions& options, juce::FontFeatureTag tag)
{
    for (const auto& setting : options.getTypeface()->getConfiguredVariables())
    {
        if (setting.tag == tag)
            return setting.value;
    }
    return -1.0f;
}
} // namespace

TEST_CASE("Palettes are the tokens' colours, and the theme follows the choice", "[theme]")
{
    const auto dark = paletteOf(tokens::dark);
    CHECK(dark.background == juce::Colour(0xFF0E0F12));
    CHECK(dark.accent == juce::Colour(0xFF7C5CFF));
    CHECK(dark.surface1.getAlpha() == 0xD9); // glass
    const auto light = paletteOf(tokens::light);
    CHECK(light.textPrimary == juce::Colour(0xFF15171C));
    CHECK(light.warning == juce::Colour(0xFF9A5800));
    CHECK(&themeFor(ThemeChoice::dark, false) == &tokens::dark);
    CHECK(&themeFor(ThemeChoice::light, true) == &tokens::light);
    CHECK(&themeFor(ThemeChoice::matchSystem, true) == &tokens::dark);
    CHECK(&themeFor(ThemeChoice::matchSystem, false) == &tokens::light);
}

TEST_CASE("Text uses the embedded Inter at each style's weight and optical size", "[theme]")
{
    const juce::SharedResourcePointer<Typography> typography;
    REQUIRE(typography->inter() != nullptr);
    CHECK(typography->inter()->getName().startsWith("Inter"));
    for (const auto* style : {&tokens::type::caption, &tokens::type::body, &tokens::type::bodyStrong,
                              &tokens::type::numeric, &tokens::type::title, &tokens::type::heading})
    {
        const auto options = typography->font(*style);
        CHECK(options.getHeight() == style->size);
        CHECK(variable(options, juce::FontFeatureTag("wght")) == style->weight);
        CHECK(variable(options, juce::FontFeatureTag("opsz")) == style->opticalSize);
        CHECK(options.getTypeface() == typography->interAt(style->weight, style->opticalSize)); // made once
    }
}

TEST_CASE("Figures are tabular and the weight axis widens bold text", "[theme]")
{
    const juce::SharedResourcePointer<Typography> typography;
    const auto numeric = typography->font(tokens::type::numeric);
    CHECK(std::ranges::any_of(numeric.getFeatureSettings(), [](const juce::FontFeatureSetting& setting)
                              { return setting.tag == juce::FontFeatureTag("tnum"); }));
    // Bold text is wider than regular text of the same size: the weight axis applies.
    const juce::Font regular(typography->font(tokens::type::body));
    const juce::Font strong(typography->font(tokens::type::bodyStrong));
    const auto widthOf = [](const juce::Font& font)
    {
        return juce::GlyphArrangement::getStringWidth(font, "Warm fingerstyle electric bass");
    };
    CHECK(widthOf(regular) > 100.0f);
    CHECK(widthOf(strong) > widthOf(regular));
}

TEST_CASE("Every icon the tokens name is embedded and drawn in its tint", "[theme]")
{
    namespace icons = tokens::icons;
    for (const auto name : {icons::settings,
                            icons::info,
                            icons::chevronLeft,
                            icons::chevronRight,
                            icons::chevronDown,
                            icons::chevronUp,
                            icons::moreSuggestions,
                            icons::restart,
                            icons::close,
                            icons::add,
                            icons::check,
                            icons::warning,
                            icons::error,
                            icons::success,
                            icons::failed,
                            icons::tip,
                            icons::notes,
                            icons::play,
                            icons::pause,
                            icons::stop,
                            icons::trash,
                            icons::copy,
                            icons::folder,
                            icons::download,
                            icons::more,
                            icons::polish,
                            icons::variations,
                            icons::compare,
                            icons::level,
                            icons::muted,
                            icons::pinned,
                            icons::search,
                            icons::moreOptions,
                            icons::userGuide,
                            icons::licences,
                            icons::diagnostics,
                            icons::undo,
                            icons::grab,
                            icons::listen,
                            icons::dropFile,
                            icons::tempo,
                            icons::tempoChanged,
                            icons::externalLink,
                            icons::drums,
                            icons::bass,
                            icons::guitar,
                            icons::keys,
                            icons::strings,
                            icons::synth,
                            icons::brass,
                            icons::woodwinds,
                            icons::percussion,
                            icons::fx})
    {
        INFO(name);
        const auto tint = juce::Colour(0xFF7C5CFF);
        const auto drawable = icon(name, tint);
        REQUIRE(drawable != nullptr);
        const juce::Image image(juce::Image::ARGB, 32, 32, true, juce::SoftwareImageType());
        juce::Graphics g(image);
        drawable->drawWithin(g, {0.0f, 0.0f, 32.0f, 32.0f}, juce::RectanglePlacement::centred, 1.0f);
        CHECK(containsColour(image, tint));
    }
    CHECK(icon("no-such-icon.svg", juce::Colours::white) == nullptr);
}
