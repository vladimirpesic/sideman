#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace sideman
{
// An instrument and the words of a track's name that choose it (vocabulary.json, track_keywords).
struct TrackKeywords
{
    std::string_view instrument; // the instrument's id, e.g. "bass"
    std::span<const std::string_view> keywords;
};

// The vocabulary's track keywords, built into the plugin (cmake/TrackKeywords.cmake).
[[nodiscard]] std::span<const TrackKeywords> trackKeywords() noexcept;

// The instrument a track's name names (UX_SPEC §6.6): the one whose keyword is a whole word of the name, ignoring case,
// when exactly one instrument's is. Words are runs of letters, so "Gtr 2", "Bass_DI" and "Keys1" name an instrument
// and "Bassline" does not; keywords of two instruments ("Synth Bass") name none.
[[nodiscard]] std::optional<std::string> instrumentForTrackName(std::string_view name);
} // namespace sideman
