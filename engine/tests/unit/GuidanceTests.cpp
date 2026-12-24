// T1 tests of the description check and the guide (task P5.5, plan §6.8–§6.9): each rule G1–G8 on examples, relation
// phrases exempt, spans in characters, the labelled corpus engine/tests/data/prompts/check_corpus.json (expected hints
// and coverage), zero hints on every template and guide example, the guide's content, and the 20 ms budget.

#include "common/Json.h"
#include "http/Schemas.h"
#include "prompts/Guidance.h"
#include "prompts/Templates.h"
#include "prompts/Vocabulary.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>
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

const Guidance& guidance()
{
    const auto& embedded = Guidance::embedded();
    INFO((embedded.ok() ? std::string() : embedded.error().message));
    REQUIRE(embedded.ok());
    return embedded.value();
}

DescriptionCheck checked(const std::string& instrument, const std::string& caption, double bpm = 110.0)
{
    return guidance().check(vocabulary(), {.instrument = instrument, .caption = caption, .hostBpm = bpm});
}

std::vector<std::string> rulesOf(const DescriptionCheck& result)
{
    std::vector<std::string> rules;
    rules.reserve(result.hints.size());
    for (const auto& made : result.hints)
        rules.push_back(made.rule);
    return rules;
}

std::string describe(const DescriptionCheck& result)
{
    std::string text;
    for (const auto& made : result.hints)
        text += made.id + ": " + made.message + "\n";
    return text;
}

void checkGuideSchema(const std::string& instrument)
{
    INFO(instrument);
    const auto schema = embeddedSchema("prompts-guide-result.json");
    REQUIRE(schema.ok());
    const auto guide = json::Document::parse(guidance().guideJson(vocabulary(), instrument));
    REQUIRE(guide.ok());
    CHECK_FALSE(schema.value()->validate(guide.value().root()).has_value());
}

using Menus = std::array<std::pair<Dimension, const std::vector<std::string>*>, 4>;

// The dimension of the first menu that lists `phrase`, else `fallback`.
Dimension firstMenuOf(const Menus& menus, const std::string& phrase, Dimension fallback)
{
    for (const auto& [dimension, list] : menus)
    {
        if (std::ranges::find(*list, phrase) != list->end())
            return dimension;
    }
    return fallback;
}

// Each menu phrase of `instrument`, checked alone, is one chip of its menu's dimension: of the first menu that lists it
// (brass has "punchy" for its sound and its feel).
void checkMenuChips(const std::string& instrument)
{
    const auto* chips = vocabulary().chips(instrument);
    REQUIRE(chips != nullptr);
    const Menus menus{std::pair{Dimension::sound, &chips->sound}, std::pair{Dimension::playing, &chips->playing},
                      std::pair{Dimension::feel, &chips->feel}, std::pair{Dimension::style, &chips->style}};
    for (const auto& [dimension, phrases] : menus)
    {
        for (const auto& phrase : *phrases)
        {
            INFO(instrument << ": " << phrase);
            const auto result = checked(instrument, phrase);
            REQUIRE(result.chips.size() == 1);
            CHECK(result.chips[0].dimension == firstMenuOf(menus, phrase, dimension));
        }
    }
}

// Every caption a template can give, at a tempo it is made for.
void checkTemplate(const PromptTemplate& entry)
{
    const double bpm = entry.bpmRange ? (entry.bpmRange->first + entry.bpmRange->second) / 2.0 : 110.0;
    std::vector<std::string> captions{fillTemplate(entry)};
    for (const auto& chip : entry.chips)
    {
        for (const auto& alternative : chip.alternatives)
        {
            auto states = defaultChipStates(entry);
            states[chip.id] = ChipState{.active = true, .text = alternative};
            captions.push_back(fillTemplate(entry, states));
        }
        auto without = defaultChipStates(entry);
        without[chip.id].active = false;
        captions.push_back(fillTemplate(entry, without));
    }
    for (const auto& caption : captions)
    {
        const auto result = checked(entry.instrument, caption, bpm);
        INFO(entry.id << ": " << caption << "\n" << describe(result));
        CHECK(result.hints.empty());
    }
}
} // namespace

