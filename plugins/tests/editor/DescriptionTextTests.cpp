// T1 tests of the description's phrases (UX_SPEC §6.7, task P7.4): whole-word phrase search, removal, replacement
// and re-insertion with the text tidied, and the three variations of the chips.

#include "editor/DescriptionText.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace sideman;

namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

// A variation keeps each chip's dimension and changes one or two phrases, each to another phrase.
void checkVariation(const std::vector<description::VariationPhrase>& variation,
                    const std::vector<description::ChipView>& chips)
{
    REQUIRE(variation.size() == chips.size());
    int changed = 0;
    for (std::size_t i = 0; i < variation.size(); ++i)
    {
        CHECK(variation[i].dimension == chips[i].dimension);
        CHECK((variation[i].phrase != chips[i].phrase) == variation[i].changed);
        changed += variation[i].changed ? 1 : 0;
    }
    CHECK(changed >= 1);
    CHECK(changed <= 2);
}
} // namespace

TEST_CASE("A phrase is found as whole words, ignoring case", "[description]")
{
    const juce::String text("Warm fingerstyle bass, locked to the kick, laid-back");
    CHECK(description::find(text, "fingerstyle bass") == juce::Range<int>(5, 21));
    CHECK(description::find(text, "WARM") == juce::Range<int>(0, 4));
    CHECK(description::contains(text, "laid-back"));
    CHECK_FALSE(description::contains(text, "laid")); // part of "laid-back"
    CHECK_FALSE(description::contains(text, "bas"));  // part of "bass"
    CHECK_FALSE(description::contains(text, ""));
    CHECK(description::find(utf8("congas, cajón"), utf8("cajón")) == juce::Range<int>(8, 13));
}

TEST_CASE("Removing, replacing and inserting phrases keeps the description tidy", "[description]")
{
    const juce::String text("synth bass, root notes,  driving , 80s synth-pop");
    CHECK(description::tidy(text) == "synth bass, root notes, driving, 80s synth-pop");
    CHECK(description::tidy(",, warm ,,  round   tone,") == "warm, round tone");
    CHECK(description::remove(text, "driving") == "synth bass, root notes, 80s synth-pop");
    CHECK(description::remove(text, "synth bass") == "root notes, driving, 80s synth-pop");
    CHECK(description::remove(text, "absent") == "synth bass, root notes, driving, 80s synth-pop");
    CHECK(description::replace(text, "root notes", "octave jumps")
          == "synth bass, octave jumps, driving, 80s synth-pop");
    CHECK(description::insert("synth bass, 80s synth-pop", "driving", 1) == "synth bass, driving, 80s synth-pop");
    CHECK(description::insert("synth bass", "driving", 9) == "synth bass, driving");
    CHECK(description::insert("", "driving", 0) == "driving");
    CHECK(description::slotOf(text, "Driving") == 2);
    CHECK(description::slotOf(text, "absent") == 4);
}

TEST_CASE("A chip turned off and on again goes back to its place", "[description]")
{
    const juce::String text("warm bass, walking, laid-back, 70s soul");
    const int slot = description::slotOf(text, "walking");
    const auto off = description::remove(text, "walking");
    CHECK(off == "warm bass, laid-back, 70s soul");
    CHECK(description::insert(off, "walking", slot) == text);
}

TEST_CASE("Variations change one or two chips each to one of their alternatives", "[description]")
{
    const std::vector<description::ChipView> chips{
        {.phrase = "synth bass", .dimension = "sound", .alternatives = {"808 sub", "upright bass"}},
        {.phrase = "root notes", .dimension = "playing", .alternatives = {"walking", "slap", "root notes"}},
        {.phrase = "driving", .dimension = "feel", .alternatives = {}},
    };
    const auto made = description::variations(chips);
    REQUIRE(made.size() == 3);
    for (const auto& variation : made)
        checkVariation(variation, chips);
    // One chip, then the next, then two at once; all three different.
    CHECK(made[0][0].phrase == "808 sub");
    CHECK(made[1][1].phrase == "walking");
    CHECK(made[2][0].phrase == "upright bass");
    CHECK(made[2][1].phrase == "slap");
    // The same chips give the same variations.
    CHECK(description::variations(chips).at(2).at(0).phrase == made[2][0].phrase);
}

TEST_CASE("A single chip's variations are up to three of its alternatives, one at a time", "[description]")
{
    const auto single = description::variations(
        {{.phrase = "warm", .dimension = "sound", .alternatives = {"round", "growly", "dark"}}});
    REQUIRE(single.size() == 3);
    CHECK(single[0][0].phrase == "round");
    CHECK(single[1][0].phrase == "growly");
    CHECK(single[2][0].phrase == "dark");
    CHECK(description::variations({}).empty());
    CHECK(description::variations({{.phrase = "driving", .dimension = "feel", .alternatives = {"driving"}}}).empty());
}

TEST_CASE("A polished description shows as words kept, removed and added", "[description]")
{
    using Kind = description::Change::Kind;
    const auto shown = description::changes("funky bass, slap, tight", "funky slap bass, tight groove");
    juce::String before;
    juce::String after;
    for (const auto& change : shown)
    {
        if (change.kind != Kind::added)
            before += change.text;
        if (change.kind != Kind::removed)
            after += change.text;
    }
    CHECK(before == "funky bass, slap, tight");      // the words struck through and kept give the original
    CHECK(after == "funky slap bass, tight groove"); // the words kept and added give the polished text
    CHECK(std::ranges::any_of(shown, [](const auto& change) { return change.kind == Kind::added; }));
    CHECK(std::ranges::any_of(shown, [](const auto& change) { return change.kind == Kind::removed; }));
    CHECK(description::changes("same words", "same words").size() == 1);
    CHECK(description::changes("", "new").front().kind == Kind::added);
}

TEST_CASE("A rewritten stretch shows the words struck through, then the words that replace them", "[description]")
{
    using Kind = description::Change::Kind;
    const auto rewritten = description::changes("fingerstyle electric bass, warm", "An explosive fusion, warm");
    REQUIRE(rewritten.size() == 3);
    CHECK(rewritten[0].kind == Kind::removed);
    CHECK(rewritten[0].text == "fingerstyle electric bass");
    CHECK(rewritten[1].kind == Kind::added);
    CHECK(rewritten[1].text == "An explosive fusion");
    CHECK(rewritten[2].kind == Kind::same);
    CHECK(rewritten[2].text == ", warm");
}
