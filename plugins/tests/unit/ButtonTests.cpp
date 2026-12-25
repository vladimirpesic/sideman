// T1 tests of the buttons (task P6.5, UX_SPEC §4, §12): hover changes in 120 ms on a stepped clock and at once with
// Reduce motion & effects; a busy primary button is disabled while it spins; icon buttons have their target size,
// tooltip and accessible name; text sizes the buttons, and a text button's label fits inside its focus ring; heights
// follow the design.

#include "ui/Buttons.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

TEST_CASE("Hover changes in 120 ms, or at once with reduced motion", "[buttons]")
{
    double clock = 0.0;
    SidemanButton button(SidemanButton::Kind::secondary, "Cancel", {}, [&clock] { return clock; });
    button.setSize(120, 32);
    CHECK(button.hoverAmount() == 0.0f);
    button.setState(juce::Button::buttonOver);
    CHECK(button.hoverAmount() == 0.0f);
    clock += 60.0;
    CHECK(button.hoverAmount() > 0.8f); // easeOutCubic halfway
    clock += 60.0;
    CHECK(button.hoverAmount() == 1.0f);
    button.setState(juce::Button::buttonNormal);
    clock += 120.0;
    CHECK(button.hoverAmount() == 0.0f);

    SidemanLookAndFeel reduced(tokens::dark, true);
    SidemanButton calm(SidemanButton::Kind::text, "Show in folder", {}, [&clock] { return clock; });
    calm.setLookAndFeel(&reduced);
    calm.setState(juce::Button::buttonOver);
    CHECK(calm.hoverAmount() == 1.0f);
    calm.setLookAndFeel(nullptr);
}

TEST_CASE("A busy primary or secondary button spins and cannot be pressed", "[buttons]")
{
    SidemanButton generate(SidemanButton::Kind::primary, "Generate");
    generate.setBusy(true);
    CHECK(generate.isBusy());
    CHECK_FALSE(generate.isEnabled());
    generate.setBusy(false);
    CHECK(generate.isEnabled());
    // A busy secondary button ("Polishing…") keeps its label beside the spinner, and is wider for it.
    SidemanButton secondary(SidemanButton::Kind::secondary, "Polishing");
    const int idle = secondary.idealWidth();
    secondary.setBusy(true);
    CHECK(secondary.isBusy());
    CHECK_FALSE(secondary.isEnabled());
    CHECK(secondary.idealWidth() > idle);
    SidemanButton text(SidemanButton::Kind::text, "Show in folder");
    text.setBusy(true); // text and icon buttons have no busy state
    CHECK_FALSE(text.isBusy());
    CHECK(text.isEnabled());
}

TEST_CASE("Icon buttons have their target, tooltip and accessible name", "[buttons]")
{
    SidemanButton settings(SidemanButton::Kind::icon, "Settings", tokens::icons::settings);
    CHECK(settings.getWidth() == tokens::layout::hitTarget);
    CHECK(settings.getHeight() == tokens::layout::hitTarget);
    CHECK(settings.getTooltip() == "Settings");
    CHECK(settings.getTitle() == "Settings");
    CHECK(settings.idealWidth() == tokens::layout::hitTarget);
    CHECK(settings.getWantsKeyboardFocus());
}

TEST_CASE("Buttons are as wide as their label needs", "[buttons]")
{
    const SidemanButton text(SidemanButton::Kind::text, "Replace");
    const SidemanButton primary(SidemanButton::Kind::primary, "Replace");
    CHECK(text.idealWidth() > 20);
    CHECK(primary.idealWidth() >= text.idealWidth() + static_cast<int>(2 * tokens::spacing::l) - 1);
}

TEST_CASE("A text button's label fits inside its focus ring at its own width", "[buttons]")
{
    SidemanLookAndFeel look(tokens::dark);
    SidemanButton remove(SidemanButton::Kind::text, "Remove");
    remove.setLookAndFeel(&look);
    const juce::Font font(look.typography().font(tokens::type::body));
    const float label = juce::GlyphArrangement::getStringWidth(font, "Remove");
    CHECK(static_cast<float>(remove.idealWidth()) >= label + (2.0f * tokens::layout::focusRingWidth));
    remove.setLookAndFeel(nullptr);
}

TEST_CASE("Buttons are as tall as the design: 32 px, 28 px small, with the focus ring's margin", "[buttons]")
{
    const int ring = 2 * tokens::layout::focusRingWidth;
    SidemanButton generate(SidemanButton::Kind::primary, "Generate");
    CHECK(generate.idealHeight() == 32 + ring);
    CHECK(generate.getHeight() == generate.idealHeight());
    const int regularWidth = generate.idealWidth();
    generate.setSmall(true);
    CHECK(generate.isSmall());
    CHECK(generate.idealHeight() == tokens::layout::hitTarget + ring);
    CHECK(generate.idealWidth() < regularWidth); // caption text and 12 px padding
    SidemanButton replace(SidemanButton::Kind::text, "Replace");
    replace.setSmall(true); // text buttons have one size
    CHECK_FALSE(replace.isSmall());
    CHECK(replace.idealHeight() == 24 + ring);
    SidemanButton close(SidemanButton::Kind::icon, "Close", tokens::icons::close);
    close.setSmall(true); // a smaller icon in the same target
    CHECK(close.isSmall());
    CHECK(close.idealHeight() == tokens::layout::hitTarget);
    CHECK(close.idealWidth() == tokens::layout::hitTarget);
}