TEST_CASE("Every template and guide example passes the check without a hint", "[guidance]")
{
    const auto& library = TemplateLibrary::embedded();
    REQUIRE(library.ok());
    for (const auto& entry : library.value().all())
        checkTemplate(entry);
    for (const auto* instrument :
         {"drums", "bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds", "percussion", "fx"})
    {
        const auto guide = json::Document::parse(guidance().guideJson(vocabulary(), instrument));
        REQUIRE(guide.ok());
        const auto examples = guide.value().root()["examples"];
        for (std::size_t i = 0; i < examples.size(); ++i)
        {
            const auto specific = examples.at(i)["specific"].asString().value_or("");
            const auto result = checked(instrument, specific);
            INFO(instrument << ": " << specific << "\n" << describe(result));
            CHECK(result.hints.empty());
        }
        const auto* chips = vocabulary().chips(instrument);
        REQUIRE(chips != nullptr);
        CHECK(checked(instrument, chips->example).hints.empty()); // the ghost text's example
    }
}

TEST_CASE("Each rule finds what it is about", "[guidance]")
{
    // G1: tempo, key and time signature, each once.
    CHECK(rulesOf(checked("bass", "warm fingerstyle bass, 120 bpm, in D minor, 3/4, laid-back, soul"))
          == std::vector<std::string>{"G1", "G1", "G1"});
    // G2: vocal words, but not inside a relation phrase.
    CHECK(rulesOf(checked("guitar", "clean electric guitar, strummed, under the vocals, indie")).empty());
    CHECK(rulesOf(checked("guitar", "clean electric guitar, strummed, female vocals, indie"))
          == std::vector<std::string>{"G2"});
    // G3: another instrument, unless tied to the part by a relation phrase.
    CHECK(rulesOf(checked("bass", "warm fingerstyle bass, locked to the kick, laid-back, soul")).empty());
    CHECK(rulesOf(checked("bass", "warm fingerstyle bass with drums and piano, laid-back, soul"))
          == std::vector<std::string>{"G3", "G3"});
    // G4: opposites, unless the text describes a change.
    CHECK(rulesOf(checked("synth", "dark analog pad, bright pluck, evolving, synthwave"))
          == std::vector<std::string>{"G4"});
    CHECK(rulesOf(checked("drums", "acoustic kit, starts sparse, gets busy, driving, rock")).empty());
    // G5: a feel word against the tempo.
    CHECK(rulesOf(checked("drums", "acoustic kit, backbeat, slow, rock", 150)) == std::vector<std::string>{"G5"});
    CHECK(rulesOf(checked("drums", "acoustic kit, backbeat, slow, rock", 90)).empty());
    CHECK(rulesOf(checked("drums", "acoustic kit, backbeat, fast, rock", 70)) == std::vector<std::string>{"G5"});
    // G6: one dimension only; G7: too long; G8: a negation.
    CHECK(rulesOf(checked("bass", "warm")) == std::vector<std::string>{"G6"});
    CHECK(rulesOf(checked("bass", "warm, round, punchy, fat, deep, gritty, crisp, airy, lush, dark, smooth, mellow, "
                                  "fingerstyle electric bass, walking, laid-back, soul"))
          == std::vector<std::string>{"G7"});
    CHECK(rulesOf(checked("bass", "warm fingerstyle electric bass, walking, no reverb, laid-back, soul"))
          == std::vector<std::string>{"G8"});
    // An empty description has no hints: the editor shows its ghost text.
    CHECK(checked("bass", "   ").hints.empty());
}

