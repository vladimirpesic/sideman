#pragma once

#include "common/Result.h"
#include "common/TakeStore.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sideman
{
// A take stored inside the project (*Embed takes in project*, plan §8.9): its audio, compressed by the plugin.
struct EmbeddedTake
{
    std::string takeId;
    std::string data; // base64 of the compressed audio

    bool operator==(const EmbeddedTake&) const = default;
};

// What a Sideman instance saves with the project besides its parameters (task P6.4).
struct SessionState
{
    std::string projectId;               // names the kept-takes folder
    std::optional<std::string> songJson; // the captured song's metadata (a JSON object, kept as written)
    std::vector<TakeInfo> takes;
    std::optional<std::string> activeTakeId;
    bool embedTakes = false;
    std::vector<EmbeddedTake> embedded;

    bool operator==(const SessionState&) const = default;
};

// The session part of the plugin state, versioned (plan §12: an integer state version with migrations; version 2
// added each take's notes state in P8.7). A state of a newer version is refused ("state_too_new") so that the plugin
// keeps what it has; a state that cannot be read is "state_corrupt", and recover() saves what can be saved from it.
class StateCodec
{
public:
    static constexpr int currentVersion = 2;

    struct Decoded
    {
        SessionState state;
        int fromVersion = currentVersion;
    };

    struct Recovered
    {
        SessionState state;
        int takesSaved = 0;
        int takesLost = 0;
    };

    [[nodiscard]] static std::string encode(const SessionState& state);
    // Reads a session written by this or an earlier version, migrating it step by step.
    [[nodiscard]] static Result<Decoded> decode(std::string_view text);
    // Whatever can be read from an unreadable session: the project id and every take whose record is complete; a new
    // project id when there is none.
    [[nodiscard]] static Recovered recover(std::string_view text);
    // Keeps an unreadable session beside the app data (recovered-states/<time>.json), so nothing the user made is lost
    // silently.
    [[nodiscard]] static Result<juce::File> keepUnreadable(std::string_view text, const juce::File& appData);
};
} // namespace sideman
