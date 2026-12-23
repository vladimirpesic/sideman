// T1 tests of the song chip (task P6.5, UX_SPEC §4, §6.5): sizes from the value, the icon and the warning, at most
// 260 px; the skeletons and their shimmer on a stepped clock (still with reduced motion); only interactive chips open,
// by click, Space or Enter, and not while loading; the hover of interactive chips.

#include "ui/SidemanLookAndFeel.h"
#include "ui/SongChip.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
juce::MouseEvent clickOn(juce::Component& component)
{
    const auto centre = component.getLocalBounds().getCentre().toFloat();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            centre,
            juce::ModifierKeys(),
            juce::MouseInputSource::defaultPressure,
            juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation,
            juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY,
            &component,
            &component,
            juce::Time::getCurrentTime(),
            centre,
            juce::Time::getCurrentTime(),
            1,
            false};
}
} // namespace

TEST_CASE("A chip is as wide as its value, icon and warning, at most 260 px", "[songchip]")
{
    const int ring = 2 * tokens::layout::focusRingWidth;
    SongChip chip;
    chip.setValue("4/4");
    const int plain = chip.getWidth();
    chip.setValue("A minor", tokens::icons::pinned);
    const int withIcon = chip.getWidth();
    CHECK(withIcon > plain);
    chip.setWarning(true);
    CHECK(chip.getWidth() >= withIcon + 14 + 6);
    chip.setValue("warm soul groove with vintage keys, live drums and a laid-back pocket, recorded to tape");
    CHECK(chip.getWidth() == static_cast<int>(SongChip::maximumWidth) + ring);
    CHECK(chip.getHeight() == static_cast<int>(SongChip::pillHeight) + ring);
    CHECK(chip.getTitle().startsWith("warm soul groove"));
    chip.setTooltip("Tempo");
    CHECK(chip.getDescription() == "Tempo");
}

TEST_CASE("Skeletons are 72 or 132 px with a shimmer every 1.2 s, still with reduced motion", "[songchip]")
{
    double clock = 0.0;
    const int ring = 2 * tokens::layout::focusRingWidth;
    SongChip chip([&clock] { return clock; });
    CHECK(chip.isLoading());
    CHECK(chip.getWidth() == 72 + ring);
    chip.setLoading(SongChip::Skeleton::wide);
    CHECK(chip.getWidth() == 132 + ring);
    clock = 300.0;
    CHECK(chip.shimmerPosition() == Catch::Approx(0.25));
    clock = 1500.0;
    CHECK(chip.shimmerPosition() == Catch::Approx(0.25));

    SidemanLookAndFeel reduced(tokens::dark, true);
    chip.setLookAndFeel(&reduced);
    CHECK(chip.shimmerPosition() == -1.0f);
    chip.setLookAndFeel(nullptr);
    chip.setValue("Rock");
    CHECK_FALSE(chip.isLoading());
    CHECK(chip.shimmerPosition() == -1.0f);
}

TEST_CASE("Only interactive chips open, by click, Space or Enter, and not while loading", "[songchip]")
{
    SongChip key;
    int opens = 0;
    key.onOpen([&] { ++opens; });
    key.setValue("A minor");
    key.mouseUp(clickOn(key));
    CHECK_FALSE(key.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CHECK(opens == 0); // the tempo, time signature and loading chips only show their tooltip
    key.setInteractive(true);
    key.mouseUp(clickOn(key));
    CHECK(key.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK(key.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CHECK(opens == 3);
    key.setLoading(SongChip::Skeleton::regular);
    key.mouseUp(clickOn(key));
    CHECK_FALSE(key.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CHECK(opens == 3);
    CHECK(key.getWantsKeyboardFocus());
}

TEST_CASE("An interactive chip brightens on hover in 120 ms", "[songchip]")
{
    double clock = 0.0;
    SongChip style([&clock] { return clock; });
    style.setValue("Rock, blues");
    style.setInteractive(true);
    style.mouseEnter(clickOn(style));
    clock += 60.0;
    CHECK(style.hoverAmount() > 0.5f);
    clock += 60.0;
    CHECK(style.hoverAmount() == 1.0f);
    style.mouseExit(clickOn(style));
    clock += 120.0;
    CHECK(style.hoverAmount() == 0.0f);
}
