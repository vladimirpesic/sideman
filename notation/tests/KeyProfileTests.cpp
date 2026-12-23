// T1 tests of the key-profile matcher (task P4.6, plan §8.11): key names in the request form, the published profile
// sets, ranking with the bass term, confidence and the MIREX score.

#include "KeyProfiles.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace sideman::notation;

namespace
{
// A profile that sounds exactly the given pitch classes, the first one (the tonic) twice as often.
PitchClassProfile chordProfile(std::initializer_list<int> pitchClasses)
{
    PitchClassProfile profile{};
    bool first = true;
    for (const int pc : pitchClasses)
    {
        profile[static_cast<std::size_t>(pc % 12)] += first ? 2.0 : 1.0;
        first = false;
    }
    return profile;
}

// The notes of a key's scale (natural minor with a raised seventh for minor), the tonic and fifth stronger.
PitchClassProfile scaleProfile(Key key)
{
    const std::initializer_list<int> major{0, 2, 4, 5, 7, 9, 11};
    const std::initializer_list<int> minor{0, 2, 3, 5, 7, 8, 11};
    PitchClassProfile profile{};
    for (const int degree : key.minor ? minor : major)
        profile[static_cast<std::size_t>((key.tonic + degree) % 12)] = 1.0;
    profile[static_cast<std::size_t>(key.tonic)] = 3.0;
    profile[static_cast<std::size_t>((key.tonic + 7) % 12)] = 2.0;
    profile[static_cast<std::size_t>((key.tonic + (key.minor ? 3 : 4)) % 12)] = 1.5;
    return profile;
}

// How many of the 24 keys have distinct names that read back as the same key.
std::size_t distinctRoundTrips()
{
    std::set<std::string> names;
    for (const bool minor : {false, true})
    {
        for (int tonic = 0; tonic < 12; ++tonic)
        {
            const Key key{.tonic = tonic, .minor = minor};
            if (parseKey(keyName(key)) == key)
                names.insert(keyName(key));
        }
    }
    return names.size();
}

// The best key of every key's scale under `set`, counting those found.
int keysFoundFromScales(KeyProfileSet set)
{
    int found = 0;
    for (const bool minor : {false, true})
    {
        for (int tonic = 0; tonic < 12; ++tonic)
        {
            const Key key{.tonic = tonic, .minor = minor};
            const auto ranking = rankKeys(scaleProfile(key), nullptr, set, 0.0);
            UNSCOPED_INFO(keyName(key) << " → " << keyName(ranking.candidates[0].key));
            found += (ranking.candidates[0].key == key && ranking.confidence > 0.0) ? 1 : 0;
        }
    }
    return found;
}
} // namespace

TEST_CASE("Keys are named as requests name them, and read back in either spelling", "[keys]")
{
    const std::vector<std::pair<Key, const char*>> names{
        {{.tonic = 0, .minor = false}, "C major"},  {{.tonic = 10, .minor = false}, "Bb major"},
        {{.tonic = 6, .minor = false}, "F# major"}, {{.tonic = 6, .minor = true}, "F# minor"},
        {{.tonic = 3, .minor = true}, "Eb minor"},  {{.tonic = 8, .minor = true}, "G# minor"},
        {{.tonic = 1, .minor = false}, "Db major"}};
    for (const auto& [key, name] : names)
        CHECK(keyName(key) == name);
    CHECK(distinctRoundTrips() == 24);
    const std::vector<std::pair<const char*, Key>> spellings{{"A# minor", {.tonic = 10, .minor = true}},
                                                             {"Cb major", {.tonic = 11, .minor = false}},
                                                             {"B# major", {.tonic = 0, .minor = false}}};
    for (const auto& [name, key] : spellings)
        CHECK(parseKey(name) == key);
    for (const auto* invalid : {"", "H major", "C dorian", "c major", "C#minor", "C  major", "Cx major"})
        CHECK_FALSE(parseKey(invalid).has_value());
}

