#include "prompts/Guidance.h"

#include "common/Json.h"
#include "http/JsonSchema.h"
#include "prompts/EmbeddedTexts.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace sideman::engine
{
namespace
{
constexpr std::array<Dimension, 4> checkedDimensions{Dimension::sound, Dimension::playing, Dimension::feel,
                                                     Dimension::style};

std::vector<std::string> strings(const json::Value& list)
{
    std::vector<std::string> result;
    result.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
        result.push_back(list.at(i).asString().value_or(""));
    return result;
}

bool contains(const std::vector<std::string>& list, std::string_view value)
{
    return std::ranges::find(list, value) != list.end();
}

// The number of characters (Unicode code points) in the first `bytes` bytes of a UTF-8 text.
std::size_t charactersIn(std::string_view text, std::size_t bytes)
{
    const auto end = std::min(bytes, text.size());
    return static_cast<std::size_t>(std::ranges::count_if(
        text.substr(0, end), [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; }));
}

CharacterSpan charactersOf(std::string_view text, std::size_t begin, std::size_t end)
{
    return {.begin = charactersIn(text, begin), .end = charactersIn(text, end)};
}

// The template with each {key} replaced by its value.
std::string fill(std::string text, const std::map<std::string, std::string, std::less<>>& values)
{
    for (const auto& [key, value] : values)
    {
        const auto marker = "{" + key + "}";
        for (auto at = text.find(marker); at != std::string::npos; at = text.find(marker, at + value.size()))
            text.replace(at, marker.size(), value);
    }
    return text;
}

constexpr std::size_t maxChipWords = 5;

bool sameIgnoringCase(std::string_view a, std::string_view b)
{
    return std::ranges::equal(
        a, b, [](char x, char y)
        { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

// The dimension of a phrase for an instrument: one of its menu phrases, else the first dimension the phrase covers.
std::optional<Dimension> dimensionOf(const Vocabulary& vocabulary, std::string_view phrase, std::string_view instrument)
{
    if (const auto* chips = vocabulary.chips(instrument))
    {
        const std::array<std::pair<Dimension, const std::vector<std::string>*>, 4> menus{
            std::pair{Dimension::sound, &chips->sound}, std::pair{Dimension::playing, &chips->playing},
            std::pair{Dimension::feel, &chips->feel}, std::pair{Dimension::style, &chips->style}};
        for (const auto& [dimension, list] : menus)
        {
            if (std::ranges::any_of(*list,
                                    [phrase](const std::string& entry) { return sameIgnoringCase(entry, phrase); }))
                return dimension;
        }
    }
    const auto reading = vocabulary.read(phrase, instrument);
    for (const auto dimension : checkedDimensions)
    {
        if (reading.covered.at(static_cast<std::size_t>(dimension)))
            return dimension;
    }
    return std::nullopt;
}

bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// The chips of a description written as comma-separated phrases (UX_SPEC §6.7); longer free text stays plain text.
std::vector<ChipPhrase> chipsOf(const Vocabulary& vocabulary, std::string_view caption, std::string_view instrument)
{
    std::vector<ChipPhrase> chips;
    std::size_t start = 0;
    while (start <= caption.size())
    {
        const auto comma = caption.find(',', start);
        auto end = comma == std::string_view::npos ? caption.size() : comma;
        auto begin = start;
        while (begin < end && isSpace(caption[begin]))
            ++begin;
        while (end > begin && isSpace(caption[end - 1]))
            --end;
        const auto phrase = caption.substr(begin, end - begin);
        const auto words = wordsOf(phrase).size();
        if (words > 0 && words <= maxChipWords)
        {
            if (const auto dimension = dimensionOf(vocabulary, phrase, instrument))
                chips.push_back({.phrase = std::string(phrase),
                                 .dimension = *dimension,
                                 .span = charactersOf(caption, begin, end)});
        }
        if (comma == std::string_view::npos)
            break;
        start = comma + 1;
    }
    return chips;
}

int ruleNumber(std::string_view rule)
{
    return rule.size() == 2 ? rule[1] - '0' : 9;
}

// Where `name` (a term in the vocabulary's wording, or a word) appears first; nothing when it does not.
std::optional<TextSpan> spanOf(const Reading& reading, const std::vector<Word>& words, std::string_view name)
{
    const auto term = std::ranges::find(reading.terms, name, &TermMatch::term);
    if (term != reading.terms.end())
        return term->span;
    const auto word = std::ranges::find(words, name, &Word::text);
    if (word != words.end())
        return word->span;
    return std::nullopt;
}

std::size_t phraseCount(std::string_view text)
{
    std::size_t count = 0;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const auto comma = text.find(',', start);
        const auto phrase =
            text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
        if (std::ranges::any_of(phrase, [](char c) { return c != ' '; }))
            ++count;
        if (comma == std::string_view::npos)
            break;
        start = comma + 1;
    }
    return count;
}

Result<std::vector<std::regex>> compiledPatterns(const std::vector<std::string>& patterns)
{
    std::vector<std::regex> compiled;
    compiled.reserve(patterns.size());
    for (const auto& pattern : patterns)
    {
        try
        {
            compiled.emplace_back(pattern, std::regex::ECMAScript | std::regex::optimize);
        }
        catch (const std::regex_error&)
        {
            return makeError("invalid_guidance", "The pattern \"" + pattern + "\" is not a valid expression.");
        }
    }
    return compiled;
}

void writeFix(json::Node& fixes, const HintFix& fix)
{
    auto entry = fixes.appendObject();
    entry.set("kind", fix.kind).set("text", fix.text);
    if (fix.replacement)
        entry.set("replacement", *fix.replacement);
    if (fix.instrument)
        entry.set("instrument", *fix.instrument);
    if (fix.dimension)
        entry.set("dimension", *fix.dimension);
    if (fix.span)
    {
        auto span = entry.setArray("span");
        span.append(static_cast<std::int64_t>(fix.span->begin)).append(static_cast<std::int64_t>(fix.span->end));
    }
}
} // namespace

Result<Guidance> Guidance::parse(std::string_view text)
{
    const auto invalid = [](const std::string& why)
    {
        return makeError("invalid_guidance", why);
    };
    const auto document = json::Document::parse(text);
    if (!document.ok())
        return invalid("guidance.json is not valid JSON");
    const auto schemaText = embeddedText("guidance.schema.json");
    if (!schemaText)
        return invalid("the guidance schema is not built into the engine");
    const auto schema = JsonSchema::compile(*schemaText);
    if (!schema.ok())
        return schema.error();
    const auto root = document.value().root();
    if (const auto problem = schema.value().validate(root))
        return invalid("guidance.json" + problem->path + " " + problem->problem);

    Guidance guidance;
    const auto hints = root["hints"];
    for (std::size_t i = 0; i < hints.size(); ++i)
    {
        const auto entry = hints.at(i);
        HintCopy copy{.id = entry["id"].asString().value_or(""),
                      .rule = entry["rule"].asString().value_or(""),
                      .severity = entry["severity"].asString().value_or(""),
                      .message = entry["message"].asString().value_or(""),
                      .fixes = {}};
        const auto fixes = entry["fixes"];
        for (std::size_t f = 0; f < fixes.size(); ++f)
        {
            copy.fixes.push_back({.kind = fixes.at(f)["kind"].asString().value_or(""),
                                  .text = fixes.at(f)["text"].asString().value_or(""),
                                  .replacement = fixes.at(f)["replacement"].asString()});
        }
        guidance.copies.push_back(std::move(copy));
    }
    for (const auto* id : {"hint.g1", "hint.g2", "hint.g3", "hint.g3Switch", "hint.g4", "hint.g5Slow", "hint.g5Fast",
                           "hint.g6", "hint.g7", "hint.g8"})
    {
        if (std::ranges::find(guidance.copies, std::string_view(id), &HintCopy::id) == guidance.copies.end())
            return invalid(std::string("guidance.json has no ") + id);
    }
    const auto detection = root["detection"];
    auto patterns = compiledPatterns(strings(detection["g1_patterns"]));
    if (!patterns.ok())
        return patterns.error();
    guidance.projectFieldPatterns = std::move(patterns).value();
    guidance.slowWords = strings(detection["slow_words"]);
    guidance.fastWords = strings(detection["fast_words"]);
    guidance.slowFromBpm = detection["slow_from_bpm"].asNumber().value_or(140.0);
    guidance.fastUntilBpm = detection["fast_until_bpm"].asNumber().value_or(80.0);
    guidance.minDimensions = static_cast<std::size_t>(detection["min_dimensions"].asInt64().value_or(2));
    guidance.maxPhrases = static_cast<std::size_t>(detection["max_phrases"].asInt64().value_or(12));
    guidance.maxWords = static_cast<std::size_t>(detection["max_words"].asInt64().value_or(40));
    guidance.changeWords = strings(detection["change_words"]);
    guidance.negationsEnabled = detection["negations_enabled"].asBool().value_or(true);
    guidance.negations = strings(detection["negations"]);
    const auto parts = root["part_names"];
    for (std::size_t i = 0; i < parts.size(); ++i)
        guidance.partNames[parts.at(i)["instrument"].asString().value_or("")] =
            parts.at(i)["name"].asString().value_or("");
    const auto guide = root["guide"];
    guidance.worksWell = strings(guide["works_well"]);
    guidance.avoid = strings(guide["avoid"]);
    const auto examples = guide["examples"];
    for (std::size_t i = 0; i < examples.size(); ++i)
    {
        auto& pairs = guidance.examples[examples.at(i)["instrument"].asString().value_or("")];
        const auto list = examples.at(i)["pairs"];
        for (std::size_t p = 0; p < list.size(); ++p)
            pairs.emplace_back(list.at(p)["vague"].asString().value_or(""),
                               list.at(p)["specific"].asString().value_or(""));
    }
    return guidance;
}

const Result<Guidance>& Guidance::embedded()
{
    static const Result<Guidance> guidance = []
    {
        const auto text = embeddedText("guidance.json");
        return text ? parse(*text) : Result<Guidance>(makeError("invalid_guidance", "guidance.json is missing"));
    }();
    return guidance;
}

std::string Guidance::partName(std::string_view instrument) const
{
    const auto found = partNames.find(instrument);
    return found == partNames.end() ? std::string(instrument) : found->second;
}

Hint Guidance::hint(const Pass& pass, std::string_view id, std::size_t begin, std::size_t end,
                    const Values& values) const
{
    const auto copy = std::ranges::find(copies, id, &HintCopy::id);
    Hint made{.id = copy->id,
              .rule = copy->rule,
              .severity = copy->severity,
              .message = fill(copy->message, values),
              .span = charactersOf(pass.request->caption, begin, end),
              .fixes = {}};
    for (const auto& fix : copy->fixes)
    {
        made.fixes.push_back(
            {.kind = fix.kind,
             .text = fill(fix.text, values),
             .replacement = fix.replacement ? std::optional(fill(*fix.replacement, values)) : std::nullopt,
             .instrument = std::nullopt,
             .dimension = std::nullopt,
             .span = std::nullopt});
    }
    return made;
}

// G1: tempo, key or time signature in the text; overlapping matches give one hint, for the longest.
void Guidance::checkProjectFields(Pass& pass) const
{
    const auto& text = pass.request->caption;
    std::vector<std::pair<std::size_t, std::size_t>> found;
    for (const auto& pattern : projectFieldPatterns)
    {
        for (auto it = std::sregex_iterator(text.begin(), text.end(), pattern); it != std::sregex_iterator(); ++it)
        {
            const auto begin = static_cast<std::size_t>(it->position());
            found.emplace_back(begin, begin + static_cast<std::size_t>(it->length()));
        }
    }
    std::ranges::sort(found, [](const auto& a, const auto& b)
                      { return a.first != b.first ? a.first < b.first : a.second > b.second; });
    std::size_t covered = 0;
    for (const auto& [begin, end] : found)
    {
        if (begin < covered)
            continue;
        pass.hints.push_back(hint(pass, "hint.g1", begin, end, {{"match", text.substr(begin, end - begin)}}));
        covered = end;
    }
}

// G2: vocal and lyric words, outside relation phrases ("answering the vocal").
void Guidance::checkVocals(Pass& pass) const
{
    for (const auto& span : pass.reading.vocals)
    {
        pass.hints.push_back(hint(pass, "hint.g2", span.begin, span.end,
                                  {{"match", pass.request->caption.substr(span.begin, span.end - span.begin)}}));
    }
}

// G3: another instrument as the subject. A description that never names its own instrument but names another reads
// like that instrument's part.
void Guidance::checkOtherInstruments(Pass& pass) const
{
    const auto& part = pass.request->instrument;
    std::vector<InstrumentMention> others;
    // The part is named by its own word or its own sound words ("fingerstyle electric bass"); words several
    // instruments share ("melodic lead") do not name it.
    bool ownNamed = std::ranges::any_of(pass.reading.terms, [](const TermMatch& term)
                                        { return term.instrumentSpecific && term.dimension == Dimension::sound; });
    for (const auto& mention : pass.reading.instruments)
    {
        if (mention.instrument == part)
            ownNamed = true;
        else if (std::ranges::find(others, mention.instrument, &InstrumentMention::instrument) == others.end())
            others.push_back(mention);
    }
    if (others.empty())
        return;
    if (!ownNamed)
    {
        const auto& other = others.front();
        auto made = hint(
            pass, "hint.g3Switch", other.span.begin, other.span.end,
            {{"other", partName(other.instrument)}, {"Other", pass.vocabulary->instrumentLabel(other.instrument)}});
        for (auto& fix : made.fixes)
            fix.instrument = other.instrument;
        pass.hints.push_back(std::move(made));
        return;
    }
    for (const auto& other : others)
    {
        const auto written = pass.request->caption.substr(other.span.begin, other.span.end - other.span.begin);
        pass.hints.push_back(hint(pass, "hint.g3", other.span.begin, other.span.end,
                                  {{"other", written}, {"instrument", partName(part)}}));
    }
}

// G4: opposite words together, unless the text describes a change over time ("starts sparse, gets busy").
void Guidance::checkOpposites(Pass& pass) const
{
    const bool describesChange =
        pass.reading.covered[static_cast<std::size_t>(Dimension::shape)]
        || std::ranges::any_of(pass.words, [&](const Word& word) { return contains(changeWords, word.text); });
    if (describesChange)
        return;
    for (const auto& [first, second] : pass.vocabulary->opposites())
    {
        const auto a = spanOf(pass.reading, pass.words, first);
        const auto b = spanOf(pass.reading, pass.words, second);
        if (!a || !b)
            continue;
        const auto& text = pass.request->caption;
        auto made =
            hint(pass, "hint.g4", a->begin, a->end,
                 {{"a", text.substr(a->begin, a->end - a->begin)}, {"b", text.substr(b->begin, b->end - b->begin)}});
        // "Keep a" removes b, "Keep b" removes a.
        if (made.fixes.size() == 2)
        {
            made.fixes[0].span = charactersOf(text, b->begin, b->end);
            made.fixes[1].span = charactersOf(text, a->begin, a->end);
        }
        pass.hints.push_back(std::move(made));
    }
}

// G5: a feel word that contradicts the project's tempo.
void Guidance::checkTempoWords(Pass& pass) const
{
    if (!pass.request->hostBpm)
        return;
    const auto bpm = *pass.request->hostBpm;
    const auto add = [&](const std::vector<std::string>& list, std::string_view id)
    {
        const auto word = std::ranges::find_if(pass.words, [&](const Word& w) { return contains(list, w.text); });
        if (word == pass.words.end())
            return;
        pass.hints.push_back(
            hint(pass, id, word->span.begin, word->span.end,
                 {{"bpm", std::to_string(std::lround(bpm))},
                  {"match", pass.request->caption.substr(word->span.begin, word->span.end - word->span.begin)}}));
    };
    if (bpm >= slowFromBpm)
        add(slowWords, "hint.g5Slow");
    if (bpm <= fastUntilBpm)
        add(fastWords, "hint.g5Fast");
}

// G6: fewer than two dimensions; G7: too many phrases or words.
void Guidance::checkBalance(Pass& pass) const
{
    const auto& text = pass.request->caption;
    // The first dimension the description does not cover (a loop: array iterators are pointers in some standard
    // libraries only).
    std::optional<Dimension> uncovered;
    for (const auto dimension : checkedDimensions)
    {
        if (!uncovered && !pass.reading.covered[static_cast<std::size_t>(dimension)])
            uncovered = dimension;
    }
    const auto covered = static_cast<std::size_t>(
        std::ranges::count_if(checkedDimensions, [&](Dimension dimension)
                              { return pass.reading.covered[static_cast<std::size_t>(dimension)]; }));
    if (covered < minDimensions && uncovered.has_value())
    {
        const auto* chips = pass.vocabulary->chips(pass.request->instrument);
        auto made = hint(pass, "hint.g6", 0, text.size(), {{"example", chips != nullptr ? chips->example : ""}});
        for (auto& fix : made.fixes)
            fix.dimension = std::string(toString(uncovered.value_or(Dimension::sound)));
        pass.hints.push_back(std::move(made));
    }
    if (phraseCount(text) > maxPhrases || pass.words.size() > maxWords)
        pass.hints.push_back(hint(pass, "hint.g7", 0, text.size(), {}));
}

// G8: negations ("no reverb"): the negation and the word after it.
void Guidance::checkNegations(Pass& pass) const
{
    if (!negationsEnabled)
        return;
    const auto word = std::ranges::find_if(pass.words, [&](const Word& w) { return contains(negations, w.text); });
    if (word == pass.words.end())
        return;
    const auto next = std::next(word);
    const auto end = next != pass.words.end() ? next->span.end : word->span.end;
    pass.hints.push_back(hint(pass, "hint.g8", word->span.begin, end, {}));
}

DescriptionCheck Guidance::check(const Vocabulary& vocabulary, const CheckRequest& request) const
{
    Pass pass{.vocabulary = &vocabulary,
              .request = &request,
              .reading = vocabulary.read(request.caption, request.instrument),
              .words = wordsOf(request.caption),
              .hints = {}};
    DescriptionCheck result;
    for (std::size_t i = 0; i < checkedDimensions.size(); ++i)
        result.coverage[i] = pass.reading.covered[static_cast<std::size_t>(checkedDimensions[i])];
    if (pass.words.empty())
        return result; // the editor shows its ghost text instead
    result.chips = chipsOf(vocabulary, request.caption, request.instrument);
    checkProjectFields(pass);
    checkVocals(pass);
    checkOtherInstruments(pass);
    checkOpposites(pass);
    checkTempoWords(pass);
    checkBalance(pass);
    checkNegations(pass);
    std::ranges::stable_sort(pass.hints,
                             [](const Hint& a, const Hint& b)
                             {
                                 if (a.severity != b.severity)
                                     return a.severity == "warning";
                                 if (a.rule != b.rule)
                                     return ruleNumber(a.rule) < ruleNumber(b.rule);
                                 return a.span.begin < b.span.begin;
                             });
    result.hints = std::move(pass.hints);
    return result;
}

std::string Guidance::guideJson(const Vocabulary& vocabulary, std::string_view instrument) const
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("instrument", instrument).set("label", vocabulary.instrumentLabel(instrument));
    const auto* chips = vocabulary.chips(instrument);
    root.set("ghost_text", chips != nullptr ? chips->ghostText : "");
    auto dimensions = root.setArray("dimensions");
    const std::array<std::pair<Dimension, const std::vector<std::string>*>, 4> menus{
        std::pair{Dimension::sound, chips != nullptr ? &chips->sound : nullptr},
        std::pair{Dimension::playing, chips != nullptr ? &chips->playing : nullptr},
        std::pair{Dimension::feel, chips != nullptr ? &chips->feel : nullptr},
        std::pair{Dimension::style, chips != nullptr ? &chips->style : nullptr}};
    for (const auto& [dimension, phrases] : menus)
    {
        auto entry = dimensions.appendObject();
        entry.set("dimension", toString(dimension));
        auto exampleList = entry.setArray("examples");
        auto menu = entry.setArray("menu");
        if (phrases == nullptr)
            continue;
        for (std::size_t i = 0; i < phrases->size(); ++i)
        {
            if (i < 3)
                exampleList.append((*phrases)[i]); // UX_SPEC §7.5: three phrases of the dimension
            auto item = menu.appendObject();
            item.set("phrase", (*phrases)[i]);
            if (const auto tip = vocabulary.tooltip((*phrases)[i]))
                item.set("tooltip", *tip);
        }
    }
    auto works = root.setArray("works_well");
    for (const auto& line : worksWell)
        works.append(line);
    auto avoids = root.setArray("avoid");
    for (const auto& line : avoid)
        avoids.append(line);
    auto pairs = root.setArray("examples");
    if (const auto found = examples.find(instrument); found != examples.end())
    {
        for (const auto& [vague, specific] : found->second)
            pairs.appendObject().set("vague", vague).set("specific", specific);
    }
    return writer.toString();
}

std::string checkJson(const DescriptionCheck& result)
{
    const json::Writer writer;
    auto root = writer.root();
    auto coverage = root.setObject("coverage");
    for (std::size_t i = 0; i < checkedDimensions.size(); ++i)
        coverage.set(toString(checkedDimensions[i]), result.coverage[i]);
    auto hints = root.setArray("hints");
    for (const auto& made : result.hints)
    {
        auto entry = hints.appendObject();
        entry.set("id", made.id).set("rule", made.rule).set("severity", made.severity).set("message", made.message);
        auto span = entry.setArray("span");
        span.append(static_cast<std::int64_t>(made.span.begin)).append(static_cast<std::int64_t>(made.span.end));
        auto fixes = entry.setArray("fixes");
        for (const auto& fix : made.fixes)
            writeFix(fixes, fix);
    }
    auto chips = root.setArray("chips");
    for (const auto& chip : result.chips)
    {
        auto entry = chips.appendObject();
        entry.set("phrase", chip.phrase).set("dimension", toString(chip.dimension));
        auto span = entry.setArray("span");
        span.append(static_cast<std::int64_t>(chip.span.begin)).append(static_cast<std::int64_t>(chip.span.end));
    }
    return writer.toString();
}
} // namespace sideman::engine
