#pragma once

#include "KeyProfiles.h"

#include <optional>

namespace sideman::notation
{
// The key signature of a key, as fifths: sharps positive, flats negative; spelled as keyName() spells the key.
int fifthsOf(Key key);

// A pitch as a score writes it: a letter (C … B), an alteration in semitones and an octave (scientific: middle C is
// C4).
struct Spelling
{
    char step = 'C';
    int alter = 0;
    int octave = 4;

    friend bool operator==(const Spelling&, const Spelling&) = default;
};

// How `pitch` is spelled in `key` (plan §8.10.5): diatonic notes follow the key signature; chromatic notes take a
// natural when one fits, else sharps in sharp keys and C major and flats in flat keys; minor keys spell their raised
// 6th and 7th degrees from the scale's letters (D minor: B♮, C♯). Without a key, as in C major.
Spelling spell(int pitch, std::optional<Key> key);

// The alteration the key signature gives a letter.
int signatureAlter(char step, std::optional<Key> key);
} // namespace sideman::notation
