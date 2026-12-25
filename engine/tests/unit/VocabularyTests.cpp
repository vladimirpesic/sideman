// T1 tests of the vocabulary (task P5.1, plan §6.3, §6.8–§6.9): the embedded vocabulary is valid, descriptions are read
// by dimension with relation phrases first, captions give tags, and the recorded captions of the fixture songs and
// stems (fixtures/captions/, real outputs of the model's listening) are mapped.

#include "common/Json.h"
#include "prompts/Vocabulary.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_core/juce_core.h>

#include <algorithm>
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

bool covers(const Reading& reading, Dimension dimension)
{
    return reading.covered[static_cast<std::size_t>(dimension)];
}

std::vector<std::string> instrumentsOf(const Reading& reading)
{
    std::vector<std::string> names;
    for (const auto& mention : reading.instruments)
    {
        if (std::ranges::find(names, mention.instrument) == names.end())
            names.push_back(mention.instrument);
    }
    return names;
}

bool contains(const std::vector<std::string>& list, const std::string& value)
{
    return std::ranges::find(list, value) != list.end();
}

std::string spanned(const std::string& text, const TextSpan& span)
{
    return text.substr(span.begin, span.end - span.begin);
}

struct Recorded
{
    std::string name;
    std::string caption;
    std::string stem; // empty for a mix
};

std::vector<Recorded> recordedCaptions()
{
    std::vector<Recorded> captions;
    for (const auto& file : juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY)
                                .getChildFile("captions")
                                .findChildFiles(juce::File::findFiles, true, "*.json"))
    {
        const auto document = json::Document::parse(file.loadFileAsString().toStdString());
        REQUIRE(document.ok());
        captions.push_back({.name = file.getRelativePathFrom(juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY)).toStdString(),
                            .caption = document.value().root()["heard"]["caption"].asString().value_or(""),
                            .stem = document.value().root()["stem"].asString().value_or("")});
    }
    return captions;
}

// Each menu entry lights its own dimension's dot when added (plan §6.8) and names no other instrument.
void checkMenu(const std::string& instrument, const std::vector<std::string>& entries, Dimension dimension)
{
    for (const auto& entry : entries)
    {
        INFO(entry);
        const auto reading = vocabulary().read(entry, instrument);
        CHECK(covers(reading, dimension));
        CHECK(std::ranges::all_of(reading.instruments,
                                  [&](const InstrumentMention& mention) { return mention.instrument == instrument; }));
    }
}

void checkChipMenus(const std::string& instrument)
{
    INFO(instrument);
    const auto* chips = vocabulary().chips(instrument);
    REQUIRE(chips != nullptr);
    for (const auto* menu : {&chips->sound, &chips->playing, &chips->feel, &chips->style})
    {
        CHECK(menu->size() >= 8); // UX_SPEC §7.2: 8–16 phrases per menu
        CHECK(menu->size() <= 16);
    }
    CHECK(chips->ghostText.starts_with("Describe the "));
    checkMenu(instrument, chips->sound, Dimension::sound);
    checkMenu(instrument, chips->playing, Dimension::playing);
    checkMenu(instrument, chips->feel, Dimension::feel);
    checkMenu(instrument, chips->style, Dimension::style);
    // The ghost text's example covers all four dimensions (plan Appendix J.2).
    const auto example = vocabulary().read(chips->example, instrument);
    CHECK(covers(example, Dimension::sound));
    CHECK(covers(example, Dimension::playing));
    CHECK(covers(example, Dimension::feel));
    CHECK(covers(example, Dimension::style));
}
} // namespace

TEST_CASE("The built-in vocabulary is complete", "[vocabulary]")
{
    const auto& words = vocabulary();
    for (const auto* instrument :
         {"drums", "bass", "guitar", "keyboard", "strings", "synth", "brass", "woodwinds", "percussion", "fx"})
        checkChipMenus(instrument);
    CHECK(words.instrumentLabel("keyboard") == "Keys");
    // Menu phrases that need explaining carry the tooltips of UX_SPEC §7.2.
    CHECK(words.tooltip("ghost notes") == "Quiet in-between hits that add groove.");
    CHECK(words.tooltip("808 sub") == "The deep, booming electronic drums and bass of hip-hop and trap.");
    CHECK(words.tooltip("reverse swells") == "Sounds played backwards that swell into a hit.");
    CHECK_FALSE(words.tooltip("warm").has_value());
    CHECK(words.chips("vocals") == nullptr);
    CHECK_FALSE(words.opposites().empty());
    CHECK(Vocabulary::parse("{}").error().code == "invalid_vocabulary");
    CHECK(Vocabulary::parse("not json").error().code == "invalid_vocabulary");
}

