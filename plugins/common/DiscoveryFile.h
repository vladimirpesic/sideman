#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace sideman
{
// What a running engine publishes about itself in <app data>/engine/engine-p<PROTOCOL>.json (plan §8.3).
struct EngineDiscovery
{
    std::int64_t pid = 0;
    int port = 0;
    std::string token;     // 256-bit session token, 64 lower-case hex digits
    std::string version;   // engine product version
    int protocol = 0;      // engine protocol version
    std::string startedAt; // ISO 8601 UTC
};

// A token is 64 lower-case hexadecimal digits (256 bits).
bool isWellFormedToken(std::string_view token) noexcept;

std::string toJson(const EngineDiscovery& discovery);

// Parses and validates discovery JSON; error code "invalid_discovery" when a field is missing or out of range.
Result<EngineDiscovery> discoveryFromJson(std::string_view text);

// Writes the discovery file atomically: a temporary sibling file (created with mode 0600 on POSIX, so the token is
// never readable by other users) is flushed and renamed over the target. Creates the parent folder if needed.
Result<void> writeDiscoveryFile(const juce::File& file, const EngineDiscovery& discovery);

// Reads and validates a discovery file; error code "engine_not_running" when it does not exist.
Result<EngineDiscovery> readDiscoveryFile(const juce::File& file);
} // namespace sideman
