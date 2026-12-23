#include "prompts/Vocabulary.h"

#include "common/Json.h"
#include "http/JsonSchema.h"
#include "prompts/EmbeddedTexts.h"

#include <algorithm>
#include <cctype>

namespace sideman::engine
{
namespace
{
bool isWordByte(char c)
{
    const auto byte = static_cast<unsigned char>(c);
    return std::isalnum(byte) != 0 || c == '&' || byte >= 0x80;
}

std::vector<std::string> wordTexts(std::string_view text)
{
    std::vector<std::string> words;
    for (auto& word : wordsOf(text))
        words.push_back(std::move(word.text));
    return words;
}

std::vector<std::string> strings(const json::Value& list)
{
    std::vector<std::string> result;
    result.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
        result.push_back(list.at(i).asString().value_or(""));
    return result;
}

Dimension dimensionOf(std::string_view name)
{
    if (name == "playing")
        return Dimension::playing;
    if (name == "feel")
        return Dimension::feel;
    if (name == "style")
        return Dimension::style;
    if (name == "shape")
        return Dimension::shape;
    return Dimension::sound;
}

bool appliesTo(const std::vector<std::string>& instruments, std::string_view instrument)
{
    return instrument.empty() || instruments.empty() || std::ranges::find(instruments, instrument) != instruments.end();
}

void addUnique(std::vector<std::string>& list, const std::string& value)
{
    if (std::ranges::find(list, value) == list.end())
        list.push_back(value);
}

bool overlaps(const TextSpan& span, const std::vector<RelationMatch>& relations)
{
    return std::ranges::any_of(relations, [&](const RelationMatch& relation)
                               { return span.begin < relation.span.end && relation.span.begin < span.end; });
}

bool contains(const TextSpan& outer, const TextSpan& inner)
{
    return outer.begin <= inner.begin && inner.end <= outer.end;
}

// A term inside a longer one ("warm" in "warm pad") is that term's word, not a term of its own.
void keepOutermostTerms(Reading& reading)
{
    std::vector<TermMatch> outermost;
    for (const auto& inner : reading.terms)
    {
        const auto length = inner.span.end - inner.span.begin;
        const bool inside = std::ranges::any_of(
            reading.terms, [&](const TermMatch& outer)
            { return contains(outer.span, inner.span) && (outer.span.end - outer.span.begin) > length; });
        if (!inside)
            outermost.push_back(inner);
    }
    reading.terms = std::move(outermost);
}

// An instrument word inside a term or a genre ("sweeps" in "filter sweeps" for a synth, "808" in "808 kit", "bass" in
// "drum and bass") is part of it, not a mention of that instrument; a term naming only that instrument keeps it.
void dropMentionsInside(Reading& reading,
                        const std::vector<std::pair<TextSpan, const std::vector<std::string>*>>& owners)
{
    std::erase_if(reading.instruments,
                  [&](const InstrumentMention& mention)
                  {
                      return std::ranges::any_of(owners,
                                                 [&](const auto& owner)
                                                 {
                                                     const auto& [span, instruments] = owner;
                                                     const bool namesIt = instruments->size() == 1
                                                                          && instruments->front() == mention.instrument;
                                                     return contains(span, mention.span) && !namesIt;
                                                 });
                  });
}
} // namespace

const std::vector<std::string> Vocabulary::noInstruments;

std::string_view toString(Dimension dimension) noexcept
{
    switch (dimension)
    {
    case Dimension::playing:
        return "playing";
    case Dimension::feel:
        return "feel";
    case Dimension::style:
        return "style";
    case Dimension::shape:
        return "shape";
    case Dimension::sound:
        break;
    }
    return "sound";
}

std::vector<Word> wordsOf(std::string_view text)
{
    std::vector<Word> words;
    std::size_t i = 0;
    while (i < text.size())
    {
        if (!isWordByte(text[i]))
        {
            ++i;
            continue;
        }
        const auto start = i;
        std::string word;
        while (i < text.size())
        {
            if (isWordByte(text[i]))
            {
                const auto byte = static_cast<unsigned char>(text[i]);
                word.push_back(byte < 0x80 ? static_cast<char>(std::tolower(byte)) : text[i]);
                ++i;
            }
            else if ((text[i] == '-' || text[i] == '\'') && i + 1 < text.size() && isWordByte(text[i + 1])
                     && !word.empty())
            {
                word.push_back(text[i]);
                ++i;
            }
            else
            {
                break;
            }
        }
        words.push_back({.text = std::move(word), .span = {.begin = start, .end = i}});
    }
    return words;
}

void Vocabulary::add(const std::string& text, Phrase phrase)
{
    phrase.words = wordTexts(text);
    if (phrase.words.empty())
        return;
    auto& list = byFirstWord[phrase.words.front()];
    list.push_back(std::move(phrase));
    std::ranges::stable_sort(list, [](const Phrase& a, const Phrase& b) { return a.words.size() > b.words.size(); });
}

Result<Vocabulary> Vocabulary::parse(std::string_view text)
{
    const auto invalid = [](const std::string& why)
    {
        return makeError("invalid_vocabulary", why);
    };
    const auto document = json::Document::parse(text);
    if (!document.ok())
        return invalid("vocabulary.json is not valid JSON");
    const auto schemaText = embeddedText("vocabulary.schema.json");
    if (!schemaText)
        return invalid("the vocabulary schema is not built into the engine");
    const auto schema = JsonSchema::compile(*schemaText);
    if (!schema.ok())
        return schema.error();
    const auto root = document.value().root();
    if (const auto problem = schema.value().validate(root))
        return invalid("vocabulary.json" + problem->path + " " + problem->problem);

    Vocabulary vocabulary;
    const auto instruments = root["instruments"];
    for (std::size_t i = 0; i < instruments.size(); ++i)
    {
        const auto id = instruments.at(i)["id"].asString().value_or("");
        vocabulary.instrumentLabels[id] = instruments.at(i)["label"].asString().value_or(id);
        for (const auto& word : strings(instruments.at(i)["words"]))
            vocabulary.add(word, Phrase::of(Phrase::Kind::instrument, id));
    }
    const auto terms = root["terms"];
    for (std::size_t i = 0; i < terms.size(); ++i)
    {
        const auto entry = terms.at(i);
        const auto phrase =
            Phrase::of(Phrase::Kind::term, entry["text"].asString().value_or(""),
                       dimensionOf(entry["dimension"].asString().value_or("")), strings(entry["instruments"]));
        vocabulary.add(phrase.value, phrase);
        for (const auto& synonym : strings(entry["synonyms"]))
            vocabulary.add(synonym, phrase);
    }
    const auto genres = root["genres"];
    for (std::size_t i = 0; i < genres.size(); ++i)
    {
        const auto genre = genres.at(i)["text"].asString().value_or("");
        vocabulary.genreFamilies[genre] = strings(genres.at(i)["families"]);
        vocabulary.add(genre, Phrase::of(Phrase::Kind::genre, genre));
        for (const auto& synonym : strings(genres.at(i)["synonyms"]))
            vocabulary.add(synonym, Phrase::of(Phrase::Kind::genre, genre));
    }
    const auto moods = root["moods"];
    for (std::size_t i = 0; i < moods.size(); ++i)
    {
        const auto mood = moods.at(i)["text"].asString().value_or("");
        vocabulary.add(mood, Phrase::of(Phrase::Kind::mood, mood));
        for (const auto& synonym : strings(moods.at(i)["synonyms"]))
            vocabulary.add(synonym, Phrase::of(Phrase::Kind::mood, mood));
    }
    const auto energy = root["energy"];
    for (std::size_t i = 0; i < energy.size(); ++i)
    {
        const auto level = energy.at(i)["level"].asString().value_or("medium");
        for (const auto& word : strings(energy.at(i)["words"]))
            vocabulary.add(word, Phrase::of(Phrase::Kind::energy, level));
    }
    for (const auto& word : strings(root["vocal_words"]))
        vocabulary.add(word, Phrase::of(Phrase::Kind::vocal, "vocals"));
    for (const auto& pattern : strings(root["relations"]))
    {
        auto words = wordTexts(pattern);
        // wordsOf drops the braces of "{other}"; the part named there is the word "other".
        std::ranges::replace(words, std::string("other"), std::string("{other}"));
        vocabulary.relationPatterns.push_back(std::move(words));
    }
    const auto opposites = root["opposites"];
    for (std::size_t i = 0; i < opposites.size(); ++i)
    {
        vocabulary.opposed.emplace_back(opposites.at(i).at(0).asString().value_or(""),
                                        opposites.at(i).at(1).asString().value_or(""));
    }
    const auto chips = root["chips"];
    for (std::size_t i = 0; i < chips.size(); ++i)
    {
        const auto entry = chips.at(i);
        vocabulary.chipMenus[entry["instrument"].asString().value_or("")] =
            Chips{.sound = strings(entry["sound"]),
                  .playing = strings(entry["playing"]),
                  .feel = strings(entry["feel"]),
                  .style = strings(entry["style"]),
                  .ghostText = entry["ghost_text"].asString().value_or(""),
                  .example = entry["example"].asString().value_or("")};
    }
    const auto tooltips = root["tooltips"];
    for (std::size_t i = 0; i < tooltips.size(); ++i)
    {
        vocabulary.tooltips[tooltips.at(i)["phrase"].asString().value_or("")] =
            tooltips.at(i)["tooltip"].asString().value_or("");
    }
    const auto programs = root["gm_programs"];
    for (std::size_t i = 0; i < programs.size(); ++i)
    {
        vocabulary.programs.push_back({.instrument = programs.at(i)["instrument"].asString().value_or(""),
                                       .keywords = strings(programs.at(i)["keywords"]),
                                       .program = static_cast<int>(programs.at(i)["program"].asInt64().value_or(0))});
    }
    const auto defaults = root["gm_defaults"];
    for (std::size_t i = 0; i < defaults.size(); ++i)
    {
        vocabulary.programDefaults[defaults.at(i)["instrument"].asString().value_or("")] =
            static_cast<int>(defaults.at(i)["program"].asInt64().value_or(0));
    }
    return vocabulary;
}

const Result<Vocabulary>& Vocabulary::embedded()
{
    static const Result<Vocabulary> vocabulary = []
    {
        const auto text = embeddedText("vocabulary.json");
        return text ? parse(*text) : Result<Vocabulary>(makeError("invalid_vocabulary", "vocabulary.json is missing"));
    }();
    return vocabulary;
}

bool Vocabulary::Phrase::matchesAt(const std::vector<Word>& text, std::size_t at) const
{
    return at + words.size() <= text.size()
           && std::equal(words.begin(), words.end(), text.begin() + static_cast<std::ptrdiff_t>(at),
                         [](const std::string& a, const Word& b) { return a == b.text; });
}

// Relation phrases first (plan §6.9): "locked to the kick" names another instrument without making it the subject.
// Returns which words belong to one.
std::vector<bool> Vocabulary::findRelations(const std::vector<Word>& words, Reading& reading) const
{
    std::vector<bool> taken(words.size(), false);
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        for (const auto& pattern : relationPatterns)
        {
            const auto fixed = pattern.size() - 1; // the words before "{other}"
            if (i + fixed >= words.size()
                || !std::equal(pattern.begin(), pattern.begin() + static_cast<std::ptrdiff_t>(fixed),
                               words.begin() + static_cast<std::ptrdiff_t>(i),
                               [](const std::string& a, const Word& b) { return a == b.text; }))
                continue;
            // The other part: an instrument or vocal word, possibly of several words.
            const auto found = byFirstWord.find(words[i + fixed].text);
            if (found == byFirstWord.end())
                continue;
            const auto other = std::ranges::find_if(found->second,
                                                    [&](const Phrase& phrase)
                                                    {
                                                        return (phrase.kind == Phrase::Kind::instrument
                                                                || phrase.kind == Phrase::Kind::vocal)
                                                               && phrase.matchesAt(words, i + fixed);
                                                    });
            if (other == found->second.end())
                continue;
            const auto last = i + fixed + other->words.size() - 1;
            reading.relations.push_back(
                {.span = {.begin = words[i].span.begin, .end = words[last].span.end}, .other = other->value});
            std::fill(taken.begin() + static_cast<std::ptrdiff_t>(i),
                      taken.begin() + static_cast<std::ptrdiff_t>(last + 1), true);
        }
    }
    return taken;
}

