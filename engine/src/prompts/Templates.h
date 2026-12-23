#pragma once

#include "common/Result.h"
#include "prompts/Vocabulary.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sideman::engine
{
// A chip of a template (plan Appendix C): the text it puts in its slot, the alternatives it offers and the dimension
// it covers; `id` is its slot's name and vocabulary category (variant, tone, playing, feel, energy, genre, style).
struct TemplateChip
{
    std::string id;
    std::string label;
    Dimension dimension = Dimension::sound;
    std::string text;
    std::vector<std::string> alternatives;
    bool defaultActive = true;
};

// What a part does in the song, for ranking (plan §6.3).
enum class TemplateRole
{
    foundation,
    accompaniment,
    lead,
    texture,
    fills,
};

std::string_view toString(TemplateRole role) noexcept;

// One description template of engine/prompts/templates.json (task P5.2).
struct PromptTemplate
{
    std::string id;
    std::string instrument;
    std::vector<std::string> families;
    TemplateRole role = TemplateRole::foundation;
    std::string title;
    std::string caption; // comma-separated phrases with {slot} markers
    std::vector<TemplateChip> chips;
    std::optional<std::pair<int, int>> bpmRange;
    std::vector<std::string> metres;

    [[nodiscard]] const TemplateChip* chip(std::string_view id) const noexcept;
};

// The state of one chip: whether its phrase is in the description and which of its texts it shows.
struct ChipState
{
    bool active = true;
    std::string text;
};

// The chips' default states (their text, active when the template says so).
std::map<std::string, ChipState, std::less<>> defaultChipStates(const PromptTemplate& chosen);

// The description a template gives with its chips in `states` (chips missing from `states` take their defaults): each
// {slot} is replaced by its chip's text, and the phrase holding the slot of an inactive chip is left out.
std::string fillTemplate(const PromptTemplate& chosen,
                         const std::map<std::string, ChipState, std::less<>>& states = {});

// engine/prompts/templates.json, checked against template.schema.json and for what a schema cannot say: unique ids,
// every slot with the chip of the same id and the chip's dimension, alternatives that differ from the chip's text and
// from each other. Error "invalid_templates".
class TemplateLibrary
{
public:
    static Result<TemplateLibrary> parse(std::string_view text);
    static const Result<TemplateLibrary>& embedded();

    [[nodiscard]] const std::vector<PromptTemplate>& all() const noexcept { return templates; }

    [[nodiscard]] std::vector<const PromptTemplate*> forInstrument(std::string_view instrument) const;
    [[nodiscard]] const PromptTemplate* find(std::string_view id) const noexcept;

private:
    std::vector<PromptTemplate> templates;
};
} // namespace sideman::engine
