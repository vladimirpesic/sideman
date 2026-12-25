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

namespace
{
// Words, runs of spaces and commas, in order.
juce::StringArray tokensOf(const juce::String& text)
{
    juce::StringArray tokens;
    juce::String current;
    const auto flush = [&tokens, &current]
    {
        if (current.isNotEmpty())
            tokens.add(current);
        current.clear();
    };
    for (auto it = text.getCharPointer(); !it.isEmpty(); ++it)
    {
        const auto c = *it;
        const bool space = juce::CharacterFunctions::isWhitespace(c);
        if (c == ',')
        {
            flush();
            tokens.add(",");
            continue;
        }
        if (current.isNotEmpty() && space != juce::CharacterFunctions::isWhitespace(current[0]))
            flush();
        current << juce::String::charToString(c);
    }
    flush();
    return tokens;
}
} // namespace

namespace
{
// Changes next to each other read as one: between two kept words, the words struck through come first and then the
// words that replace them ("~~fingerstyle electric bass~~ An explosive fusion" rather than word by word). Spaces kept
// between changed words belong to both sides.
std::vector<Change> grouped(const std::vector<Change>& raw)
{
    std::vector<Change> result;
    std::size_t k = 0;
    while (k < raw.size())
    {
        if (raw[k].kind == Change::Kind::same)
        {
            result.push_back(raw[k++]);
            continue;
        }
        juce::String removed;
        juce::String added;
        for (; k < raw.size(); ++k)
        {
            const auto& change = raw[k];
            const bool spaceBetweenChanges = change.kind == Change::Kind::same && change.text.trim().isEmpty()
                                             && k + 1 < raw.size() && raw[k + 1].kind != Change::Kind::same;
            if (change.kind == Change::Kind::same && !spaceBetweenChanges)
                break;
            if (change.kind != Change::Kind::added)
                removed += change.text;
            if (change.kind != Change::Kind::removed)
                added += change.text;
        }
        if (removed.isNotEmpty())
            result.push_back({.kind = Change::Kind::removed, .text = removed});
        if (added.isNotEmpty())
            result.push_back({.kind = Change::Kind::added, .text = added});
    }
    return result;
}
} // namespace

std::vector<Change> changes(const juce::String& before, const juce::String& after)
{
    const auto a = tokensOf(before);
    const auto b = tokensOf(after);
    const auto rows = static_cast<std::size_t>(a.size()) + 1;
    const auto columns = static_cast<std::size_t>(b.size()) + 1;
    // The longest common run of tokens, from the end (a description has at most 400 characters).
    std::vector<int> common(rows * columns, 0);
    const auto at = [columns](std::size_t i, std::size_t j)
    {
        return (i * columns) + j;
    };
    for (auto i = rows - 1; i-- > 0;)
    {
        for (auto j = columns - 1; j-- > 0;)
            common[at(i, j)] = a[static_cast<int>(i)] == b[static_cast<int>(j)]
                                   ? common[at(i + 1, j + 1)] + 1
                                   : std::max(common[at(i + 1, j)], common[at(i, j + 1)]);
    }
    std::vector<Change> result;
    const auto push = [&result](Change::Kind kind, const juce::String& text)
    {
        if (!result.empty() && result.back().kind == kind)
            result.back().text += text;
        else
            result.push_back({.kind = kind, .text = text});
    };
    std::size_t i = 0;
    std::size_t j = 0;
    while (i + 1 < rows && j + 1 < columns)
    {
        if (a[static_cast<int>(i)] == b[static_cast<int>(j)])
        {
            push(Change::Kind::same, a[static_cast<int>(i)]);
            ++i;
            ++j;
        }
        else if (common[at(i + 1, j)] >= common[at(i, j + 1)])
        {
            push(Change::Kind::removed, a[static_cast<int>(i++)]);
        }
        else
        {
            push(Change::Kind::added, b[static_cast<int>(j++)]);
        }
    }
    for (; i + 1 < rows; ++i)
        push(Change::Kind::removed, a[static_cast<int>(i)]);
    for (; j + 1 < columns; ++j)
        push(Change::Kind::added, b[static_cast<int>(j)]);
    return grouped(result);
}
} // namespace sideman::description
