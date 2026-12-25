#include "TrackName.h"

#include <algorithm>
#include <vector>

namespace sideman
{
namespace
{
// Letters of words: ASCII letters, and every byte of a UTF-8 sequence, so a word with an accent stays one word.
bool partOfWord(char c)
{
    const auto byte = static_cast<unsigned char>(c);
    return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') || byte >= 0x80;
}

std::vector<std::string> wordsOf(std::string_view name)
{
    std::vector<std::string> words;
    std::string word;
    for (const char c : name)
    {
        if (partOfWord(c))
        {
            const auto byte = static_cast<unsigned char>(c);
            word.push_back(byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte - 'A' + 'a') : c);
            continue;
        }
        if (!word.empty())
            words.push_back(std::move(word));
        word.clear();
    }
    if (!word.empty())
        words.push_back(std::move(word));
    return words;
}
} // namespace

std::optional<std::string> instrumentForTrackName(std::string_view name)
{
    const auto words = wordsOf(name);
    std::optional<std::string_view> found;
    for (const auto& entry : trackKeywords())
    {
        const bool named =
            std::ranges::any_of(words, [&entry](const std::string& word)
                                { return std::ranges::find(entry.keywords, word) != entry.keywords.end(); });
        if (!named)
            continue;
        if (found)
            return std::nullopt; // two instruments' keywords
        found = entry.instrument;
    }
    if (!found)
        return std::nullopt;
    return std::string(*found);
}
} // namespace sideman