TEST_CASE("A description is read by dimension, relation phrases first", "[vocabulary]")
{
    const std::string text = "Warm fingerstyle electric bass, locked to the kick, laid-back, 70s soul";
    const auto reading = vocabulary().read(text, "bass");
    CHECK(covers(reading, Dimension::sound));
    CHECK(covers(reading, Dimension::playing));
    CHECK(covers(reading, Dimension::feel));
    CHECK(covers(reading, Dimension::style));
    CHECK_FALSE(covers(reading, Dimension::shape));
    REQUIRE(reading.relations.size() == 1);
    CHECK(spanned(text, reading.relations[0].span) == "locked to the kick");
    CHECK(reading.relations[0].other == "drums");
    CHECK(instrumentsOf(reading) == std::vector<std::string>{"bass"}); // the kick belongs to the relation
    CHECK(reading.vocals.empty());
    CHECK(contains(reading.genres, "soul"));
    CHECK(contains(reading.families, "funk_soul_rnb"));
}

TEST_CASE("Other instruments and vocal words are found, but not inside relation phrases", "[vocabulary]")
{
    const std::string text = "funky bass with drums and piano, answering the vocal, female vocals";
    const auto reading = vocabulary().read(text, "bass");
    const auto instruments = instrumentsOf(reading);
    CHECK(contains(instruments, "bass"));
    CHECK(contains(instruments, "drums")); // "with drums" makes the drums a subject (rule G3)
    CHECK(contains(instruments, "keyboard"));
    REQUIRE(reading.relations.size() == 1);
    CHECK(spanned(text, reading.relations[0].span) == "answering the vocal");
    CHECK(reading.relations[0].other == "vocals");
    REQUIRE(reading.vocals.size() == 1);
    CHECK(spanned(text, reading.vocals[0]) == "vocals");
}

TEST_CASE("Instrument words inside a part's own terms are not mentions of other instruments", "[vocabulary]")
{
    const auto synth = vocabulary().read("warm analog pad, filter sweeps, evolving, synthwave", "synth");
    CHECK(instrumentsOf(synth) == std::vector<std::string>{"synth"});
    const auto drums = vocabulary().read("808 kit, half-time feel, sparse hits, trap", "drums");
    CHECK(instrumentsOf(drums) == std::vector<std::string>{"drums"});
    const auto pads = vocabulary().read("analog pad, sustained chords, dreamy, drum and bass", "synth");
    CHECK(instrumentsOf(pads) == std::vector<std::string>{"synth"}); // a genre's name mentions no instrument
    const auto bass = vocabulary().read("synth bass, driving", "bass");
    CHECK(instrumentsOf(bass) == std::vector<std::string>{"bass"});
    // For another part the same words are mentions: a synth bass in a guitar description (rule G3).
    const auto guitar = vocabulary().read("synth bass, driving", "guitar");
    CHECK(contains(instrumentsOf(guitar), "bass"));
    // A genre's word inside a longer term is that term's: an acoustic kit is no acoustic genre.
    CHECK(vocabulary().read("punchy acoustic kit", "drums").genres.empty());
    CHECK(vocabulary().read("steel-string acoustic, fingerpicked, acoustic folk", "guitar").genres
          == std::vector<std::string>{"acoustic", "folk"});
    // A beat as a moment in time is no drum beat.
    CHECK(instrumentsOf(vocabulary().read("ghost notes between the beats, ahead of the beat", "bass")).empty());
    CHECK(contains(instrumentsOf(vocabulary().read("a punchy beat under it", "bass")), "drums"));
    // A riff or a groove belongs to no instrument in particular.
    CHECK(instrumentsOf(vocabulary().read("smoky tenor saxophone, bluesy riff, groovy", "woodwinds"))
          == std::vector<std::string>{"woodwinds"});
    CHECK(covers(vocabulary().read("answering the vocal", "woodwinds"), Dimension::playing));
}