TEST_CASE("Hints carry their message, span in characters, level and fixes", "[guidance]")
{
    // A description for the bass that is all about the piano reads like a keys part.
    const auto piano = checked("bass", "gentle piano, block chords, jazz");
    REQUIRE(piano.hints.size() == 1);
    CHECK(piano.hints[0].id == "hint.g3Switch");
    CHECK(piano.hints[0].message == "This reads like a keys part. Switch to Keys?");
    REQUIRE(piano.hints[0].fixes.size() == 1);
    CHECK(piano.hints[0].fixes[0].kind == "switch_instrument");
    CHECK(piano.hints[0].fixes[0].text == "Switch to Keys");
    CHECK(piano.hints[0].fixes[0].instrument == "keyboard");

    const auto drums = checked("bass", "cajón-style fingerstyle bass with drums, soul, laid-back");
    REQUIRE(drums.hints.size() == 1);
    CHECK(drums.hints[0].message
          == "This mentions drums. Sideman plays one bass part; to play along with it, try “locked to the drums”.");
    CHECK(drums.hints[0].span.begin == 34); // "cajón" is five characters and six bytes
    CHECK(drums.hints[0].span.end == 39);
    CHECK(drums.hints[0].fixes[0].replacement == "locked to the drums");

    const auto opposite = checked("synth", "dark analog pad, bright pluck, evolving, synthwave");
    REQUIRE(opposite.hints.size() == 1);
    CHECK(opposite.hints[0].message
          == "“dark” and “bright” pull in opposite directions. Keep one, or describe a change: “starts dark, gets "
             "bright”.");
    REQUIRE(opposite.hints[0].fixes.size() == 2);
    CHECK(opposite.hints[0].fixes[0].text == "Keep “dark”");
    CHECK(opposite.hints[0].fixes[0].span.value_or(CharacterSpan{}).begin == 17); // removes "bright"

    const auto slow = checked("drums", "acoustic kit, backbeat, slow, rock", 150);
    REQUIRE(slow.hints.size() == 1);
    CHECK(slow.hints[0].severity == "tip");
    CHECK(slow.hints[0].message
          == "Your project runs at 150 BPM. For a relaxed feel, try “half-time feel” instead of “slow”.");

    const auto thin = checked("bass", "warm");
    REQUIRE(thin.hints.size() == 1);
    CHECK(
        thin.hints[0].message
        == "Add how it should sound or be played, e.g. “warm fingerstyle electric bass, locked to the kick, laid-back, "
           "70s soul”.");
    CHECK(thin.hints[0].fixes[0].dimension == "playing");
    CHECK(thin.coverage == std::array<bool, 4>{true, false, false, false});

    // Warnings come before tips.
    const auto mixed = checked("bass", "warm, female vocals");
    REQUIRE(mixed.hints.size() == 2);
    CHECK(mixed.hints[0].rule == "G2");
    CHECK(mixed.hints[1].rule == "G6");
}

TEST_CASE("The check's JSON and the guide follow their schemas", "[guidance]")
{
    const auto checkSchema = embeddedSchema("prompts-check-result.json");
    REQUIRE(checkSchema.ok());
    const auto result = json::Document::parse(checkJson(checked("synth", "dark analog pad, bright pluck, 120 bpm")));
    REQUIRE(result.ok());
    CHECK_FALSE(checkSchema.value()->validate(result.value().root()).has_value());
    for (const auto* instrument :
         {"drums", "bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds", "percussion", "fx"})
        checkGuideSchema(instrument);
    const auto bass = json::Document::parse(guidance().guideJson(vocabulary(), "bass"));
    REQUIRE(bass.ok());
    CHECK(bass.value().root()["dimensions"].at(1)["examples"].at(0).asString() == "locked to the kick");
    CHECK(bass.value().root()["dimensions"].at(1)["menu"].at(0)["tooltip"].asString()
          == "Bass notes land together with the kick drum.");
    CHECK(bass.value().root()["examples"].at(1)["vague"].asString() == "funky bass");
    CHECK(Guidance::parse("{}").error().code == "invalid_guidance");
}

