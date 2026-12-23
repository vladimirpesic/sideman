// T1 tests of the instrument tiles (task P6.5, UX_SPEC §4, §6.6, §11): a click selects and reports; the arrow keys,
// Home and End move the focus and Enter or Space selects; the tiles share the row's width but keep 76 px, 32 px tall or
// 28 px in short windows; the hover in 120 ms; the tooltips and the radio group's name.

#include "ui/InstrumentTiles.h"
#include "ui/Strings.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

using namespace sideman::ui;

namespace
{
std::vector<InstrumentTiles::Instrument> instruments()
{
    return {{"Drums", "Drums", std::string(tokens::icons::drums)},
            {"Bass", "Bass", std::string(tokens::icons::bass)},
            {"Guitar", "Guitar", std::string(tokens::icons::guitar)},
            {"Keys", "Keys", std::string(tokens::icons::keys)}};
}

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

TEST_CASE("A click selects a tile and reports it", "[tiles]")
{
    InstrumentTiles row(instruments());
    std::vector<int> reported;
    row.onSelect([&](int index) { reported.push_back(index); });
    CHECK(row.selected() == -1);
    row.tile(1)->mouseUp(clickOn(*row.tile(1)));
    row.tile(1)->mouseUp(clickOn(*row.tile(1))); // already selected
    row.setSelected(3, juce::dontSendNotification);
    CHECK(row.selected() == 3);
    row.setSelected(9, juce::sendNotification); // outside: none
    CHECK(row.selected() == -1);
    CHECK(reported == std::vector<int>{1});
}

TEST_CASE("Arrow keys, Home and End move the focus; Enter and Space select", "[tiles]")
{
    InstrumentTiles row(instruments());
    std::vector<int> reported;
    row.onSelect([&](int index) { reported.push_back(index); });
    const auto press = [&row](const std::vector<int>& keys)
    {
        return std::ranges::all_of(keys, [&row](int key) { return row.keyPressed(juce::KeyPress(key)); });
    };
    CHECK(press({juce::KeyPress::rightKey, juce::KeyPress::downKey}));
    CHECK(row.focused() == 2);
    CHECK(row.selected() == -1); // moving the focus does not select
    // Enter selects; End, then Right stays on the last; Space selects it; Home.
    CHECK(press({juce::KeyPress::returnKey, juce::KeyPress::endKey, juce::KeyPress::rightKey, juce::KeyPress::spaceKey,
                 juce::KeyPress::homeKey}));
    CHECK(row.focused() == 0);
    CHECK_FALSE(row.keyPressed(juce::KeyPress('a')));
    CHECK(reported == std::vector<int>{2, 3});
}

TEST_CASE("Tiles share the row's width but keep 76 px; 32 px tall, 28 px in short windows", "[tiles]")
{
    const int ring = 2 * tokens::layout::focusRingWidth;
    InstrumentTiles row(instruments());
    CHECK(row.idealWidth() == (4 * 76) + (3 * 4) + ring);
    row.setSize(800, row.idealHeight());
    CHECK(row.tile(0)->getHeight() == 32);
    CHECK(row.tile(0)->getWidth() > 76);
    CHECK(row.tile(3)->getRight() <= 800);
    row.setSize(200, row.idealHeight()); // narrow: the editor scrolls the row
    CHECK(row.tile(0)->getWidth() >= 76);
    row.setShort(true);
    CHECK(row.idealHeight() == 28 + ring);
    CHECK(row.tile(0)->getHeight() == 28);
}

TEST_CASE("A tile brightens on hover in 120 ms; tooltips and the group's name", "[tiles]")
{
    double clock = 0.0;
    const InstrumentTiles row(instruments(), [&clock] { return clock; });
    auto& bass = *row.tile(1);
    bass.mouseEnter(clickOn(bass));
    clock += 60.0;
    CHECK(row.hoverAmount(1) > 0.5f);
    clock += 60.0;
    CHECK(row.hoverAmount(1) == 1.0f);
    CHECK(row.hoverAmount(0) == 0.0f);
    auto* tip = dynamic_cast<juce::TooltipClient*>(&bass);
    REQUIRE(tip != nullptr);
    CHECK(tip->getTooltip() == "Bass\n" + juce::String(sideman::strings::describe::instrumentBody));
    CHECK(bass.getTitle() == "Bass");
    CHECK(row.getTitle() == "Instrument");
    CHECK(row.getWantsKeyboardFocus());
}
