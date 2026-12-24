#pragma once

#include "common/Result.h"
#include "prompts/Vocabulary.h"

#include <array>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sideman::engine
{
// Characters [begin, end) of a description, counted as the editor counts them (Unicode code points).
struct CharacterSpan
{
    std::size_t begin = 0;
    std::size_t end = 0;
};

// A one-click fix offered with a hint (UX_SPEC §7.4).
struct HintFix
{
    std::string kind;                       // remove, replace, switch_instrument, remove_other, add
    std::string text;                       // the button's label
    std::optional<std::string> replacement; // replace: the text that takes the hint's place
    std::optional<std::string> instrument;  // switch_instrument: the instrument to switch to
    std::optional<std::string> dimension;   // add: the menu to open
    std::optional<CharacterSpan> span;      // remove_other: the words to remove
};

struct Hint
{
    std::string id;       // the copy id, "hint.g1" …
    std::string rule;     // "G1" … "G8"
    std::string severity; // "warning" or "tip"
    std::string message;
    CharacterSpan span; // the text the hint is about (the whole description for G6 and G7)
    std::vector<HintFix> fixes;
};

// A phrase of the description that the editor shows as a chip (UX_SPEC §6.7): a comma-separated phrase of at most
// five words whose dimension Sideman recognises (the instrument's menu phrases first, then the vocabulary).
struct ChipPhrase
{
    std::string phrase;
    Dimension dimension = Dimension::sound;
    CharacterSpan span;
};

struct DescriptionCheck
{
    std::array<bool, 4> coverage{}; // sound, playing, feel, style
    std::vector<Hint> hints;        // warnings first, then by rule and position
    std::vector<ChipPhrase> chips;  // in the order of the text
};

struct CheckRequest
{
    std::string instrument;
    std::string caption;
    std::optional<double> hostBpm; // the project's tempo (rule G5 needs it)
};

// engine/prompts/guidance.json (task P5.5): the description check of plan §6.9 (rules G1–G8 through the vocabulary,
// relation phrases exempt from G2 and G3) and the "How to describe a part" guide of §6.8. Error "invalid_guidance".
class Guidance
{
public:
    static Result<Guidance> parse(std::string_view text);
    static const Result<Guidance>& embedded();

    [[nodiscard]] DescriptionCheck check(const Vocabulary& vocabulary, const CheckRequest& request) const;
    // The guide for one instrument: ghost text, the four dimensions with examples, the menus with their tooltips,
    // what works well and what to avoid, and two vague → specific examples (prompts-guide-result.json).
    [[nodiscard]] std::string guideJson(const Vocabulary& vocabulary, std::string_view instrument) const;

private:
    struct FixCopy
    {
        std::string kind;
        std::string text;
        std::optional<std::string> replacement;
    };

    struct HintCopy
    {
        std::string id;
        std::string rule;
        std::string severity;
        std::string message;
        std::vector<FixCopy> fixes;
    };

    using Values = std::map<std::string, std::string, std::less<>>;

    // The work of one check: the text, its reading and the hints found so far.
    struct Pass
    {
        const Vocabulary* vocabulary = nullptr;
        const CheckRequest* request = nullptr;
        Reading reading;
        std::vector<Word> words;
        std::vector<Hint> hints;
    };

    [[nodiscard]] Hint hint(const Pass& pass, std::string_view id, std::size_t begin, std::size_t end,
                            const Values& values) const;
    void checkProjectFields(Pass& pass) const;    // G1
    void checkVocals(Pass& pass) const;           // G2
    void checkOtherInstruments(Pass& pass) const; // G3
    void checkOpposites(Pass& pass) const;        // G4
    void checkTempoWords(Pass& pass) const;       // G5
    void checkBalance(Pass& pass) const;          // G6, G7
    void checkNegations(Pass& pass) const;        // G8
    [[nodiscard]] std::string partName(std::string_view instrument) const;

    std::vector<HintCopy> copies;
    std::vector<std::regex> projectFieldPatterns;
    std::vector<std::string> slowWords;
    std::vector<std::string> fastWords;
    double slowFromBpm = 140.0;
    double fastUntilBpm = 80.0;
    std::size_t minDimensions = 2;
    std::size_t maxPhrases = 12;
    std::size_t maxWords = 40;
    std::vector<std::string> changeWords;
    bool negationsEnabled = true;
    std::vector<std::string> negations;
    std::map<std::string, std::string, std::less<>> partNames;
    std::vector<std::string> worksWell;
    std::vector<std::string> avoid;
    std::map<std::string, std::vector<std::pair<std::string, std::string>>, std::less<>> examples;
};

// {coverage, hints, chips} as in prompts-check-result.json.
std::string checkJson(const DescriptionCheck& result);
} // namespace sideman::engine
