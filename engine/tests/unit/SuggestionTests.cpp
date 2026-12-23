// T1 tests of ranking and filling (task P5.3, plan §6.3 layer 2): templates are ranked for a song by family, mood and
// energy, complementarity and tempo, deterministically; chips take the song's genre and feel; tags come from captions.

#include "prompts/Suggestions.h"
#include "prompts/Templates.h"
#include "prompts/Vocabulary.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
const Vocabulary& vocabulary()
{
    const auto& embedded = Vocabulary::embedded();
    REQUIRE(embedded.ok());
    return embedded.value();
}

const TemplateLibrary& library()
{
    const auto& embedded = TemplateLibrary::embedded();
    REQUIRE(embedded.ok());
    return embedded.value();
}

SongTags heard(const std::string& caption)
{
    return tagsOf(vocabulary().read(caption));
}

SuggestRequest requestFor(const std::string& instrument, std::optional<SongTags> song, double hostBpm, int count = 6)
{
    return {
        .instrument = instrument, .song = std::move(song), .hostBpm = hostBpm, .timeSignature = "4/4", .count = count};
}

double scoreOf(const std::vector<Suggestion>& ranked, const std::string& id)
{
    const auto found =
        std::ranges::find_if(ranked, [&](const Suggestion& suggestion) { return suggestion.entry->id == id; });
    REQUIRE(found != ranked.end());
    return found->score;
}

std::vector<std::string> idsOf(const std::vector<Suggestion>& suggestions)
{
    std::vector<std::string> ids;
    ids.reserve(suggestions.size());
    for (const auto& suggestion : suggestions)
        ids.push_back(suggestion.entry->id);
    return ids;
}
} // namespace

TEST_CASE("Tags are what a caption says about genre, mood, energy and instruments", "[suggestions]")
{
    const auto tags = heard("An energetic funk track with tight drums, a warm electric piano and a groovy feel");
    CHECK(tags.genres == std::vector<std::string>{"funk"});
    CHECK(tags.families == std::vector<std::string>{"funk_soul_rnb"});
    CHECK(tags.moods == std::vector<std::string>{"energetic", "groovy"});
    CHECK(tags.energy == "high");
    CHECK(tags.instrumentsHeard == std::vector<std::string>{"drums", "keyboard"});
    const auto parsed = parseTags(tagsJson(tags));
    REQUIRE(parsed.has_value());
    CHECK(parsed.value_or(SongTags{}).instrumentsHeard == tags.instrumentsHeard);
    CHECK(parsed.value_or(SongTags{}).energy == "high");
    CHECK(tagsJson(SongTags{}) == R"({"genres":[],"families":[],"moods":[],"energy":null,"instruments_heard":[]})");
    CHECK_FALSE(parseTags("[]").has_value());
}

TEST_CASE("A funk song with drums and keys ranks a bass groove locked to the kick first", "[suggestions]")
{
    const auto request =
        requestFor("bass", heard("An energetic funk track with tight drums and a warm electric piano"), 104, 5);
    const auto ranked = suggest(library(), vocabulary(), request);
    REQUIRE(ranked.size() == 5);
    CHECK(ranked.front().entry->id == "bass.funk_soul_rnb.locked_funk_groove");
    CHECK(ranked.front().caption.find("locked to the kick") != std::string::npos);
    // The song's family comes first.
    for (std::size_t i = 0; i < 3; ++i)
        CHECK(ranked[i].entry->families.front() == "funk_soul_rnb");
    for (std::size_t i = 1; i < ranked.size(); ++i)
        CHECK(ranked[i - 1].score >= ranked[i].score);
}

TEST_CASE("Ranking prefers roles the song lacks and tempos that suit the part", "[suggestions]")
{
    // A rock song without drums wants a beat; with drums already playing, a part that adds to them gains on it.
    const auto beatOverFills = [](const std::vector<Suggestion>& ranked)
    {
        return scoreOf(ranked, "drums.rock.straight_rock_beat") - scoreOf(ranked, "drums.pop.pop_drums_with_builds");
    };
    const auto withoutDrums =
        suggest(library(), vocabulary(), requestFor("drums", heard("energetic rock with distorted guitars"), 120, 50));
    const auto withDrums =
        suggest(library(), vocabulary(),
                requestFor("drums", heard("energetic rock with drums and distorted guitars"), 120, 50));
    CHECK(beatOverFills(withoutDrums) - beatOverFills(withDrums) > 0.99);
    CHECK(std::ranges::find(withoutDrums.front().entry->families, "rock")
          != withoutDrums.front().entry->families.end());
    // A drum part for a trap song at 140 BPM: the half-time trap beat, not the 80–100 BPM boom bap beat.
    const auto trap = suggest(library(), vocabulary(), requestFor("drums", heard("dark trap with an 808 bass"), 140));
    REQUIRE_FALSE(trap.empty());
    CHECK(trap.front().entry->id == "drums.hiphop_trap.trap_hi_hat_rolls");
    const auto boomBap = std::ranges::find_if(trap, [](const Suggestion& suggestion)
                                              { return suggestion.entry->id == "drums.hiphop_trap.boom_bap_beat"; });
    REQUIRE(boomBap != trap.end());
    CHECK(boomBap->score < trap.front().score - 2.0);
}

TEST_CASE("Chips take the song's genre and feel", "[suggestions]")
{
    const auto ranked =
        suggest(library(), vocabulary(), requestFor("drums", heard("smooth laid-back r&b with soft keys"), 92, 50));
    const auto neoSoul = std::ranges::find_if(ranked, [](const Suggestion& suggestion)
                                              { return suggestion.entry->id == "drums.funk_soul_rnb.neo_soul_swing"; });
    REQUIRE(neoSoul != ranked.end());
    CHECK(neoSoul->chips.at("genre").text == "r&b");
    CHECK(neoSoul->chips.at("feel").text == "laid-back");
    CHECK(neoSoul->caption.find("r&b") != std::string::npos);
}

TEST_CASE("Suggestions are deterministic and quick", "[suggestions]")
{
    for (const auto* instrument :
         {"drums", "bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds", "percussion", "fx"})
    {
        INFO(instrument);
        const auto request =
            requestFor(instrument, heard("dreamy indie rock with jangly guitars and drums, nostalgic"), 118);
        const auto& templates = library(); // read once, before the clock starts
        const auto& words = vocabulary();
        const auto started = std::chrono::steady_clock::now();
        const auto first = suggest(templates, words, request);
        const auto elapsed = std::chrono::steady_clock::now() - started;
        CHECK(elapsed < std::chrono::milliseconds(50)); // plan §10.4
        CHECK(first.size() == 6);
        CHECK(idsOf(first) == idsOf(suggest(library(), vocabulary(), request)));
        // Without an analysis: the instrument's templates in the library's order, those for other tempos last.
        const auto alone = suggest(library(), vocabulary(), requestFor(instrument, std::nullopt, 118, 50));
        CHECK(alone.size() == library().forInstrument(instrument).size());
        CHECK(alone.front().entry == library().forInstrument(instrument).front());
    }
}
