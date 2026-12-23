#include "prompts/Templates.h"

#include "common/Json.h"
#include "http/JsonSchema.h"
#include "prompts/EmbeddedTexts.h"

#include <algorithm>
#include <set>

namespace sideman::engine
{
namespace
{
std::vector<std::string> strings(const json::Value& list)
{
    std::vector<std::string> result;
    result.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
        result.push_back(list.at(i).asString().value_or(""));
    return result;
}

// The dimension each slot category covers (plan §6.8).
std::optional<Dimension> categoryDimension(std::string_view category)
{
    if (category == "variant" || category == "tone")
        return Dimension::sound;
    if (category == "playing")
        return Dimension::playing;
    if (category == "feel" || category == "energy")
        return Dimension::feel;
    if (category == "genre" || category == "style")
        return Dimension::style;
    return std::nullopt;
}

Dimension dimensionNamed(std::string_view name)
{
    if (name == "playing")
        return Dimension::playing;
    if (name == "feel")
        return Dimension::feel;
    if (name == "style")
        return Dimension::style;
    return Dimension::sound;
}

TemplateRole roleNamed(std::string_view name)
{
    if (name == "accompaniment")
        return TemplateRole::accompaniment;
    if (name == "lead")
        return TemplateRole::lead;
    if (name == "texture")
        return TemplateRole::texture;
    if (name == "fills")
        return TemplateRole::fills;
    return TemplateRole::foundation;
}

// The caption's comma-separated phrases.
std::vector<std::string> phrasesOf(std::string_view caption)
{
    std::vector<std::string> phrases;
    std::size_t start = 0;
    while (start <= caption.size())
    {
        const auto comma = caption.find(',', start);
        const auto end = comma == std::string_view::npos ? caption.size() : comma;
        auto phrase = caption.substr(start, end - start);
        while (!phrase.empty() && phrase.front() == ' ')
            phrase.remove_prefix(1);
        while (!phrase.empty() && phrase.back() == ' ')
            phrase.remove_suffix(1);
        phrases.emplace_back(phrase);
        if (comma == std::string_view::npos)
            break;
        start = comma + 1;
    }
    return phrases;
}

struct SlotMarker
{
    std::size_t begin = 0; // the '{'
    std::size_t end = 0;   // one past the '}'
    std::string name;
};

// The {slot} marker of a phrase, if any; nothing either when there is none or when the braces are malformed (then
// `malformed` is set).
std::optional<SlotMarker> markerOf(std::string_view phrase, bool& malformed)
{
    const auto open = phrase.find('{');
    const auto close = phrase.find('}');
    if (open == std::string_view::npos && close == std::string_view::npos)
        return std::nullopt;
    if (open == std::string_view::npos || close == std::string_view::npos || close < open + 2
        || phrase.find('{', open + 1) != std::string_view::npos
        || phrase.find('}', close + 1) != std::string_view::npos)
    {
        malformed = true;
        return std::nullopt;
    }
    return SlotMarker{.begin = open, .end = close + 1, .name = std::string(phrase.substr(open + 1, close - open - 1))};
}

std::optional<std::string> problemOf(const PromptTemplate& entry, const json::Value& slots)
{
    std::set<std::string, std::less<>> marked;
    for (const auto& phrase : phrasesOf(entry.caption))
    {
        bool malformed = false;
        const auto marker = markerOf(phrase, malformed);
        if (malformed)
            return "a phrase of the caption has a malformed slot: \"" + phrase + "\"";
        if (phrase.empty())
            return "the caption has an empty phrase";
        if (marker && !marked.insert(marker->name).second)
            return "the slot {" + marker->name + "} appears twice";
    }
    std::set<std::string, std::less<>> chipIds;
    for (const auto& chip : entry.chips)
    {
        if (!chipIds.insert(chip.id).second)
            return "two chips have the id " + chip.id;
        if (!marked.contains(chip.id))
            return "the chip " + chip.id + " has no slot in the caption";
        if (categoryDimension(chip.id) != chip.dimension)
            return "the chip " + chip.id + " is tagged with another dimension than its category's";
        std::set<std::string, std::less<>> texts{chip.text};
        for (const auto& alternative : chip.alternatives)
        {
            if (!texts.insert(alternative).second)
                return "the chip " + chip.id + " repeats \"" + alternative + "\"";
        }
    }
    if (marked.size() != chipIds.size())
        return "a slot of the caption has no chip";
    if (slots.memberCount() != marked.size())
        return "the slots do not match the caption's";
    std::optional<std::string> mismatch;
    slots.forEachMember(
        [&](std::string_view slot, json::Value category)
        {
            if (!mismatch && (!marked.contains(slot) || category.asString().value_or("") != slot))
                mismatch = "the slot " + std::string(slot) + " is not the caption's or not of its own category";
        });
    return mismatch;
}
} // namespace

std::string_view toString(TemplateRole role) noexcept
{
    switch (role)
    {
    case TemplateRole::accompaniment:
        return "accompaniment";
    case TemplateRole::lead:
        return "lead";
    case TemplateRole::texture:
        return "texture";
    case TemplateRole::fills:
        return "fills";
    case TemplateRole::foundation:
        break;
    }
    return "foundation";
}

const TemplateChip* PromptTemplate::chip(std::string_view chipId) const noexcept
{
    const auto found = std::ranges::find(chips, chipId, &TemplateChip::id);
    return found == chips.end() ? nullptr : &*found;
}

std::map<std::string, ChipState, std::less<>> defaultChipStates(const PromptTemplate& chosen)
{
    std::map<std::string, ChipState, std::less<>> states;
    for (const auto& chip : chosen.chips)
        states[chip.id] = ChipState{.active = chip.defaultActive, .text = chip.text};
    return states;
}

std::string fillTemplate(const PromptTemplate& chosen, const std::map<std::string, ChipState, std::less<>>& states)
{
    std::string caption;
    for (auto phrase : phrasesOf(chosen.caption))
    {
        bool malformed = false;
        if (const auto marker = markerOf(phrase, malformed))
        {
            const auto* chip = chosen.chip(marker->name);
            const auto state = states.find(marker->name);
            const bool active = state != states.end() ? state->second.active : (chip != nullptr && chip->defaultActive);
            if (!active || chip == nullptr)
                continue;
            const auto& text = state != states.end() && !state->second.text.empty() ? state->second.text : chip->text;
            phrase.replace(marker->begin, marker->end - marker->begin, text);
        }
        if (!caption.empty())
            caption += ", ";
        caption += phrase;
    }
    return caption;
}

Result<TemplateLibrary> TemplateLibrary::parse(std::string_view text)
{
    const auto invalid = [](const std::string& why)
    {
        return makeError("invalid_templates", why);
    };
    const auto document = json::Document::parse(text);
    if (!document.ok())
        return invalid("templates.json is not valid JSON");
    const auto schemaText = embeddedText("template.schema.json");
    if (!schemaText)
        return invalid("the template schema is not built into the engine");
    const auto schema = JsonSchema::compile(*schemaText);
    if (!schema.ok())
        return schema.error();
    const auto root = document.value().root();
    if (const auto problem = schema.value().validate(root))
        return invalid("templates.json" + problem->path + " " + problem->problem);

    TemplateLibrary library;
    std::set<std::string, std::less<>> ids;
    const auto entries = root["templates"];
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const auto entry = entries.at(i);
        PromptTemplate parsed{.id = entry["id"].asString().value_or(""),
                              .instrument = entry["instrument"].asString().value_or(""),
                              .families = strings(entry["families"]),
                              .role = roleNamed(entry["role"].asString().value_or("")),
                              .title = entry["title"].asString().value_or(""),
                              .caption = entry["caption"].asString().value_or(""),
                              .chips = {},
                              .bpmRange = std::nullopt,
                              .metres = strings(entry["metres"])};
        const auto chips = entry["chips"];
        for (std::size_t c = 0; c < chips.size(); ++c)
        {
            const auto chip = chips.at(c);
            parsed.chips.push_back({.id = chip["id"].asString().value_or(""),
                                    .label = chip["label"].asString().value_or(""),
                                    .dimension = dimensionNamed(chip["dimension"].asString().value_or("")),
                                    .text = chip["text"].asString().value_or(""),
                                    .alternatives = strings(chip["alternatives"]),
                                    .defaultActive = chip["default_active"].asBool().value_or(true)});
        }
        if (const auto range = entry["bpm_range"]; range.exists())
        {
            const auto low = static_cast<int>(range.at(0).asInt64().value_or(0));
            const auto high = static_cast<int>(range.at(1).asInt64().value_or(0));
            if (low > high)
                return invalid(parsed.id + ": the tempo range runs backwards");
            parsed.bpmRange = std::pair{low, high};
        }
        if (!ids.insert(parsed.id).second)
            return invalid("two templates have the id " + parsed.id);
        if (const auto problem = problemOf(parsed, entry["slots"]))
            return invalid(parsed.id + ": " + *problem);
        library.templates.push_back(std::move(parsed));
    }
    return library;
}

const Result<TemplateLibrary>& TemplateLibrary::embedded()
{
    static const Result<TemplateLibrary> library = []
    {
        const auto text = embeddedText("templates.json");
        return text ? parse(*text)
                    : Result<TemplateLibrary>(makeError("invalid_templates", "templates.json is missing"));
    }();
    return library;
}

std::vector<const PromptTemplate*> TemplateLibrary::forInstrument(std::string_view instrument) const
{
    std::vector<const PromptTemplate*> found;
    for (const auto& entry : templates)
    {
        if (entry.instrument == instrument)
            found.push_back(&entry);
    }
    return found;
}

const PromptTemplate* TemplateLibrary::find(std::string_view id) const noexcept
{
    const auto found = std::ranges::find(templates, id, &PromptTemplate::id);
    return found == templates.end() ? nullptr : &*found;
}
} // namespace sideman::engine
