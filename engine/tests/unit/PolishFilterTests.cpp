// T1 tests of Polish filtered to the part (ADR-052): the format pass's input is framed as one part, and the phrases of
// a rewrite that name other instruments or vocals are dropped, through the vocabulary of the description check.

#include "prompts/PolishFilter.h"
#include "prompts/Vocabulary.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace sideman::engine;

namespace
{
const Vocabulary& vocabulary()
{
    const auto& embedded = Vocabulary::embedded();
    REQUIRE(embedded.ok());
    return embedded.value();
}

// The rewrite of "funky bass" quoted in ADR-052, as the arranger wrote it.
constexpr std::string_view wholeSong =
    "An energetic and virtuosic funk-rock instrumental. The track is driven by a tight, groovy rhythm section "
    "featuring "
    "a punchy slap bass and a crisp acoustic drum kit. A clean-toned electric guitar takes center stage, playing "
    "syncopated riffs, with soulful female vocals";
} // namespace

TEST_CASE("A whole-song rewrite keeps only the phrases about the part", "[polish]")
{
    const auto bass = keepPart(vocabulary(), wholeSong, "bass");
    CHECK(bass
          == "An energetic, virtuosic funk-rock instrumental, the track is driven by a tight, groovy rhythm "
             "section featuring a punchy slap bass, playing syncopated riffs");
    const auto guitar = keepPart(vocabulary(), wholeSong, "guitar");
    CHECK(guitar.find("clean-toned electric guitar takes center stage") != std::string::npos);
    CHECK(guitar.find("bass") == std::string::npos);
    CHECK(guitar.find("drum") == std::string::npos);
    CHECK(guitar.find("vocals") == std::string::npos);
}

TEST_CASE("Relations to other parts stay; a rewrite only about others leaves nothing", "[polish]")
{
    CHECK(keepPart(vocabulary(), "warm fingerstyle bass, locked to the kick, laid-back", "bass")
          == "warm fingerstyle bass, locked to the kick, laid-back");
    CHECK(keepPart(vocabulary(), "Soulful female vocals and a lush string section.", "bass").empty());
    CHECK(keepPart(vocabulary(), "", "bass").empty());
}

TEST_CASE("The format pass's input frames the description as one part", "[polish]")
{
    CHECK(framePolishInput("  funky bass ", "Bass") == "Bass part only, no other instruments: funky bass");
}
