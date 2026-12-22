#include "system/Tiers.h"

#include "common/Json.h"

#include <algorithm>
#include <cmath>

namespace sideman::engine
{
namespace
{
constexpr std::uint64_t gib = std::uint64_t{1} << 30U;

// The rows of plan §8.7. GPU rows are classified by total VRAM (Apple Silicon: the unified memory Metal may use) and
// need enough free VRAM for their model sets; CPU rows by physical memory (ADR-040).
struct Row
{
    const char* arranger;
    const char* performer;
    const char* sketchPerformer;
    const char* quality;
    const char* reason;
};

constexpr Row gpuLarge{.arranger = "ace-lm-1.7B",
                       .performer = "ace-dit-base-Q8_0",
                       .sketchPerformer = "ace-dit-turbo-Q8_0",
                       .quality = "best",
                       .reason = "graphics card with at least 12 GiB"};
constexpr Row gpuMedium{.arranger = "ace-lm-0.6B",
                        .performer = "ace-dit-base-Q4_K_M",
                        .sketchPerformer = "ace-dit-turbo-Q4_K_M",
                        .quality = "good",
                        .reason = "graphics card with 6 to 12 GiB"};
constexpr Row cpuLarge{.arranger = "ace-lm-0.6B",
                       .performer = "ace-dit-base-Q8_0",
                       .sketchPerformer = "ace-dit-turbo-Q8_0",
                       .quality = "good",
                       .reason = "processor with at least 24 GiB of memory"};
constexpr Row cpuMedium{.arranger = "ace-lm-0.6B",
                        .performer = "ace-dit-base-Q4_K_M",
                        .sketchPerformer = "ace-dit-turbo-Q4_K_M",
                        .quality = "draft",
                        .reason = "processor with 12 to 24 GiB of memory"};
constexpr Row cpuSmall{.arranger = "ace-lm-0.6B",
                       .performer = "ace-dit-base-Q4_K_M",
                       .sketchPerformer = "ace-dit-turbo-Q4_K_M",
                       .quality = "draft",
                       .reason = "processor with less than 12 GiB of memory"};

// Free VRAM each GPU row needs: model weights plus working memory (re-measured in P10.1).
constexpr std::uint64_t largeSetNeed = 8 * gib;
constexpr std::uint64_t mediumSetNeed = 9 * gib / 2;

// The table's sizes are what a computer is sold with; the system reports less. Physical memory loses what firmware,
// integrated graphics and the kernel reserve (a 32 GB computer reports about 31.2 GiB, a 12 GB laptop about 11.6 GiB),
// so a row admits memory down to 1/8 below its size. Graphics memory is reported almost exactly (a 12 GB card reports
// 12 GiB less a few hundred MiB), so 1/16, which keeps an 11 GB card out of the 12 GB row (ADR-040).
constexpr std::uint64_t ramRow(std::uint64_t nominal)
{
    return nominal - (nominal / 8);
}

constexpr std::uint64_t vramRow(std::uint64_t nominal)
{
    return nominal - (nominal / 16);
}

constexpr std::uint64_t largeVram = vramRow(12 * gib);
constexpr std::uint64_t mediumVram = vramRow(6 * gib);
constexpr std::uint64_t largeRam = ramRow(24 * gib);
constexpr std::uint64_t smallRam = ramRow(12 * gib);
constexpr std::uint64_t minimumBudget = 2 * gib;
constexpr std::uint64_t reservedForOthers = 4 * gib; // the processor's budget leaves this to the system and the DAW

// The GPU row a device qualifies for, or nothing when it is too small.
const Row* gpuRow(const GpuInfo& gpu)
{
    if (gpu.memoryTotalBytes >= largeVram && gpu.memoryFreeBytes >= largeSetNeed)
        return &gpuLarge;
    if (gpu.memoryTotalBytes >= mediumVram && gpu.memoryFreeBytes >= mediumSetNeed)
        return &gpuMedium;
    return nullptr;
}

const Row& cpuRow(std::uint64_t memoryBytes)
{
    if (memoryBytes >= largeRam)
        return cpuLarge;
    return memoryBytes >= smallRam ? cpuMedium : cpuSmall;
}

bool autoSelectable(const GpuInfo& gpu)
{
    return gpu.kind == GpuInfo::Kind::discrete || gpu.unifiedMemory; // integrated ones only when chosen (plan §8.7)
}

// The best automatically selectable GPU: the larger row first, then the most free memory.
const GpuInfo* bestGpu(const HardwareSnapshot& hardware)
{
    const GpuInfo* best = nullptr;
    for (const auto& gpu : hardware.gpus)
    {
        const Row* row = autoSelectable(gpu) ? gpuRow(gpu) : nullptr;
        if (row == nullptr)
            continue;
        if (best == nullptr || (row == &gpuLarge && gpuRow(*best) != &gpuLarge)
            || (row == gpuRow(*best) && gpu.memoryFreeBytes > best->memoryFreeBytes))
            best = &gpu;
    }
    return best;
}

void apply(TierChoice& choice, const Row& row)
{
    choice.arranger = row.arranger;
    choice.performer = row.performer;
    choice.sketchPerformer = row.sketchPerformer;
    choice.defaultQuality = row.quality;
    choice.reason = row.reason;
}

TierChoice onGpu(const GpuInfo& gpu, const Row& row)
{
    TierChoice choice;
    choice.device = TierChoice::DeviceKind::gpu;
    choice.gpuId = gpu.id;
    choice.deviceName = gpu.description.empty() ? gpu.name : gpu.description;
    apply(choice, row);
    choice.deviceMemoryBytes = gpu.memoryTotalBytes;
    choice.memoryBudgetBytes = (gpu.memoryTotalBytes / 10) * 9;
    return choice;
}

TierChoice onCpu(const HardwareSnapshot& hardware)
{
    TierChoice choice;
    choice.deviceName = hardware.cpuName;
    choice.deviceMemoryBytes = hardware.memoryTotalBytes;
    const Row& row = cpuRow(hardware.memoryTotalBytes);
    apply(choice, row);
    choice.lowMemory = &row == &cpuSmall;
    choice.maxSongSeconds = choice.lowMemory ? 60 : 240;
    const std::uint64_t memory = hardware.memoryTotalBytes;
    const std::uint64_t leaveForOthers = memory > reservedForOthers ? memory - reservedForOthers : 0;
    choice.memoryBudgetBytes = std::max(minimumBudget, std::min(leaveForOthers, (memory / 4) * 3));
    return choice;
}
} // namespace

TierChoice chooseTier(const HardwareSnapshot& hardware, const EngineSettings& settings)
{
    TierChoice choice;
    std::optional<std::string> notice;
    if (settings.device == EngineSettings::Device::cpu)
    {
        choice = onCpu(hardware);
        choice.reason += " (chosen in Settings)";
    }
    else if (settings.device == EngineSettings::Device::gpu)
    {
        const auto chosen = std::ranges::find(hardware.gpus, settings.gpuId, &GpuInfo::id);
        if (chosen != hardware.gpus.end())
        {
            const Row* row = gpuRow(*chosen);
            choice = onGpu(*chosen, row != nullptr ? *row : gpuMedium);
            choice.defaultQuality = row != nullptr ? choice.defaultQuality : "draft";
            choice.reason = row != nullptr ? choice.reason + " (chosen in Settings)"
                                           : "graphics card chosen in Settings, below the recommended memory";
        }
        else
        {
            notice = "The graphics device chosen in Settings is not present; the automatic choice applies.";
        }
    }
    if (choice.arranger.empty())
    {
        const GpuInfo* gpu = bestGpu(hardware);
        choice = gpu != nullptr ? onGpu(*gpu, *gpuRow(*gpu)) : onCpu(hardware);
    }
    choice.notice = notice;
    if (settings.defaultQuality)
        choice.defaultQuality = *settings.defaultQuality;
    if (settings.memoryBudgetGb)
    {
        const auto requested =
            static_cast<std::uint64_t>(std::llround(*settings.memoryBudgetGb * static_cast<double>(gib)));
        choice.memoryBudgetBytes =
            std::clamp(requested, minimumBudget, std::max(minimumBudget, choice.deviceMemoryBytes));
    }
    return choice;
}

std::string TierChoice::toJson() const
{
    const json::Writer writer;
    auto root = writer.root();
    auto deviceNode = root.setObject("device");
    deviceNode.set("kind", device == DeviceKind::gpu ? "gpu" : "cpu");
    if (device == DeviceKind::gpu)
        deviceNode.set("id", gpuId);
    else
        deviceNode.setNull("id");
    deviceNode.set("name", deviceName).set("memory_total_bytes", static_cast<std::int64_t>(deviceMemoryBytes));
    root.setObject("sets")
        .set("core", core)
        .set("arranger", arranger)
        .set("performer", performer)
        .set("sketch_performer", sketchPerformer);
    root.set("default_quality", defaultQuality)
        .set("low_memory", lowMemory)
        .set("max_song_s", maxSongSeconds)
        .set("memory_budget_bytes", static_cast<std::int64_t>(memoryBudgetBytes))
        .set("reason", reason);
    if (notice)
        root.set("notice", *notice);
    else
        root.setNull("notice");
    return writer.toString();
}

std::string TierChoice::timingsKey() const
{
    return device == DeviceKind::gpu ? "gpu:" + gpuId : "cpu:" + deviceName;
}
} // namespace sideman::engine
