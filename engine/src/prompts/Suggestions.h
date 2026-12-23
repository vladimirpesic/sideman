#pragma once

#include "prompts/Templates.h"
#include "prompts/Vocabulary.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sideman::engine
{
// What Sideman takes from what the arranger heard in a song (plan §6.4 `tags`), read through the vocabulary.
struct SongTags
{
    std::vector<std::string> genres;
    std::vector<std::string> families;
    std::vector<std::string> moods;
    std::optional<std::string> energy; // "low", "medium", "high"
    std::vector<std::string> instrumentsHeard;
};

SongTags tagsOf(const Reading& caption);
// {genres, families, moods, energy, instruments_heard} as in audio-analyze-result.json.
std::string tagsJson(const SongTags& tags);
// The tags stored with an analysis; nothing when the text is not such an object.
std::optional<SongTags> parseTags(std::string_view json);

struct SuggestRequest
{
    std::string instrument;
    std::optional<SongTags> song; // nothing before (or without) listening: suggestions for the instrument alone
    double hostBpm = 120.0;
    std::string timeSignature = "4/4";
    int count = 6;
};

struct Suggestion
{
    const PromptTemplate* entry = nullptr;
    double score = 0.0;
    std::map<std::string, ChipState, std::less<>> chips; // filled from the song where it matches (genre, feel)
    std::string caption;
};

// Ranks the instrument's templates for the song (plan §6.3 layer 2): family match, mood and energy compatibility,
// complementarity (relation phrases to instruments the song has, roles the song lacks) and tempo suitability; ties keep
// the library's order, so the result is deterministic. Each suggestion's genre and feel chips take the alternative that
// matches the song, if any.
std::vector<Suggestion> suggest(const TemplateLibrary& library, const Vocabulary& vocabulary,
                                const SuggestRequest& request);
} // namespace sideman::engine