TEST_CASE("Templates are the published profiles rotated to the tonic", "[keys]")
{
    const auto cMajor = keyTemplate(KeyProfileSet::krumhanslKessler, {.tonic = 0, .minor = false});
    CHECK(cMajor[0] == 6.35);
    CHECK(cMajor[7] == 5.19);
    const auto dMinor = keyTemplate(KeyProfileSet::temperley, {.tonic = 2, .minor = true});
    CHECK(dMinor[2] == 0.712); // tonic
    CHECK(dMinor[5] == 0.618); // minor third
    CHECK(dMinor[9] == 0.747); // fifth
    const auto aMajor = keyTemplate(KeyProfileSet::albrechtShanahan, {.tonic = 9, .minor = false});
    CHECK(aMajor[9] == 0.238);
    CHECK(aMajor[4] == 0.214);
}

TEST_CASE("Pearson correlation of profiles", "[keys]")
{
    const PitchClassProfile a{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    PitchClassProfile b{};
    for (std::size_t i = 0; i < 12; ++i)
        b[i] = (3.0 * a[i]) + 1.0;
    CHECK(std::abs(pearson(a, b) - 1.0) < 1e-12);
    PitchClassProfile reversed{};
    for (std::size_t i = 0; i < 12; ++i)
        reversed[i] = -a[i];
    CHECK(std::abs(pearson(a, reversed) + 1.0) < 1e-12);
    CHECK(pearson(a, PitchClassProfile{}) == 0.0); // a constant profile correlates with nothing
}

TEST_CASE("Every set finds every key from its scale", "[keys]")
{
    for (const auto set : {KeyProfileSet::krumhanslKessler, KeyProfileSet::temperley, KeyProfileSet::albrechtShanahan})
        CHECK(keysFoundFromScales(set) == 24);
}

TEST_CASE("The bass decides between a major key and its relative minor", "[keys]")
{
    // The notes of C major and A minor alike; only the bass tells them apart.
    const auto shared = chordProfile({0, 2, 4, 5, 7, 9, 11});
    PitchClassProfile bassOnA{};
    bassOnA[9] = 1.0;
    bassOnA[4] = 0.5;
    const auto withBass = rankKeys(shared, &bassOnA, KeyProfileSet::temperley, 0.5);
    CHECK(withBass.candidates[0].key == Key{.tonic = 9, .minor = true});
    PitchClassProfile bassOnC{};
    bassOnC[0] = 1.0;
    bassOnC[7] = 0.5;
    const auto other = rankKeys(shared, &bassOnC, KeyProfileSet::temperley, 0.5);
    CHECK(other.candidates[0].key == Key{.tonic = 0, .minor = false});
}

TEST_CASE("Confidence is the margin between the best two keys", "[keys]")
{
    const auto flat =
        rankKeys(PitchClassProfile{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, nullptr, KeyProfileSet::krumhanslKessler, 0.0);
    CHECK(flat.confidence == 0.0); // nothing to choose between
    const auto clear =
        rankKeys(scaleProfile({.tonic = 7, .minor = false}), nullptr, KeyProfileSet::krumhanslKessler, 0.0);
    CHECK(std::abs(clear.confidence
                   - std::min(1.0, (clear.candidates[0].score - clear.candidates[1].score) / fullConfidenceMargin))
          < 1e-12);
}

TEST_CASE("The MIREX score weighs near misses", "[keys]")
{
    const Key cMajor{.tonic = 0, .minor = false};
    const Key aMinor{.tonic = 9, .minor = true};
    CHECK(mirexScore(cMajor, cMajor) == 1.0);
    CHECK(mirexScore({.tonic = 7, .minor = false}, cMajor) == 0.5); // a fifth above
    CHECK(mirexScore({.tonic = 5, .minor = false}, cMajor) == 0.5); // a fifth below
    CHECK(mirexScore(aMinor, cMajor) == 0.3);                       // relative minor
    CHECK(mirexScore(cMajor, aMinor) == 0.3);                       // relative major
    CHECK(mirexScore({.tonic = 0, .minor = true}, cMajor) == 0.2);  // parallel
    CHECK(mirexScore({.tonic = 2, .minor = false}, cMajor) == 0.0);
    CHECK(mirexScore({.tonic = 4, .minor = true}, aMinor) == 0.5); // E minor for A minor
}
