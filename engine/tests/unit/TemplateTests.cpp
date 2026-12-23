// T1 tests of the template library (task P5.2, plan §6.3, Appendix C): engine/prompts/templates.json is valid against
// its schema and the engine's own checks, every slot can be filled with each of its chip's texts or left out, every
// chip text is a phrase of its category for the template's instrument, and no two templates give the same caption.

#include "prompts/EmbeddedTexts.h"
#include "prompts/Templates.h"
#include "prompts/Vocabulary.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
const TemplateLibrary& library()
{
    const auto& embedded = TemplateLibrary::embedded();
    INFO((embedded.ok() ? std::string() : embedded.error().message));
    REQUIRE(embedded.ok());
    return embedded.value();
}

const Vocabulary& vocabulary()
{
    const auto& embedded = Vocabulary::embedded();
    REQUIRE(embedded.ok());
    return embedded.value();
}

bool covers(const Reading& reading, Dimension dimension)
{
    return reading.covered[static_cast<std::size_t>(dimension)];
}

// Is `phrase` a phrase of the chip's category for `entry`'s instrument?
bool isOfCategory(const PromptTemplate& entry, const TemplateChip& chip, const std::string& phrase)
{
    const auto reading = vocabulary().read(phrase, entry.instrument);
    if (chip.id == "variant") // the instrument's own sound words ("fingerstyle electric bass", "808 kit")
    {
        return std::ranges::any_of(reading.terms, [](const TermMatch& term)
                                   { return term.dimension == Dimension::sound && term.instrumentSpecific; });
    }
    if (chip.id == "genre") // a genre of one of the template's families
    {
        return std::ranges::any_of(reading.families, [&](const std::string& family)
                                   { return std::ranges::find(entry.families, family) != entry.families.end(); });
    }
    if (chip.id == "style") // an era or production word, not only a genre
    {
        return std::ranges::any_of(reading.terms,
                                   [](const TermMatch& term) { return term.dimension == Dimension::style; });
    }
    if (chip.id == "energy")
        return reading.energy.has_value() && covers(reading, Dimension::feel);
    return covers(reading, chip.dimension);
}

// The captions a template can give: its default, each alternative in turn, all chips on, and each chip left out.
std::vector<std::string> captionsOf(const PromptTemplate& entry)
{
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
    auto allOn = defaultChipStates(entry);
    for (auto& [id, state] : allOn)
        state.active = true;
    captions.push_back(fillTemplate(entry, allOn));
    return captions;
}

void checkInstrumentCoverage(const std::string& instrument)
{
    INFO(instrument);
    const auto mine = library().forInstrument(instrument);
    CHECK(mine.size() >= 20);
    std::set<std::string> families;
    std::set<TemplateRole> roles;
    for (const auto* entry : mine)
    {
        families.insert(entry->families.begin(), entry->families.end());
        roles.insert(entry->role);
    }
    CHECK(families.size() >= 11); // of the 12 families (§6.3); some pairs do not exist in music
    CHECK(roles.size() >= 2);
}

void checkFillable(const PromptTemplate& entry)
{
    INFO(entry.id);
    CHECK(entry.title.size() <= 28);
    CHECK(entry.chips.size() >= 3);
    CHECK(entry.chips.size() <= 6);
    for (const auto& caption : captionsOf(entry))
    {
        INFO(caption);
        const bool whole = caption.find_first_of("{}") == std::string::npos && caption.find(", ,") == std::string::npos
                           && !caption.starts_with(",") && !caption.ends_with(",");
        CHECK(whole);
        CHECK(caption.size() <= 400); // the editor's limit (§6.7)
    }
}

void checkChip(const PromptTemplate& entry, const TemplateChip& chip)
{
    INFO(entry.id << " " << chip.id);
    CHECK(isOfCategory(entry, chip, chip.text));
    CHECK_FALSE(chip.alternatives.empty());
    for (const auto& alternative : chip.alternatives)
    {
        INFO(alternative);
        CHECK(isOfCategory(entry, chip, alternative));
    }
}