void Vocabulary::apply(const Phrase& phrase, const PhraseMatch& match, std::string_view instrument, Reading& reading,
                       Found& found)
{
    switch (phrase.kind)
    {
    case Phrase::Kind::term:
        if (!appliesTo(phrase.instruments, instrument))
            return;
        reading.terms.push_back({.term = phrase.value,
                                 .dimension = phrase.dimension,
                                 .span = match.span,
                                 .instrumentSpecific = !phrase.instruments.empty()});
        found.owners.emplace_back(match.span, &phrase.instruments);
        return;
    case Phrase::Kind::instrument:
        if (!match.inRelation)
            reading.instruments.push_back({.instrument = phrase.value, .span = match.span});
        return;
    case Phrase::Kind::genre:
        found.owners.emplace_back(match.span, &noInstruments);
        found.genres.emplace_back(match.span, &phrase.value);
        return;
    case Phrase::Kind::mood:
        addUnique(reading.moods, phrase.value);
        return;
    case Phrase::Kind::energy:
        if (!reading.energy || phrase.value == "high")
            reading.energy = phrase.value;
        return;
    case Phrase::Kind::vocal:
        if (!match.inRelation && !overlaps(match.span, reading.relations))
            reading.vocals.push_back(match.span);
        return;
    }
}

