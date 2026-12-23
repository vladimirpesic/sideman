#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace sideman::notation
{
// Weights of the twelve pitch classes, C first.
using PitchClassProfile = std::array<double, 12>;

// A major or minor key (the keys the generator supports, plan §4): its tonic as a pitch class, C = 0.
struct Key
{
    int tonic = 0;
    bool minor = false;

    friend bool operator==(const Key&, const Key&) = default;
};

// The key in the request form of plan §6.7 ("F# minor", "Bb major"), spelled as key signatures usually are: flats for
// F, Bb, Eb, Ab and Db major and for D, G, C, F and Bb minor, sharps otherwise (F# major, and C#, F#, G# minor).
std::string keyName(Key key);

// A key in that form, with either spelling ("A# minor" = "Bb minor"); nothing for anything else.
std::optional<Key> parseKey(std::string_view name);

// Published key profiles (plan §8.11): templates of how often each scale degree sounds in a key.
enum class KeyProfileSet
{
    krumhanslKessler, // Krumhansl & Kessler 1982, probe-tone ratings
    temperley,        // Temperley 2007, Kostka–Payne corpus
    albrechtShanahan, // Albrecht & Shanahan 2013, corpus of art music
};

// The profile of `key` in a set, rotated to its tonic.
PitchClassProfile keyTemplate(KeyProfileSet set, Key key);

// Pearson correlation; 0 when either profile is constant.
double pearson(const PitchClassProfile& a, const PitchClassProfile& b);

struct KeyCandidate
{
    Key key;
    double score = 0.0;
};

// The 24 keys ranked for a profile, best first (plan §8.11 matching): each key scores the correlation of the profile
// with its template, plus `bassWeight` times the correlation of the bass profile (when given) with a template of the
// key's tonic and fifth. `confidence` is the margin between the best and the second score, mapped to 0–1.
struct KeyRanking
{
    std::array<KeyCandidate, 24> candidates;
    double confidence = 0.0;
};

KeyRanking rankKeys(const PitchClassProfile& profile, const PitchClassProfile* bass, KeyProfileSet set,
                    double bassWeight);

// The margin between the best and the second score that counts as full confidence.
inline constexpr double fullConfidenceMargin = 0.2;

// MIREX weighted key score (plan §8.11): 1 for the right key, 0.5 for a fifth away in the same mode, 0.3 for the
// relative key, 0.2 for the parallel key, 0 otherwise.
double mirexScore(Key estimated, Key truth);
} // namespace sideman::notation
