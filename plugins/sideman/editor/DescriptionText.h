#pragma once

#include <juce_core/juce_core.h>

#include <string>
#include <vector>

namespace sideman::description
{
// A comma-separated phrase of a description and where it is, in characters (UX_SPEC §6.7).
struct Segment
{
    juce::String text;
    int start = 0;
    int end = 0;
};

// The description's non-empty phrases, trimmed, in order.
std::vector<Segment> segments(const juce::String& text);

// Where `phrase` first occurs in `text` as whole words, ignoring case (a word's characters are letters, digits, '_' and
// '-'), or an empty range at 0.
juce::Range<int> find(const juce::String& text, const juce::String& phrase);

[[nodiscard]] bool contains(const juce::String& text, const juce::String& phrase);

// The phrases joined by ", ": spaces collapsed, empty phrases and stray commas dropped.
juce::String tidy(const juce::String& text);

// The text without `phrase` (its first whole-word occurrence), tidied.
juce::String remove(const juce::String& text, const juce::String& phrase);

// The text with `phrase` (its first whole-word occurrence) replaced by `replacement`, tidied.
juce::String replace(const juce::String& text, const juce::String& phrase, const juce::String& replacement);

// The text with `phrase` added as its phrase number `slot` (at the end when `slot` is past the last), tidied.
juce::String insert(const juce::String& text, const juce::String& phrase, int slot);

// The number of the phrase of `text` that is `phrase` (ignoring case), or the number of phrases.
int slotOf(const juce::String& text, const juce::String& phrase);

// One of the three variations of a description (UX_SPEC §6.7, D4): its phrases, each marked when it changed.
struct VariationPhrase
{
    juce::String phrase;
    std::string dimension;
    bool changed = false;
};

struct ChipView
{
    juce::String phrase;
    std::string dimension;
    std::vector<std::string> alternatives;
};

// Up to three different variations of the chips that are on: one chip changed to one of its alternatives, another
// chip changed, then two chips changed at once (a third alternative when only one chip has any); none when no chip has
// an alternative.
std::vector<std::vector<VariationPhrase>> variations(const std::vector<ChipView>& chips);

// A polished description shown as changes (UX_SPEC §6.7): the words of `before` and `after` in order, each kept,
// removed (struck through) or added (underlined); spaces and commas are parts of their own.
struct Change
{
    enum class Kind
    {
        same,
        removed,
        added,
    };

    Kind kind = Kind::same;
    juce::String text;
};

std::vector<Change> changes(const juce::String& before, const juce::String& after);
} // namespace sideman::description