Reading Vocabulary::read(std::string_view text, std::string_view instrument) const
{
    Reading reading;
    const auto words = wordsOf(text);
    const auto taken = findRelations(words, reading);
    Found found;
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        const auto starting = byFirstWord.find(words[i].text);
        if (starting == byFirstWord.end())
            continue;
        for (const auto& phrase : starting->second)
        {
            if (!phrase.matchesAt(words, i))
                continue;
            const PhraseMatch match{
                .span = {.begin = words[i].span.begin, .end = words[i + phrase.words.size() - 1].span.end},
                .inRelation = taken[i]};
            apply(phrase, match, instrument, reading, found);
        }
    }
    keepOutermostTerms(reading);
    dropMentionsInside(reading, found.owners);
    // A genre inside a longer term ("acoustic" in "acoustic kit") is that term's word.
    for (const auto& [span, genre] : found.genres)
    {
        const auto length = span.end - span.begin;
        if (std::ranges::any_of(reading.terms, [&](const TermMatch& term)
                                { return contains(term.span, span) && term.span.end - term.span.begin > length; }))
            continue;
        addUnique(reading.genres, *genre);
        for (const auto& family : genreFamilies.at(*genre))
            addUnique(reading.families, family);
    }
    for (const auto& term : reading.terms)
        reading.covered[static_cast<std::size_t>(term.dimension)] = true;
    // A genre is a style; a relation phrase says how the part is played with another (plan §6.8).
    if (!reading.genres.empty())
        reading.covered[static_cast<std::size_t>(Dimension::style)] = true;
    if (!reading.relations.empty())
        reading.covered[static_cast<std::size_t>(Dimension::playing)] = true;
    return reading;
}

