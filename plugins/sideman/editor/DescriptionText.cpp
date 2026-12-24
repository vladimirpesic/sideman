#include "editor/DescriptionText.h"

#include <algorithm>
#include <map>

namespace sideman::description
{
namespace
{
bool isWordCharacter(juce::juce_wchar c)
{
    return juce::CharacterFunctions::isLetterOrDigit(c) || c == '_' || c == '-';
}

bool isSpace(juce::juce_wchar c)
{
    return c == ' ' || c == '\t';
}

juce::String collapseSpaces(const juce::String& text)
{
    juce::String result;
    result.preallocateBytes(text.getNumBytesAsUTF8());
    bool space = false;
    for (auto it = text.getCharPointer(); !it.isEmpty(); ++it)
    {
        const auto c = *it;
        if (isSpace(c))
        {
            space = true;
            continue;
        }
        if (space && result.isNotEmpty())
            result << ' ';
        space = false;
        result << juce::String::charToString(c);
    }
    return result;
}
} // namespace

std::vector<Segment> segments(const juce::String& text)
{
    std::vector<Segment> result;
    int start = 0;
    const int length = text.length();
    while (start <= length)
    {
        int comma = text.indexOfChar(start, ',');
        if (comma < 0)
            comma = length;
        int begin = start;
        int end = comma;
        while (begin < end && juce::CharacterFunctions::isWhitespace(text[begin]))
            ++begin;
        while (end > begin && juce::CharacterFunctions::isWhitespace(text[end - 1]))
            --end;
        if (end > begin)
            result.push_back({.text = text.substring(begin, end), .start = begin, .end = end});
        start = comma + 1;
    }
    return result;
}

juce::Range<int> find(const juce::String& text, const juce::String& phrase)
{
    const auto needle = phrase.trim().toLowerCase();
    if (needle.isEmpty())
        return {};
    const auto haystack = text.toLowerCase();
    for (int at = haystack.indexOf(needle); at >= 0; at = haystack.indexOf(at + 1, needle))
    {
        const int end = at + needle.length();
        const bool startsWord = at == 0 || !isWordCharacter(haystack[at - 1]);
        const bool endsWord = end >= haystack.length() || !isWordCharacter(haystack[end]);
        if (startsWord && endsWord)
            return {at, end};
    }
    return {};
}

bool contains(const juce::String& text, const juce::String& phrase)
{
    return !find(text, phrase).isEmpty();
}

juce::String tidy(const juce::String& text)
{
    juce::StringArray parts;
    for (const auto& segment : segments(text))
        parts.add(collapseSpaces(segment.text));
    return parts.joinIntoString(", ");
}

juce::String remove(const juce::String& text, const juce::String& phrase)
{
    const auto range = find(text, phrase);
    if (range.isEmpty())
        return tidy(text);
    return tidy(text.replaceSection(range.getStart(), range.getLength(), {}));
}

juce::String replace(const juce::String& text, const juce::String& phrase, const juce::String& replacement)
{
    const auto range = find(text, phrase);
    if (range.isEmpty())
        return tidy(text);
    return tidy(text.replaceSection(range.getStart(), range.getLength(), replacement));
}

juce::String insert(const juce::String& text, const juce::String& phrase, int slot)
{
    juce::StringArray parts;
    for (const auto& segment : segments(text))
        parts.add(segment.text);
    parts.insert(std::clamp(slot, 0, parts.size()), phrase);
    return tidy(parts.joinIntoString(", "));
}

int slotOf(const juce::String& text, const juce::String& phrase)
{
    const auto list = segments(text);
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (list[i].text.equalsIgnoreCase(phrase.trim()))
            return static_cast<int>(i);
    }
    return static_cast<int>(list.size());
}

std::vector<std::vector<VariationPhrase>> variations(const std::vector<ChipView>& chips)
{
    // Each chip's alternatives, without its own phrase.
    std::vector<std::vector<juce::String>> others(chips.size());
    std::vector<std::size_t> usable;
    std::size_t most = 0;
    for (std::size_t i = 0; i < chips.size(); ++i)
    {
        for (const auto& alternative : chips[i].alternatives)
        {
            const auto text = juce::String::fromUTF8(alternative.c_str());
            if (!text.equalsIgnoreCase(chips[i].phrase))
                others[i].push_back(text);
        }
        if (!others[i].empty())
            usable.push_back(i);
        most = std::max(most, others[i].size());
    }
    // Two variations that change one chip each (the chips in turn, then their next alternatives), and a third that
    // changes two chips; with a single chip to change, a third alternative of it.
    using Plan = std::map<std::size_t, juce::String>;
    std::vector<Plan> singles;
    for (std::size_t round = 0; round < most && singles.size() < 3; ++round)
    {
        for (const auto chip : usable)
        {
            if (round < others[chip].size() && singles.size() < 3)
                singles.push_back({{chip, others[chip][round]}});
        }
    }
    std::vector<Plan> plans(singles.begin(),
                            singles.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(2, singles.size())));
    if (usable.size() >= 2)
    {
        const auto first = usable[0];
        const auto second = usable[1];
        plans.push_back(
            {{first, others[first][1 % others[first].size()]}, {second, others[second][1 % others[second].size()]}});
    }
    else if (singles.size() > 2)
    {
        plans.push_back(singles[2]);
    }
    std::vector<std::vector<VariationPhrase>> result;
    for (const auto& plan : plans)
    {
        std::vector<VariationPhrase> phrases;
        phrases.reserve(chips.size());
        for (std::size_t i = 0; i < chips.size(); ++i)
        {
            const auto found = plan.find(i);
            phrases.push_back({.phrase = found != plan.end() ? found->second : chips[i].phrase,
                               .dimension = chips[i].dimension,
                               .changed = found != plan.end()});
        }
        result.push_back(std::move(phrases));
    }
    return result;
}
} // namespace sideman::description
