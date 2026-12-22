#pragma once

#include "system/Hardware.h"
#include "system/Settings.h"

#include <cstdint>
#include <optional>
#include <string>

namespace sideman::engine
{
// The device, model sets and defaults the engine uses on this computer (plan §8.7, ADR-040).
struct TierChoice
{
    enum class DeviceKind
    {
        cpu,
        gpu,
    };

    DeviceKind device = DeviceKind::cpu;
    std::string gpuId;                   // the GPU's id when device is gpu
    std::string deviceName;              // the processor's or graphics card's product name
    std::uint64_t deviceMemoryBytes = 0; // the device's memory: physical memory, or the graphics card's
    std::string core = "ace-core";
    std::string arranger; // manifest set ids (engine/models/manifest.json)
    std::string performer;
    std::string sketchPerformer;
    std::string defaultQuality; // "draft", "good" or "best"
    bool lowMemory = false;     // RAM below 12 GiB on the processor: songs up to 60 s (plan §8.7)
    int maxSongSeconds = 240;
    std::uint64_t memoryBudgetBytes = 0;
    std::string reason;                // the rule that decided, for diagnostics
    std::optional<std::string> notice; // set when a setting could not be followed (e.g. its GPU is missing)

    [[nodiscard]] std::string toJson() const;
    // Key for the timings store: "cpu:<name>" or "gpu:<id>".
    [[nodiscard]] std::string timingsKey() const;
};

// Chooses the device and model sets for `hardware` under `settings` (plan §8.7).
TierChoice chooseTier(const HardwareSnapshot& hardware, const EngineSettings& settings);
} // namespace sideman::engine