const Vocabulary::Chips* Vocabulary::chips(std::string_view instrument) const
{
    const auto found = chipMenus.find(instrument);
    return found == chipMenus.end() ? nullptr : &found->second;
}

std::optional<std::string> Vocabulary::tooltip(std::string_view phrase) const
{
    const auto found = tooltips.find(phrase);
    if (found == tooltips.end())
        return std::nullopt;
    return found->second;
}

std::string Vocabulary::instrumentLabel(std::string_view instrument) const
{
    const auto found = instrumentLabels.find(instrument);
    return found == instrumentLabels.end() ? std::string(instrument) : found->second;
}

std::optional<int> Vocabulary::gmProgram(std::string_view instrument, std::string_view caption) const
{
    const auto defaultProgram = programDefaults.find(instrument);
    if (defaultProgram == programDefaults.end())
        return std::nullopt; // drums, percussion, effects: no pitched notes
    const auto words = wordsOf(caption);
    std::string lowered;
    for (const auto& word : words)
        lowered += " " + word.text;
    lowered += " ";
    // The program whose keyword appears earliest and longest wins.
    std::optional<int> best;
    std::size_t bestPosition = std::string::npos;
    std::size_t bestLength = 0;
    for (const auto& entry : programs)
    {
        if (entry.instrument != instrument)
            continue;
        for (const auto& keyword : entry.keywords)
        {
            std::string phrase;
            for (const auto& word : wordTexts(keyword))
                phrase += " " + word;
            phrase += " ";
            const auto position = lowered.find(phrase);
            if (position == std::string::npos)
                continue;
            if (position < bestPosition || (position == bestPosition && phrase.size() > bestLength))
            {
                best = entry.program;
                bestPosition = position;
                bestLength = phrase.size();
            }
        }
    }
    return best.value_or(defaultProgram->second);
}
} // namespace sideman::engine
