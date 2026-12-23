// T1 tests of the phase list (task P6.5, UX_SPEC §4, §9.2): three lines around the current phase, finished phases
// ticked and upcoming ones bulleted, the current phase's ellipsis counting up on a stepped clock (standing still with
// reduced motion), and the current phase as the accessible title.

#include "ui/PhaseList.h"
#include "ui/SidemanLookAndFeel.h"
#include "ui/Strings.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
juce::String text(const char* utf8)
{
    return juce::String::fromUTF8(utf8);
}

juce::StringArray generating()
{
    namespace phase = sideman::strings::phase;
    return {text(phase::preparing), text(phase::reading), text(phase::writing).replace("{part}", "bass part"),
            text(phase::rendering), text(phase::locking)};
}
} // namespace

TEST_CASE("Three lines show the phase before the current one and what follows", "[phases]")
{
    PhaseList list;
    list.setPhases(generating(), 0);
    CHECK(list.firstShown() == 0);
    CHECK(list.shownCount() == 3);
    list.setPhases(generating(), 2);
    CHECK(list.firstShown() == 1);
    CHECK(list.stateOf(1) == PhaseList::LineState::done);
    CHECK(list.stateOf(2) == PhaseList::LineState::current);
    CHECK(list.stateOf(3) == PhaseList::LineState::upcoming);
    list.setPhases(generating(), 4); // the last phase keeps three lines
    CHECK(list.firstShown() == 2);
    CHECK(list.shownCount() == 3);
    list.setPhases({text(sideman::strings::phase::stopping)}, 0);
    CHECK(list.firstShown() == 0);
    CHECK(list.shownCount() == 1);
    CHECK(list.idealHeight() == 3 * PhaseList::lineHeight);
}

TEST_CASE("The current phase counts its dots up every 300 ms, and stands still with reduced motion", "[phases]")
{
    double clock = 0.0;
    PhaseList list([&clock] { return clock; });
    list.setPhases(generating(), 1);
    CHECK(list.textOf(1) == "Reading the song");
    clock = 300.0;
    CHECK(list.textOf(1) == "Reading the song.");
    clock = 1000.0;
    CHECK(list.textOf(1) == "Reading the song...");
    CHECK(list.textOf(0) == text(sideman::strings::phase::preparing)); // finished phases keep their copy

    SidemanLookAndFeel reduced(tokens::dark, true);
    list.setLookAndFeel(&reduced);
    CHECK(list.textOf(1) == text(sideman::strings::phase::reading));
    list.setLookAndFeel(nullptr);
}

TEST_CASE("The current phase is the accessible title", "[phases]")
{
    PhaseList list;
    list.setPhases(generating(), 3);
    CHECK(list.getTitle() == text(sideman::strings::phase::rendering));
    list.setPhases(generating(), 7); // clamped to the last
    CHECK(list.getTitle() == text(sideman::strings::phase::locking));
    CHECK(list.stateOf(4) == PhaseList::LineState::current);
}
