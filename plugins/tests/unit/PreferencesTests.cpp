// T1 tests of Sideman's own settings for the user (task P7.7, UX_SPEC §6.13).

#include "Preferences.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

using sideman::Preferences;

TEST_CASE("Preferences round-trip through their JSON and keep defaults for what is missing or unknown", "[preferences]")
{
    const Preferences::Values chosen{.theme = Preferences::Theme::light,
                                     .reduceMotion = sideman::ui::ReduceMotionSetting::on,
                                     .autoSelect = false,
                                     .tips = false,
                                     .tourSeen = true,
                                     .notesAuto = false,
                                     .midiQuantised = true,
                                     .pitchBends = true};
    CHECK(Preferences::parse(Preferences::serialise(chosen)) == chosen);
    CHECK(Preferences::parse("not json") == Preferences::Values{});
    const auto partial = Preferences::parse(R"({"version": 1, "theme": "system", "reduce_motion": "sideways"})");
    CHECK(partial.theme == Preferences::Theme::matchSystem);
    CHECK(partial.reduceMotion == sideman::ui::ReduceMotionSetting::matchSystem);
    CHECK(partial.autoSelect);
    CHECK(partial.tips);
    CHECK(partial.notesAuto); // notes are written out automatically unless the user turns it off
    CHECK_FALSE(partial.midiQuantised);
    CHECK_FALSE(partial.pitchBends);
}

TEST_CASE("Preferences are saved when they change, announced, and read back by the next window", "[preferences]")
{
    const sideman::test::TemporaryFolder folder;
    const auto file = folder.path().getChildFile("app data/preferences.json");
    Preferences first(file);
    CHECK(first.values() == Preferences::Values{});
    auto values = first.values();
    values.theme = Preferences::Theme::light;
    values.autoSelect = false;
    first.set(values);
    REQUIRE(file.existsAsFile());
    CHECK_FALSE(file.getSiblingFile("preferences.json.new").exists());
    const Preferences second(file);
    CHECK(second.values() == values);
}
