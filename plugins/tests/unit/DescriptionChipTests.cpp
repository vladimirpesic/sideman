// T1 tests of description chips (task P6.5, UX_SPEC §4, §6.7): the on/off morph in 120 ms on a stepped clock (at once
// with reduced motion), the keys that toggle, remove and ask for alternatives, the × target and the tooltips.

#include "ui/DescriptionChip.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

TEST_CASE("A chip morphs between on and off in 120 ms, or at once with reduced motion", "[chips]")
{
    double clock = 0.0;
    DescriptionChip chip("warm round tone", [&clock] { return clock; });
    CHECK(chip.isOn());
    CHECK(chip.onAmount() == 1.0f);
    chip.setOn(false);
    CHECK(chip.onAmount() == 1.0f);
    clock += 60.0;
    CHECK(chip.onAmount() < 0.2f); // easeOutCubic halfway
    clock += 60.0;
    CHECK(chip.onAmount() == 0.0f);

    SidemanLookAndFeel reduced(tokens::dark, true);
    DescriptionChip calm("laid-back", [&clock] { return clock; });
    calm.setLookAndFeel(&reduced);
    calm.setOn(false);
    CHECK(calm.onAmount() == 0.0f);
    calm.setLookAndFeel(nullptr);
}

TEST_CASE("Keys toggle, remove and ask for alternatives", "[chips]")
{
    DescriptionChip chip("locked to the kick");
    int toggles = 0;
    int removals = 0;
    int menus = 0;
    chip.onToggle([&](bool) { ++toggles; });
    chip.onRemove([&] { ++removals; });
    chip.onAlternatives([&] { ++menus; });
    CHECK(chip.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK_FALSE(chip.isOn());
    CHECK(chip.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CHECK(chip.isOn());
    CHECK(chip.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)));
    CHECK(chip.keyPressed(juce::KeyPress(juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0)));
    CHECK_FALSE(chip.keyPressed(juce::KeyPress('a')));
    CHECK(toggles == 2);
    CHECK(removals == 1);
    CHECK(menus == 1);
}

TEST_CASE("The remove target and the tooltips", "[chips]")
{
    DescriptionChip chip("warm round tone");
    CHECK(chip.getWidth() == chip.idealWidth());
    CHECK(chip.getHeight() == DescriptionChip::height);
    const auto cross = chip.removeArea();
    CHECK(cross.getRight() <= static_cast<float>(chip.getWidth()));
    CHECK(cross.getX() > static_cast<float>(chip.getWidth()) / 2.0f);
    CHECK(chip.tooltipAt(cross.getCentre()) == juce::String::fromUTF8("Remove “warm round tone”"));
    CHECK(chip.tooltipAt({4.0f, 12.0f}).startsWith("warm round tone\nClick to turn it on or off"));
    CHECK(chip.getTitle() == "warm round tone");
    CHECK(chip.getWantsKeyboardFocus());
    chip.setMenuOpen(true);
    CHECK(chip.isMenuOpen());
}
