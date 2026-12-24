// T1 tests of the tracks Grab from project reads (UX_SPEC §6.2, task P7.2): until the user ticks tracks in the track
// picker, every unmuted track but Sideman's own; then the ticked ones, muted or not; the choice is kept with the
// project.

#include "Session.h"
#include "SidemanProcessor.h"
#include "common/Json.h"
#include "common/StateCodec.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <vector>

namespace
{
sideman::ReaperTrack track(const std::string& guid, bool muted, bool own)
{
    return {.handle = nullptr, .number = 1, .name = "Track", .muted = muted, .own = own, .guid = guid};
}

// The tracks a saved state of `processor` keeps for Grab, if any.
std::optional<std::vector<std::string>> savedChoice(sideman::SidemanProcessor& processor)
{
    juce::MemoryBlock state;
    processor.getStateInformation(state);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    REQUIRE(xml != nullptr);
    const auto decoded = sideman::StateCodec::decode(xml->getStringAttribute("session").toStdString());
    REQUIRE(decoded.ok());
    if (!decoded.value().state.songJson)
        return std::nullopt; // a new project: nothing chosen yet
    const auto song = sideman::json::Document::parse(*decoded.value().state.songJson);
    REQUIRE(song.ok());
    const auto tracks = song.value().root()["grab_tracks"];
    if (!tracks.isArray())
        return std::nullopt;
    std::vector<std::string> guids;
    guids.reserve(tracks.size());
    for (std::size_t i = 0; i < tracks.size(); ++i)
        guids.push_back(tracks.at(i).asString().value_or(""));
    return guids;
}
} // namespace

TEST_CASE("Grab reads every unmuted track but Sideman's own, or the tracks the user ticked", "[grab]")
{
    using sideman::Session;
    // No choice yet.
    CHECK(Session::grabbed(track("{A}", false, false), std::nullopt));
    CHECK_FALSE(Session::grabbed(track("{B}", true, false), std::nullopt));
    CHECK_FALSE(Session::grabbed(track("{C}", false, true), std::nullopt));
    // Ticked tracks only, muted ones included; never Sideman's own.
    const std::optional<std::vector<std::string>> choice{{"{B}", "{C}"}};
    CHECK_FALSE(Session::grabbed(track("{A}", false, false), choice));
    CHECK(Session::grabbed(track("{B}", true, false), choice));
    CHECK_FALSE(Session::grabbed(track("{C}", false, true), choice));
    // None ticked: nothing is read.
    CHECK_FALSE(Session::grabbed(track("{A}", false, false), std::vector<std::string>{}));
}

TEST_CASE("The tracks ticked for Grab are kept with the project", "[grab]")
{
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor first;
    CHECK_FALSE(savedChoice(first).has_value());
    const std::vector<std::string> ticked{"{0A1B2C3D-0000-0000-0000-000000000001}",
                                          "{0A1B2C3D-0000-0000-0000-000000000002}"};
    first.model().setGrabChoice(ticked);
    CHECK(savedChoice(first) == std::optional(ticked));

    juce::MemoryBlock state;
    first.getStateInformation(state);
    sideman::SidemanProcessor reopened;
    reopened.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(savedChoice(reopened) == std::optional(ticked));

    // None ticked is a choice too, and stays one.
    reopened.model().setGrabChoice({});
    CHECK(savedChoice(reopened) == std::optional(std::vector<std::string>{}));
}
