#pragma once

#include "common/Result.h"

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sideman::engine
{
// The dimensions of a description (plan §6.8): what the part sounds like, how it is played, how it feels, its style,
// and how it develops.
enum class Dimension
{
    sound,
    playing,
    feel,
    style,
    shape,
};

std::string_view toString(Dimension dimension) noexcept;

// Bytes [begin, end) of the text that was read.
struct TextSpan
{
    std::size_t begin = 0;
    std::size_t end = 0;
};

// A text's words with their byte positions, lowercased: letters, digits, '&', and '-' or an apostrophe between them;
// bytes of non-ASCII characters count as letters ("cajón").
struct Word
{
    std::string text;
    TextSpan span;
};

std::vector<Word> wordsOf(std::string_view text);

struct TermMatch
{
    std::string term; // the vocabulary's own wording
    Dimension dimension = Dimension::sound;
    TextSpan span;
    bool instrumentSpecific = false; // the term belongs to some instruments only ("fingerstyle electric bass")
};

// A relation phrase (plan §6.9) and the part it ties to: an instrument ("drums" for "locked to the kick") or "vocals".
struct RelationMatch
{
    TextSpan span;
    std::string other;
};

struct InstrumentMention
{
    std::string instrument; // a track name ("bass")
    TextSpan span;
};

// What Sideman reads in a description or a caption.
struct Reading
{
    std::vector<TermMatch> terms;
    std::array<bool, 5> covered{};              // by Dimension; a relation phrase covers playing, a genre style
    std::vector<InstrumentMention> instruments; // instrument words, outside relation phrases and other parts' terms
    std::vector<RelationMatch> relations;       // "locked to the kick", "answering the vocal" (plan §6.9)
    std::vector<TextSpan> vocals;               // vocal and lyric words, outside relation phrases
    std::vector<std::string> genres;
    std::vector<std::string> families;
    std::vector<std::string> moods;
    std::optional<std::string> energy; // "low", "medium", "high"
};

// engine/prompts/vocabulary.json (task P5.1): the words of descriptions by dimension, the instruments' words, genres
// and their families, moods, energy, relation phrases, opposites, vocal words, chip menus and the General MIDI
// programs for notes. Matching is on whole words, ignoring case, longest phrase first.
class Vocabulary
{
public:
    struct Chips
    {
        std::vector<std::string> sound;
        std::vector<std::string> playing;
        std::vector<std::string> feel;
        std::vector<std::string> style;
        std::string ghostText;
        std::string example;
    };

    // Error "invalid_vocabulary" when the text is not valid against vocabulary.schema.json.
    static Result<Vocabulary> parse(std::string_view text);
    static const Result<Vocabulary>& embedded();

    // Reads a description for `instrument` (terms for other instruments only are not counted), or any text with an
    // empty instrument (all terms count).
    [[nodiscard]] Reading read(std::string_view text, std::string_view instrument = {}) const;

    [[nodiscard]] const Chips* chips(std::string_view instrument) const;
    // The one-line explanation of a menu phrase ("Quiet in-between hits that add groove."), if it has one.
    [[nodiscard]] std::optional<std::string> tooltip(std::string_view phrase) const;

    [[nodiscard]] const std::vector<std::pair<std::string, std::string>>& opposites() const noexcept { return opposed; }

    [[nodiscard]] std::string instrumentLabel(std::string_view instrument) const;
    // The General MIDI program for a take of `instrument` described by `caption` (plan §8.10.4); nothing for drums
    // and other unpitched parts.
    [[nodiscard]] std::optional<int> gmProgram(std::string_view instrument, std::string_view caption) const;

private:
    struct Phrase
    {
        std::vector<std::string> words;
        enum class Kind
        {
            term,
            instrument,
            genre,
            mood,
            energy,
            vocal,
        } kind = Kind::term;
        std::string value; // term text, instrument id, genre, mood or energy level
        Dimension dimension = Dimension::sound;
        std::vector<std::string> instruments; // a term's instruments (empty: all)

        static Phrase of(Kind kind, std::string value, Dimension dimension = Dimension::sound,
                         std::vector<std::string> instruments = {})
        {
            return Phrase{.words = {},
                          .kind = kind,
                          .value = std::move(value),
                          .dimension = dimension,
                          .instruments = std::move(instruments)};
        }

        // Do the text's words from `at` on begin with this phrase?
        [[nodiscard]] bool matchesAt(const std::vector<Word>& text, std::size_t at) const;
    };

    struct PhraseMatch
    {
        TextSpan span;
        bool inRelation = false;
    };

    // The spans of terms and genres with the instruments they belong to (genres: none).
    using Owners = std::vector<std::pair<TextSpan, const std::vector<std::string>*>>;

    // What a reading found besides its terms, kept until the outermost terms are known.
    struct Found
    {
        Owners owners;
        std::vector<std::pair<TextSpan, const std::string*>> genres;
    };

    void add(const std::string& text, Phrase phrase);
    std::vector<bool> findRelations(const std::vector<Word>& words, Reading& reading) const;
    static void apply(const Phrase& phrase, const PhraseMatch& match, std::string_view instrument, Reading& reading,
                      Found& found);

    static const std::vector<std::string> noInstruments;

    std::map<std::string, std::vector<Phrase>, std::less<>> byFirstWord; // longest first
    std::vector<std::vector<std::string>> relationPatterns;              // words, "{other}" where the part goes
    std::map<std::string, std::vector<std::string>, std::less<>> genreFamilies;
    std::vector<std::pair<std::string, std::string>> opposed;
    std::map<std::string, Chips, std::less<>> chipMenus;
    std::map<std::string, std::string, std::less<>> instrumentLabels;
    std::map<std::string, std::string, std::less<>> tooltips;

    struct Program
    {
        std::string instrument;
        std::vector<std::string> keywords;
        int program = 0;
    };

    std::vector<Program> programs;
    std::map<std::string, int, std::less<>> programDefaults;
};
} // namespace sideman::engine
