#include "prompts/PolishFilter.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>

namespace sideman::engine
{
namespace
{
bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

std::string_view trimmed(std::string_view text)
{
    while (!text.empty() && isSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back()))
        text.remove_suffix(1);
    return text;
}

// The rewrite cut at sentence ends, commas, semicolons and the word "and".
std::vector<std::string_view> phrasesOf(std::string_view text)
{
    std::vector<std::string_view> phrases;
    std::size_t start = 0;
    const auto cut = [&](std::size_t end, std::size_t skip)
    {
        if (const auto phrase = trimmed(text.substr(start, end - start)); !phrase.empty())
            phrases.push_back(phrase);
        start = end + skip;
    };
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (c == '.' || c == ',' || c == ';' || c == '!' || c == '?')
            cut(i, 1);
        else if (i > 0 && isSpace(text[i - 1]) && text.substr(i, 4) == "and ")
            cut(i, 4);
    }
    cut(text.size(), 0);
    return phrases;
}

// A phrase that opened a sentence with an article or a pronoun continues the line in lower case.
void lowerSentenceStart(std::string& phrase)
{
    constexpr std::array<std::string_view, 7> openers{"The", "A", "An", "It", "Its", "This", "These"};
    const auto space = phrase.find(' ');
    const auto first = std::string_view(phrase).substr(0, space);
    if (std::ranges::find(openers, first) != openers.end())
        phrase[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(phrase[0])));
}

// Whether a phrase names an instrument other than `instrument`, or vocals.
bool namesOtherParts(const Vocabulary& vocabulary, std::string_view phrase, std::string_view instrument)
{
    const auto reading = vocabulary.read(phrase, instrument);
    if (!reading.vocals.empty())
        return true;
    return std::ranges::any_of(reading.instruments, [instrument](const InstrumentMention& mention)
                               { return mention.instrument != instrument; });
}
} // namespace

std::string framePolishInput(std::string_view caption, std::string_view instrumentLabel)
{
    return std::string(instrumentLabel) + " part only, no other instruments: " + std::string(trimmed(caption));
}

std::string keepPart(const Vocabulary& vocabulary, std::string_view rewrite, std::string_view instrument)
{
    std::string kept;
    for (const auto phrase : phrasesOf(rewrite))
    {
        if (namesOtherParts(vocabulary, phrase, instrument))
            continue;
        std::string words(phrase);
        if (!kept.empty())
        {
            kept += ", ";
            lowerSentenceStart(words); // "…, the track is driven by …", not "…, The track …"
        }
        kept += words;
    }
    return kept;
}
} // namespace sideman::engine
