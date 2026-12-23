#include "prompts/Suggestions.h"

#include "common/Json.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>

namespace sideman::engine
{
namespace
{
// Ranking weights (plan §6.3 layer 2, ADR-051).
constexpr double familyMatch = 3.0;
constexpr double genreMatch = 0.5; // the template offers one of the song's own genres
constexpr double sameEnergy = 1.0;
constexpr double nearEnergy = 0.25;      // one level apart
constexpr double oppositeEnergy = -1.0;  // calm against energetic
constexpr double moodMatch = 0.5;        // per shared mood, at most two
constexpr double relationHeard = 1.0;    // "locked to the kick" over a song with drums
constexpr double relationMissing = -0.5; // "doubling the guitar" over a song without a guitar
constexpr double roleFits = 0.5;
constexpr double tempoInside = 0.0; // a tempo that suits the part is no reason to prefer it over parts for any tempo
constexpr double tempoOutside = -2.0;
constexpr double metreOutside = -1.0;

bool contains(const std::vector<std::string>& list, std::string_view value)
{
    return std::ranges::find(list, value) != list.end();
}

bool shareAny(const std::vector<std::string>& a, const std::vector<std::string>& b)
{
    return std::ranges::any_of(a, [&](const std::string& value) { return contains(b, value); });
}

void addUnique(std::vector<std::string>& list, const std::string& value)
{
    if (!contains(list, value))
        list.push_back(value);
}

int energyLevel(std::string_view energy)
{
    if (energy == "low")
        return 0;
    if (energy == "high")
        return 2;
    return 1;
}

// The metre class of plan §6.7 ("2", "3", "4" or "6") of a time signature such as "6/8".
std::string metreClass(std::string_view timeSignature)
{
    int numerator = 4;
    const auto digits = timeSignature.substr(0, timeSignature.find('/'));
    std::from_chars(digits.data(), digits.data() + digits.size(), numerator);
    switch (numerator)
    {
    case 2:
        return "2";
    case 3:
    case 9:
        return "3";
    case 6:
        return "6";
    default:
        return "4";
    }
}

std::vector<std::string> optionsOf(const TemplateChip& chip)
{
    std::vector<std::string> options{chip.text};
    options.insert(options.end(), chip.alternatives.begin(), chip.alternatives.end());
    return options;
}

double moodAndEnergyScore(const Reading& reading, const SongTags& song)
{
    double score = 0.0;
    if (song.energy && reading.energy)
    {
        const auto distance = std::abs(energyLevel(*song.energy) - energyLevel(*reading.energy));
        if (distance == 0)
            score += sameEnergy;
        else
            score += distance == 1 ? nearEnergy : oppositeEnergy;
    }
    const auto shared =
        std::ranges::count_if(reading.moods, [&](const std::string& mood) { return contains(song.moods, mood); });
    return score + (moodMatch * static_cast<double>(std::min<std::ptrdiff_t>(shared, 2)));
}

double complementarityScore(const PromptTemplate& entry, const Reading& reading, const SongTags& song)
{
    double score = 0.0;
    for (const auto& relation : reading.relations)
    {
        if (relation.other != "vocals")
            score += contains(song.instrumentsHeard, relation.other) ? relationHeard : relationMissing;
    }
    // A part the song lacks wants its foundation role; a part the song already has wants another role.
    const bool present = contains(song.instrumentsHeard, entry.instrument);
    const bool supporting = entry.role == TemplateRole::accompaniment || entry.role == TemplateRole::texture
                            || entry.role == TemplateRole::fills;
    if (!present && entry.role == TemplateRole::foundation)
        score += roleFits;
    else if (present)
        score += supporting ? roleFits : -roleFits;
    return score;
}

double score(const PromptTemplate& entry, const Reading& reading, const Vocabulary& vocabulary,
             const SuggestRequest& request)
{
    double total = 0.0;
    if (entry.bpmRange)
    {
        const bool inside = request.hostBpm >= entry.bpmRange->first && request.hostBpm <= entry.bpmRange->second;
        total += inside ? tempoInside : tempoOutside;
    }
    if (!entry.metres.empty() && !contains(entry.metres, metreClass(request.timeSignature)))
        total += metreOutside;
    if (!request.song)
        return total;
    const auto& song = *request.song;
    if (shareAny(entry.families, song.families))
        total += familyMatch;
    if (const auto* genre = entry.chip("genre"))
    {
        const auto options = optionsOf(*genre);
        if (std::ranges::any_of(options, [&](const std::string& option)
                                { return shareAny(vocabulary.read(option).genres, song.genres); }))
            total += genreMatch;
    }
    return total + moodAndEnergyScore(reading, song) + complementarityScore(entry, reading, song);
}

// The genre and feel chips take the first of their options that matches the song.
std::map<std::string, ChipState, std::less<>> filledChips(const PromptTemplate& entry, const Vocabulary& vocabulary,
                                                          const std::optional<SongTags>& song)
{
    auto states = defaultChipStates(entry);
    if (!song)
        return states;
    const auto choose = [&](std::string_view chipId, const auto& matches)
    {
        const auto* chip = entry.chip(chipId);
        if (chip == nullptr)
            return;
        const auto options = optionsOf(*chip);
        const auto found = std::ranges::find_if(options, [&](const std::string& option)
                                                { return matches(vocabulary.read(option, entry.instrument)); });
        if (found != options.end())
            states[std::string(chipId)].text = *found;
    };
    choose("genre", [&](const Reading& option) { return shareAny(option.genres, song->genres); });
    choose("feel", [&](const Reading& option)
           { return (song->energy && option.energy == song->energy) || shareAny(option.moods, song->moods); });
    return states;
}

std::vector<std::string> stringsOf(const json::Value& list)
{
    std::vector<std::string> result;
    result.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (const auto text = list.at(i).asString())
            result.push_back(*text);
    }
    return result;
}
} // namespace

