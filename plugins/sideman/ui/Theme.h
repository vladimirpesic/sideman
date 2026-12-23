#pragma once

#include "ui/DesignTokens.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <memory>
#include <string_view>
#include <utility>

namespace sideman::ui
{
// Settings → Appearance → Theme (UX_SPEC §6.13): Dark by default.
enum class ThemeChoice
{
    dark,
    light,
    matchSystem,
};

// The colours of a theme as JUCE colours, from design/tokens.json (through DesignTokens.h).
struct Palette
{
    juce::Colour background;
    juce::Colour surface1;
    juce::Colour surface2;
    juce::Colour hairline;
    juce::Colour textPrimary;
    juce::Colour textSecondary;
    juce::Colour accent;
    juce::Colour accentHover;
    juce::Colour accentPressed;
    juce::Colour accentText;
    juce::Colour accentFill;
    juce::Colour accentFillHover;
    juce::Colour accentFillPressed;
    juce::Colour onAccent;
    juce::Colour success;
    juce::Colour warning;
    juce::Colour danger;
    juce::Colour scrim;
    juce::Colour shadow;
    juce::Colour glassHighlight;
};

Palette paletteOf(const tokens::Theme& theme);
const tokens::Theme& themeFor(ThemeChoice choice, bool systemIsDark) noexcept;

// The embedded Inter (design/fonts/InterVariable.ttf) for the text styles. Hold it with
// juce::SharedResourcePointer<Typography> in what draws text: the typefaces then live while the UI does and are
// released before JUCE shuts down. Message thread.
class Typography
{
public:
    Typography();

    [[nodiscard]] juce::Typeface::Ptr inter() const noexcept { return base; }

    // Inter at a weight and optical size (the variable font's 'wght' and 'opsz' axes), made once per pair.
    [[nodiscard]] juce::Typeface::Ptr interAt(float weight, float opticalSize) const;
    // The style's font: its size, weight and optical size, tracking and tabular figures.
    [[nodiscard]] juce::FontOptions font(const tokens::TextStyle& style) const;

private:
    juce::Typeface::Ptr base;
    mutable std::map<std::pair<float, float>, juce::Typeface::Ptr> instances;
};

// An embedded icon (design/icons, tokens::icons names), drawn in `colour`; nothing for an unknown name.
std::unique_ptr<juce::Drawable> icon(std::string_view name, juce::Colour colour);
} // namespace sideman::ui