// Every caption a template can give names only its own instrument and no vocals; as it comes, it covers all four
// dimensions (§6.3).
void checkReading(const PromptTemplate& entry)
{
    INFO(entry.id);
    for (const auto& caption : captionsOf(entry))
    {
        INFO(caption);
        const auto reading = vocabulary().read(caption, entry.instrument);
        CHECK(std::ranges::all_of(reading.instruments, [&](const InstrumentMention& mention)
                                  { return mention.instrument == entry.instrument; }));
        CHECK(reading.vocals.empty());
    }
    const auto reading = vocabulary().read(fillTemplate(entry), entry.instrument);
    CHECK(covers(reading, Dimension::sound));
    CHECK(covers(reading, Dimension::playing));
    CHECK(covers(reading, Dimension::feel));
    CHECK(covers(reading, Dimension::style));
}

std::string replaced(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
    return text;
}
} // namespace

TEST_CASE("The built-in template library covers every instrument and family", "[templates]")
{
    const auto& templates = library().all();
    CHECK(templates.size() >= 250); // plan §6.3: 250–350 templates
    CHECK(templates.size() <= 350);
    for (const auto* instrument :
         {"drums", "bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds", "percussion", "fx"})
        checkInstrumentCoverage(instrument);
    const auto* locked = library().find("bass.pop.locked_pop_groove");
    REQUIRE(locked != nullptr);
    CHECK(locked->instrument == "bass");
    CHECK(library().find("no.such.template") == nullptr);
}

TEST_CASE("Every slot can be filled with each of its chip's texts or left out", "[templates]")
{
    for (const auto& entry : library().all())
        checkFillable(entry);
}

TEST_CASE("Chip texts and alternatives are phrases of their category", "[templates]")
{
    for (const auto& entry : library().all())
    {
        for (const auto& chip : entry.chips)
            checkChip(entry, chip);
    }
}

TEST_CASE("Each template reads as a full description of its own instrument", "[templates]")
{
    std::set<std::string> defaults;
    for (const auto& entry : library().all())
    {
        INFO(entry.id);
        CHECK(defaults.insert(fillTemplate(entry)).second); // no two templates give the same caption
        checkReading(entry);
    }
}

TEST_CASE("A template fills its slots from chip states", "[templates]")
{
    const auto* entry = library().find("bass.pop.locked_pop_groove");
    REQUIRE(entry != nullptr);
    CHECK(fillTemplate(*entry) == "fingerstyle electric bass, locked to the kick, steady eighths, pop, warm");
    auto states = defaultChipStates(*entry);
    states["variant"].text = "synth bass";
    states["tone"].active = false;
    CHECK(fillTemplate(*entry, states) == "synth bass, locked to the kick, steady eighths, pop");
    const auto* chip = entry->chip("genre");
    REQUIRE(chip != nullptr);
    CHECK(chip->label == "Genre");
    CHECK(chip->dimension == Dimension::style);
    CHECK(entry->chip("energy") == nullptr);
}

TEST_CASE("A template library that breaks the rules is refused", "[templates]")
{
    const auto text = embeddedText("templates.json").value_or("");
    REQUIRE_FALSE(text.empty());
    const auto refused = [](const std::string& json)
    {
        const auto parsed = TemplateLibrary::parse(json);
        return !parsed.ok() && parsed.error().code == "invalid_templates";
    };
    CHECK(refused("not json"));
    CHECK(refused(R"({"format":1,"templates":[]})")); // fewer than 250 templates
    // Two templates with one id.
    CHECK(refused(replaced(text, R"("id": "drums.pop.half_time_pop_groove")", R"("id": "drums.pop.modern_pop_beat")")));
    // A slot without its chip.
    CHECK(refused(replaced(text, R"("caption": "{variant}, half-time feel,)",
                           R"("caption": "{variant}, {energy}, half-time feel,)")));
    // A chip tagged with another dimension than its category's.
    CHECK(refused(replaced(text, R"({"id": "variant", "label": "Instrument", "dimension": "sound")",
                           R"({"id": "variant", "label": "Instrument", "dimension": "feel")")));
    // An alternative equal to the chip's text.
    CHECK(refused(replaced(text, R"("text": "tight acoustic kit", "alternatives": ["punchy drum machine")",
                           R"("text": "tight acoustic kit", "alternatives": ["tight acoustic kit")")));
    // A malformed slot.
    CHECK(refused(replaced(text, R"("caption": "{variant}, {playing}, {feel}, {genre}, {style}")",
                           R"("caption": "{variant}, {playing, {feel}, {genre}, {style}")")));
    CHECK(TemplateLibrary::parse(text).ok());
}
