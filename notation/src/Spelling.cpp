#include "Spelling.h"

#include <array>
#include <string_view>

namespace sideman::notation
{
namespace
{
constexpr std::array<char, 7> letters{'C', 'D', 'E', 'F', 'G', 'A', 'B'};
constexpr std::array<int, 7> naturalPitchClasses{0, 2, 4, 5, 7, 9, 11};
// Key signatures by tonic pitch class (C first), as keyName() spells the keys.
constexpr std::array<int, 12> majorFifths{0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
constexpr std::array<int, 12> minorFifths{-3, 4, -1, -6, 1, -4, 3, -2, 5, 0, -5, 2};
constexpr std::string_view sharpOrder = "FCGDAEB";
constexpr std::string_view flatOrder = "BEADGCF";

int wrap(int value, int modulus)
{
    return ((value % modulus) + modulus) % modulus;
}

std::size_t letterIndex(char step)
{
    for (std::size_t i = 0; i < letters.size(); ++i)
    {
        if (letters[i] == step)
            return i;
    }
    return 0;
}

// The tonic's letter: the key's name starts with it.
std::size_t tonicLetter(Key key)
{
    return letterIndex(keyName(key).front());
}
} // namespace

int fifthsOf(Key key)
{
    const auto index = static_cast<std::size_t>(wrap(key.tonic, 12));
    return key.minor ? minorFifths[index] : majorFifths[index];
}

int signatureAlter(char step, std::optional<Key> key)
{
    if (!key)
        return 0;
    const int fifths = fifthsOf(*key);
    if (fifths > 0 && sharpOrder.substr(0, static_cast<std::size_t>(fifths)).find(step) != std::string_view::npos)
        return 1;
    if (fifths < 0 && flatOrder.substr(0, static_cast<std::size_t>(-fifths)).find(step) != std::string_view::npos)
        return -1;
    return 0;
}

Spelling spell(int pitch, std::optional<Key> key)
{
    const int pitchClass = wrap(pitch, 12);
    const auto spelled = [pitch](std::size_t letter, int alter)
    {
        return Spelling{.step = letters[letter], .alter = alter, .octave = ((pitch - alter) / 12) - 1};
    };
    // Diatonic: the letter whose key-signature alteration gives this pitch class.
    for (std::size_t letter = 0; letter < letters.size(); ++letter)
    {
        const int alter = signatureAlter(letters[letter], key);
        if (wrap(naturalPitchClasses[letter] + alter, 12) == pitchClass)
            return spelled(letter, alter);
    }
    // Minor keys: the raised 6th and 7th degrees keep the scale's letters.
    if (key && key->minor)
    {
        for (const std::size_t degree : {5U, 6U})
        {
            const auto letter = (tonicLetter(*key) + degree) % letters.size();
            const int alter = signatureAlter(letters[letter], key) + 1;
            if (wrap(naturalPitchClasses[letter] + alter, 12) == pitchClass)
                return spelled(letter, alter);
        }
    }
    // Chromatic: a natural when one fits, else sharps (sharp keys and C major) or flats (flat keys).
    for (std::size_t letter = 0; letter < letters.size(); ++letter)
    {
        if (naturalPitchClasses[letter] == pitchClass)
            return spelled(letter, 0);
    }
    const int preferred = key && fifthsOf(*key) < 0 ? -1 : 1;
    for (std::size_t letter = 0; letter < letters.size(); ++letter)
    {
        if (wrap(naturalPitchClasses[letter] + preferred, 12) == pitchClass)
            return spelled(letter, preferred);
    }
    return spelled(0, 0);
}
} // namespace sideman::notation
