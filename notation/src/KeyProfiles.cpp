#include "KeyProfiles.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace sideman::notation
{
namespace
{
struct ProfilePair
{
    PitchClassProfile major;
    PitchClassProfile minor;
};

// Krumhansl & Kessler (1982), "Tracing the dynamic changes in perceived tonal organization in a spatial
// representation of musical keys", Psychological Review 89: probe-tone ratings.
constexpr ProfilePair krumhanslKessler{
    .major = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88},
    .minor = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17}};

// Temperley (2007), "Music and Probability", MIT Press: pitch-class distributions of the Kostka–Payne corpus.
constexpr ProfilePair temperley{
    .major = {0.748, 0.060, 0.488, 0.082, 0.670, 0.460, 0.096, 0.715, 0.104, 0.366, 0.057, 0.400},
    .minor = {0.712, 0.084, 0.474, 0.618, 0.049, 0.460, 0.105, 0.747, 0.404, 0.067, 0.133, 0.330}};

// Albrecht & Shanahan (2013), "The use of large corpora to train a new type of key-finding algorithm", Music
// Perception 31: pitch-class distributions of their training corpus (as tabulated by Nápoles López et al.'s
// justkeydding, keyprofile.cc, "albrecht_shanahan1").
constexpr ProfilePair albrechtShanahan{
    .major = {0.238, 0.006, 0.111, 0.006, 0.137, 0.094, 0.016, 0.214, 0.009, 0.080, 0.008, 0.081},
    .minor = {0.220, 0.006, 0.104, 0.123, 0.019, 0.103, 0.012, 0.214, 0.062, 0.022, 0.061, 0.052}};

const ProfilePair& profiles(KeyProfileSet set)
{
    switch (set)
    {
    case KeyProfileSet::temperley:
        return temperley;
    case KeyProfileSet::albrechtShanahan:
        return albrechtShanahan;
    case KeyProfileSet::krumhanslKessler:
        break;
    }
    return krumhanslKessler;
}

constexpr std::array<const char*, 12> majorNames{"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
constexpr std::array<const char*, 12> minorNames{"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};

int wrap(int pitchClass)
{
    return ((pitchClass % 12) + 12) % 12;
}

// The bass template: the tonic, and the fifth half as strong.
PitchClassProfile tonicAndFifth(int tonic)
{
    PitchClassProfile bass{};
    bass[static_cast<std::size_t>(wrap(tonic))] = 1.0;
    bass[static_cast<std::size_t>(wrap(tonic + 7))] = 0.5;
    return bass;
}
} // namespace

std::string keyName(Key key)
{
    const auto index = static_cast<std::size_t>(wrap(key.tonic));
    return std::string(key.minor ? minorNames[index] : majorNames[index]) + (key.minor ? " minor" : " major");
}

std::optional<Key> parseKey(std::string_view name)
{
    constexpr std::array<int, 7> naturals{9, 11, 0, 2, 4, 5, 7}; // A B C D E F G
    if (name.size() < 7 || name.front() < 'A' || name.front() > 'G')
        return std::nullopt;
    int tonic = naturals[static_cast<std::size_t>(name.front() - 'A')];
    auto rest = name.substr(1);
    if (rest.front() == '#' || rest.front() == 'b')
    {
        tonic += rest.front() == '#' ? 1 : -1;
        rest.remove_prefix(1);
    }
    if (rest == " major")
        return Key{.tonic = wrap(tonic), .minor = false};
    if (rest == " minor")
        return Key{.tonic = wrap(tonic), .minor = true};
    return std::nullopt;
}

PitchClassProfile keyTemplate(KeyProfileSet set, Key key)
{
    const auto& source = key.minor ? profiles(set).minor : profiles(set).major;
    PitchClassProfile rotated{};
    for (int degree = 0; degree < 12; ++degree)
        rotated[static_cast<std::size_t>(wrap(key.tonic + degree))] = source[static_cast<std::size_t>(degree)];
    return rotated;
}

double pearson(const PitchClassProfile& a, const PitchClassProfile& b)
{
    const double meanA = std::accumulate(a.begin(), a.end(), 0.0) / 12.0;
    const double meanB = std::accumulate(b.begin(), b.end(), 0.0) / 12.0;
    double covariance = 0.0;
    double varianceA = 0.0;
    double varianceB = 0.0;
    for (std::size_t i = 0; i < 12; ++i)
    {
        covariance += (a[i] - meanA) * (b[i] - meanB);
        varianceA += (a[i] - meanA) * (a[i] - meanA);
        varianceB += (b[i] - meanB) * (b[i] - meanB);
    }
    if (varianceA <= 0.0 || varianceB <= 0.0)
        return 0.0;
    return covariance / std::sqrt(varianceA * varianceB);
}

KeyRanking rankKeys(const PitchClassProfile& profile, const PitchClassProfile* bass, KeyProfileSet set,
                    double bassWeight)
{
    KeyRanking ranking;
    std::size_t index = 0;
    for (const bool minor : {false, true})
    {
        for (int tonic = 0; tonic < 12; ++tonic)
        {
            const Key key{.tonic = tonic, .minor = minor};
            double score = pearson(profile, keyTemplate(set, key));
            if (bass != nullptr)
                score += bassWeight * pearson(*bass, tonicAndFifth(tonic));
            ranking.candidates[index++] = KeyCandidate{.key = key, .score = score};
        }
    }
    std::ranges::stable_sort(ranking.candidates,
                             [](const KeyCandidate& a, const KeyCandidate& b) { return a.score > b.score; });
    const double margin = ranking.candidates[0].score - ranking.candidates[1].score;
    ranking.confidence = std::clamp(margin / fullConfidenceMargin, 0.0, 1.0);
    return ranking;
}

double mirexScore(Key estimated, Key truth)
{
    if (estimated == truth)
        return 1.0;
    const int interval = wrap(estimated.tonic - truth.tonic);
    if (estimated.minor == truth.minor && (interval == 7 || interval == 5))
        return 0.5;
    // Relative keys: a major key and the minor key a minor third below it share their notes.
    if (!truth.minor && estimated.minor && interval == 9)
        return 0.3;
    if (truth.minor && !estimated.minor && interval == 3)
        return 0.3;
    if (estimated.tonic == truth.tonic)
        return 0.2;
    return 0.0;
}
} // namespace sideman::notation
