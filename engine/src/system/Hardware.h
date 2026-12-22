#pragma once

#include "common/Result.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sideman::engine
{
// A graphics device as ggml's backends report it (plan §8.7).
struct GpuInfo
{
    enum class Kind
    {
        discrete,
        integrated,
    };

    std::string id;          // stable across runs: the PCI bus id when known, else the backend's device name
    std::string name;        // the backend's device name, e.g. "Vulkan0", "MTL0"
    std::string description; // the product name, e.g. "NVIDIA GeForce GTX 1050"
    std::string backend;     // the backend's registry name: "Vulkan", "MTL" (Metal), …
    Kind kind = Kind::discrete;
    bool unifiedMemory = false; // Apple Silicon: its memory is the system's, counted as VRAM (plan §8.7)
    std::uint64_t memoryTotalBytes = 0;
    std::uint64_t memoryFreeBytes = 0;
};

// What the engine knows about the computer: processor, memory and graphics devices.
struct HardwareSnapshot
{
    std::string os;           // "Linux", "macOS", "Windows"
    std::string architecture; // "x86_64", "arm64"
    std::string cpuName;
    int logicalCores = 0;
    int physicalCores = 0;
    std::vector<std::string> cpuFeatures; // the CPU backend's features, e.g. "AVX2", "NEON"
    std::uint64_t memoryTotalBytes = 0;   // physical memory
    std::vector<GpuInfo> gpus;
};

std::string_view toString(GpuInfo::Kind kind) noexcept;

// Probes the computer through ggml's device registry; the compute backends must have been loaded.
HardwareSnapshot probeHardware();

// The snapshot as JSON (engine/src/http/schemas/hardware.json), and back; error code "invalid_snapshot".
std::string toJson(const HardwareSnapshot& snapshot);
Result<HardwareSnapshot> hardwareFromJson(std::string_view text);

// The name ggml gives the compute device a choice runs on ("CPU", "Vulkan0", "MTL0"), by which models are loaded onto
// it (P3.2): the processor when `gpuId` is empty, else the graphics device with that id (GpuInfo::id). Error
// "device_missing" when no such graphics device is present. Call only after the compute backends have loaded.
Result<std::string> computeDeviceName(std::string_view gpuId);
} // namespace sideman::engine