TEST_CASE("The check lists the description's chips with their dimension and span", "[guidance]")
{
    const auto bass = checked("bass", "synth bass, root notes with octave jumps, driving, 80s synth-pop");
    REQUIRE(bass.chips.size() == 4);
    CHECK(bass.chips[0].phrase == "synth bass");
    CHECK(bass.chips[0].dimension == Dimension::sound);
    CHECK(bass.chips[0].span.begin == 0);
    CHECK(bass.chips[0].span.end == 10);
    CHECK(bass.chips[1].phrase == "root notes with octave jumps");
    CHECK(bass.chips[1].dimension == Dimension::playing);
    CHECK(bass.chips[2].dimension == Dimension::feel);
    CHECK(bass.chips[3].dimension == Dimension::style);
    CHECK(bass.chips[3].span.end == 64);

    // Spans count characters; free text of more than five words and words Sideman does not know stay plain text.
    const auto percussion = checked("percussion", "cajón,  groovy , something I would like to hear here, zzzz, ");
    REQUIRE(percussion.chips.size() == 2);
    CHECK(percussion.chips[0].phrase == "cajón");
    CHECK(percussion.chips[0].span.begin == 0);
    CHECK(percussion.chips[0].span.end == 5);
    CHECK(percussion.chips[1].phrase == "groovy");
    CHECK(percussion.chips[1].span.begin == 8);
    CHECK(percussion.chips[1].span.end == 14);
    CHECK(checked("bass", "   ").chips.empty());
}

TEST_CASE("Every menu phrase is a chip of its menu's dimension", "[guidance]")
{
    for (const auto* instrument :
         {"drums", "bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds", "percussion", "fx"})
        checkMenuChips(instrument);
}

TEST_CASE("A check takes well under 20 ms", "[guidance]")
{
    const auto& words = vocabulary();
    const auto& rules = guidance();
    const std::string longest(400, 'a');
    for (const auto& caption : {std::string("warm fingerstyle electric bass, locked to the kick, laid-back, 70s soul"),
                                std::string("dark analog pad with drums and piano, 120 bpm, female vocals, no reverb, "
                                            "slow, bright, busy, sparse, in D minor, 3/4, walking, round, punchy"),
                                longest})
    {
        const auto started = std::chrono::steady_clock::now();
        static_cast<void>(rules.check(words, {.instrument = "bass", .caption = caption, .hostBpm = 150.0}));
        CHECK(std::chrono::steady_clock::now() - started < std::chrono::milliseconds(20)); // plan §10.4
    }
}

TEST_CASE("The labelled corpus gets exactly its expected hints and coverage", "[guidance]")
{
    const auto file = juce::File(SIDEMAN_TEST_DATA_DIRECTORY).getChildFile("prompts/check_corpus.json");
    const auto corpus = json::Document::parse(file.loadFileAsString().toStdString());
    REQUIRE(corpus.ok());
    const auto descriptions = corpus.value().root()["descriptions"];
    REQUIRE(descriptions.size() >= 200); // plan P5.5
    std::size_t exemptions = 0;
    for (std::size_t i = 0; i < descriptions.size(); ++i)
    {
        const auto entry = descriptions.at(i);
        const auto instrument = entry["instrument"].asString().value_or("");
        const auto caption = entry["caption"].asString().value_or("");
        const auto result = checked(instrument, caption, entry["host_bpm"].asNumber().value_or(110.0));
        INFO(instrument << ": " << caption << "\n" << describe(result));
        const auto rules = entry["expected"]["rules"];
        std::vector<std::string> expected;
        expected.reserve(rules.size());
        for (std::size_t r = 0; r < rules.size(); ++r)
            expected.push_back(rules.at(r).asString().value_or(""));
        CHECK(rulesOf(result) == expected);
        const auto coverage = entry["expected"]["coverage"];
        CHECK(result.coverage
              == std::array<bool, 4>{
                  coverage["sound"].asBool().value_or(false), coverage["playing"].asBool().value_or(false),
                  coverage["feel"].asBool().value_or(false), coverage["style"].asBool().value_or(false)});
        if (entry["note"].asString().value_or("").starts_with("relation phrase"))
            ++exemptions;
    }
    CHECK(exemptions >= 10); // relation phrases exempt from G2 and G3
}
