#pragma once

#include "common/Json.h"
#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace sideman::engine
{
// The engine's user settings (plan §8.6 GET/PUT /v1/settings, UX_SPEC §6.13 Performance), stored in
// <app data>/settings.json (engine/src/http/schemas/settings.json).
struct EngineSettings
{
    enum class Device
    {
        automatic, // the tier of plan §8.7
        cpu,
        gpu, // the graphics device `gpuId` (also an integrated one, which is never chosen automatically)
    };

    static constexpr int defaultIdleShutdownSeconds = 600;
    static constexpr double defaultCacheLimitGb = 8.0;

    Device device = Device::automatic;
    std::string gpuId;
    std::optional<double> memoryBudgetGb;      // automatic when absent
    std::optional<std::string> defaultQuality; // "draft", "good" or "best"; the tier's when absent
    double cacheLimitGb = defaultCacheLimitGb; // the cache's size limit (ADR-042)
    int idleShutdownSeconds = defaultIdleShutdownSeconds;

    [[nodiscard]] std::string toJson() const;
    [[nodiscard]] std::int64_t cacheLimitBytes() const noexcept;
    // From a value valid against settings.json; error "invalid_settings" with the place and the problem.
    static Result<EngineSettings> fromJson(json::Value value);
};

// The settings file: read once when the engine starts, replaced as a whole by PUT /v1/settings. Thread-safe.
class SettingsStore
{
public:
    explicit SettingsStore(juce::File file);

    // Reads the file. A missing file gives the defaults. A file that cannot be read or is invalid is moved aside to
    // settings.json.invalid and the defaults apply; the returned error says why, for the log.
    Result<void> load();

    [[nodiscard]] EngineSettings get() const;

    // Validates `value` against settings.json and saves it; errors "invalid_settings" and "io_error".
    Result<EngineSettings> replace(json::Value value);

private:
    juce::File path;
    mutable std::mutex mutex;
    EngineSettings current;
};
} // namespace sideman::engine