SongTags tagsOf(const Reading& caption)
{
    SongTags tags{.genres = caption.genres,
                  .families = caption.families,
                  .moods = caption.moods,
                  .energy = caption.energy,
                  .instrumentsHeard = {}};
    for (const auto& mention : caption.instruments)
        addUnique(tags.instrumentsHeard, mention.instrument);
    return tags;
}

std::string tagsJson(const SongTags& tags)
{
    const json::Writer writer;
    auto root = writer.root();
    const auto list = [&](std::string_view name, const std::vector<std::string>& values)
    {
        auto array = root.setArray(name);
        for (const auto& value : values)
            array.append(value);
    };
    list("genres", tags.genres);
    list("families", tags.families);
    list("moods", tags.moods);
    if (tags.energy)
        root.set("energy", *tags.energy);
    else
        root.setNull("energy");
    list("instruments_heard", tags.instrumentsHeard);
    return writer.toString();
}

std::optional<SongTags> parseTags(std::string_view json)
{
    const auto document = json::Document::parse(json);
    if (!document.ok() || !document.value().root().isObject())
        return std::nullopt;
    const auto root = document.value().root();
    return SongTags{.genres = stringsOf(root["genres"]),
                    .families = stringsOf(root["families"]),
                    .moods = stringsOf(root["moods"]),
                    .energy = root["energy"].asString(),
                    .instrumentsHeard = stringsOf(root["instruments_heard"])};
}

std::vector<Suggestion> suggest(const TemplateLibrary& library, const Vocabulary& vocabulary,
                                const SuggestRequest& request)
{
    std::vector<Suggestion> ranked;
    for (const auto* entry : library.forInstrument(request.instrument))
    {
        const auto reading = vocabulary.read(fillTemplate(*entry), entry->instrument);
        auto chips = filledChips(*entry, vocabulary, request.song);
        auto caption = fillTemplate(*entry, chips);
        ranked.push_back({.entry = entry,
                          .score = score(*entry, reading, vocabulary, request),
                          .chips = std::move(chips),
                          .caption = std::move(caption)});
    }
    std::ranges::stable_sort(ranked, [](const Suggestion& a, const Suggestion& b) { return a.score > b.score; });
    if (request.count >= 0 && ranked.size() > static_cast<std::size_t>(request.count))
        ranked.resize(static_cast<std::size_t>(request.count));
    return ranked;
}
} // namespace sideman::engine