TEST_CASE("Terms for other instruments do not count for a part", "[vocabulary]")
{
    CHECK(covers(vocabulary().read("slap", "bass"), Dimension::playing));
    CHECK_FALSE(covers(vocabulary().read("slap", "strings"), Dimension::playing));
    CHECK(covers(vocabulary().read("pizzicato", "strings"), Dimension::playing));
    CHECK(covers(vocabulary().read("pizzicato"), Dimension::playing)); // any instrument: every term counts
}

TEST_CASE("Captions give genres, families, moods and energy", "[vocabulary]")
{
    const auto disco = vocabulary().read("An energetic, explosive 70s disco-funk groove with a nostalgic feel");
    CHECK(contains(disco.genres, "funk"));
    CHECK(contains(disco.families, "funk_soul_rnb"));
    CHECK(contains(disco.moods, "nostalgic"));
    CHECK(disco.energy == "high");
    const auto calm = vocabulary().read("a gentle, peaceful ambient piece");
    CHECK(calm.energy == "low");
    CHECK(contains(calm.families, "ambient_cinematic"));
    const auto words = wordsOf("Lo-Fi hi-hat 16ths, R&B, cajón!");
    REQUIRE(words.size() == 5);
    CHECK(words[0].text == "lo-fi");
    CHECK(words[3].text == "r&b");
    CHECK(words[4].text == "cajón");
}

TEST_CASE("A take's General MIDI program comes from its description", "[vocabulary]")
{
    CHECK(vocabulary().gmProgram("bass", "warm fingerstyle electric bass, laid-back") == 33);
    CHECK(vocabulary().gmProgram("bass", "growly synth bass, driving") == 38);
    CHECK(vocabulary().gmProgram("bass", "deep, round tone") == 33); // the instrument's default
    CHECK(vocabulary().gmProgram("keyboard", "warm electric piano, gentle comping") == 4);
    CHECK(vocabulary().gmProgram("guitar", "distorted power chords") == 30);
    CHECK_FALSE(vocabulary().gmProgram("drums", "tight acoustic kit").has_value());
}

namespace
{
struct CaptionCounts
{
    std::size_t tagged = 0;     // an instrument and a genre, mood or energy
    std::size_t stems = 0;      // captions of single instruments
    std::size_t stemsNamed = 0; // naming at least one instrument
    std::size_t drumStems = 0;
    std::size_t drumsHeard = 0;
};

CaptionCounts countCaptions(const std::vector<Recorded>& captions)
{
    CaptionCounts counts;
    for (const auto& recorded : captions)
    {
        const auto reading = vocabulary().read(recorded.caption);
        const auto heard = instrumentsOf(reading);
        const bool tagged = !heard.empty() && (!reading.genres.empty() || !reading.moods.empty() || reading.energy);
        UNSCOPED_INFO(recorded.name << (tagged ? "" : " (no tags)") << ": " << recorded.caption.substr(0, 90));
        counts.tagged += tagged ? 1U : 0U;
        if (recorded.stem.empty())
            continue;
        ++counts.stems;
        counts.stemsNamed += heard.empty() ? 0U : 1U;
        if (recorded.stem == "drums")
        {
            ++counts.drumStems;
            counts.drumsHeard += contains(heard, "drums") ? 1U : 0U;
        }
    }
    return counts;
}
} // namespace

TEST_CASE("The recorded captions are mapped", "[vocabulary]")
{
    const auto captions = recordedCaptions();
    REQUIRE(captions.size() >= 100); // plan P5.1
    const auto counts = countCaptions(captions);
    // Every caption names something to rank by.
    CHECK(counts.tagged * 100 >= captions.size() * 95);
    // A single instrument's caption names an instrument. Which one is the model's hearing: it hears most of the
    // fixtures' rendered melodic stems as synths or a digital piano (ADR-049), but their drums as drums.
    CHECK(counts.stems >= 80);
    CHECK(counts.stemsNamed * 100 >= counts.stems * 95);
    CHECK(counts.drumStems > 0);
    CHECK(counts.drumsHeard * 100 >= counts.drumStems * 80);
}
