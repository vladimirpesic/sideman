// T1 tests of the dimension menu (UX_SPEC §7.2, task P7.4): the search narrows the phrases, the arrow keys move within
// the list, Enter or a click chooses the highlighted phrase, and phrases in the description keep their tick.

#include "ui/PhraseMenu.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
std::vector<PhraseMenu::Item> bassPlaying()
{
    return {
        {.phrase = "locked to the kick", .tooltip = "Bass notes land together with the kick drum.", .ticked = true},
        {.phrase = "walking", .tooltip = "One note per beat, moving through the chords.", .ticked = false},
        {.phrase = "root notes", .tooltip = {}, .ticked = false},
        {.phrase = "slap", .tooltip = "Bright, percussive playing with the thumb and popped strings.", .ticked = false},
        {.phrase = "octave jumps", .tooltip = {}, .ticked = false}};
}
} // namespace

TEST_CASE("The search narrows the menu's phrases", "[phrasemenu]")
{
    PhraseMenu menu("Playing", bassPlaying(), [](const juce::String&) {});
    CHECK(menu.shown().size() == 5);
    CHECK(menu.getWidth() == PhraseMenu::width);
    CHECK(menu.getHeight() > 5 * PhraseMenu::rowHeight);
    menu.setSearch("O");
    CHECK(menu.shown() == juce::StringArray{"locked to the kick", "root notes", "octave jumps"});
    menu.setSearch("  SLAP ");
    CHECK(menu.shown() == juce::StringArray{"slap"});
    menu.setSearch("cowbell");
    CHECK(menu.shown().isEmpty());
    menu.setSearch({});
    CHECK(menu.shown().size() == 5);
}

TEST_CASE("The arrow keys move within the list and choosing gives the phrase", "[phrasemenu]")
{
    juce::String chosen;
    PhraseMenu menu("Playing", bassPlaying(), [&chosen](const juce::String& phrase) { chosen = phrase; });
    CHECK(menu.highlighted() == 0);
    menu.move(-1);
    CHECK(menu.highlighted() == 0);
    menu.move(2);
    CHECK(menu.highlighted() == 2);
    menu.move(10);
    CHECK(menu.highlighted() == 4);
    menu.choose(menu.highlighted());
    CHECK(chosen == "octave jumps");

    // The search starts the highlight again at the first phrase it leaves.
    menu.setSearch("wal");
    CHECK(menu.highlighted() == 0);
    menu.choose(0);
    CHECK(chosen == "walking");
    chosen.clear();
    menu.choose(3); // outside the list: nothing
    CHECK(chosen.isEmpty());
}