namespace
{
// The average saturation of a button's drawn pixels: grey text for a quiet button, the accent colour otherwise.
float saturation(SidemanButton& button)
{
    button.setSize(button.idealWidth(), button.idealHeight());
    const auto image = button.createComponentSnapshot(button.getLocalBounds(), true, 2.0f);
    float total = 0.0f;
    int drawn = 0;
    for (int y = 0; y < image.getHeight(); ++y)
    {
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto pixel = image.getPixelAt(x, y);
            if (pixel.getAlpha() > 128)
            {
                total += pixel.getSaturation();
                ++drawn;
            }
        }
    }
    return drawn > 0 ? total / static_cast<float>(drawn) : -1.0f;
}
} // namespace

TEST_CASE("Quiet text buttons are grey, with room for their icon and chevron", "[buttons]")
{
    SidemanLookAndFeel look(tokens::dark);
    SidemanButton accent(SidemanButton::Kind::text, "+ Sound");
    SidemanButton quiet(SidemanButton::Kind::text, "+ Sound");
    accent.setLookAndFeel(&look);
    quiet.setLookAndFeel(&look);
    quiet.setQuiet(true);
    CHECK(quiet.isQuiet());
    CHECK(saturation(quiet) >= 0.0f);
    CHECK(saturation(quiet) < 0.15f);
    CHECK(saturation(accent) > 0.3f);

    SidemanButton options(SidemanButton::Kind::text, "More options", tokens::icons::moreOptions);
    SidemanButton plain(SidemanButton::Kind::text, "More options");
    options.setLookAndFeel(&look);
    plain.setLookAndFeel(&look);
    const int withIcon = options.idealWidth();
    CHECK(withIcon == plain.idealWidth() + 20); // a 14 px icon and a 6 px gap
    options.setTrailingIcon(tokens::icons::chevronDown);
    CHECK(options.idealWidth() == withIcon + 20);
    options.setTrailingFlipped(true); // the popover is open: drawn turned over, same size
    CHECK(options.idealWidth() == withIcon + 20);
    for (auto* button : {&accent, &quiet, &options, &plain})
        button->setLookAndFeel(nullptr);
}

TEST_CASE("A filled button shows its shortcut after its label", "[buttons]")
{
    SidemanLookAndFeel look(tokens::dark);
    SidemanButton generate(SidemanButton::Kind::primary, "Generate");
    generate.setLookAndFeel(&look);
    const int bare = generate.idealWidth();
    generate.setShortcut("Ctrl+Enter");
    CHECK(generate.shortcutText() == "Ctrl+Enter");
    CHECK(generate.idealWidth() > bare + 40);
    generate.setSize(generate.idealWidth(), generate.idealHeight());
    // Drawn in one piece: the label's and the shortcut's pixels on both halves of the button.
    const auto image = generate.createComponentSnapshot(generate.getLocalBounds(), true, 1.0f);
    const auto textIn = [&image](int from, int to)
    {
        for (int x = from; x < to; ++x)
        {
            for (int y = 0; y < image.getHeight(); ++y)
            {
                if (image.getPixelAt(x, y).getBrightness() > 0.95f)
                    return true;
            }
        }
        return false;
    };
    CHECK(textIn(0, image.getWidth() / 2));
    CHECK(textIn(image.getWidth() / 2, image.getWidth()));
    generate.setLookAndFeel(nullptr);
}

TEST_CASE("A toggle button turns on and off and shows it with the accent tint", "[buttons]")
{
    SidemanLookAndFeel look(tokens::dark);
    SidemanButton compare(SidemanButton::Kind::toggle, "Compare", tokens::icons::compare);
    compare.setLookAndFeel(&look);
    CHECK(compare.getClickingTogglesState());
    CHECK(compare.idealHeight() == 26 + (2 * tokens::layout::focusRingWidth));
    SidemanButton plain(SidemanButton::Kind::toggle, "Compare");
    plain.setLookAndFeel(&look);
    CHECK(compare.idealWidth() == plain.idealWidth() + 20); // a 14 px icon and a 6 px gap
    compare.setSize(compare.idealWidth(), compare.idealHeight());
    const auto offSaturation = saturation(compare);
    compare.setToggleState(true, juce::dontSendNotification); // as a click does, the button toggling its state
    CHECK(saturation(compare) > offSaturation);               // the accent tint and border
    compare.setLookAndFeel(nullptr);
    plain.setLookAndFeel(nullptr);
}
