#include "system/Hardware.h"

#include "common/Json.h"
#include "http/Schemas.h"

#include <ggml-backend.h>

#include <juce_core/juce_core.h>

#include <string_view>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr const char* operatingSystem()
{
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
}

constexpr const char* architecture()
{
#if defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#else
#error "Sideman builds for x86_64 and arm64 only"
#endif
}

constexpr std::string_view metalBackend = "MTL"; // GGML_METAL_NAME in ggml-metal.cpp

std::string text(const char* value)
{
    return value == nullptr ? std::string() : std::string(value);
}

// The CPU backend's feature list ("AVX2", "NEON", …); a feature with a value other than "1" is written NAME=value.
std::vector<std::string> cpuFeatures(ggml_backend_reg_t registry)
{
    std::vector<std::string> features;
    // ggml hands out its optional functions by name as untyped addresses.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto getFeatures = reinterpret_cast<ggml_backend_get_features_t>(
        ggml_backend_reg_get_proc_address(registry, "ggml_backend_get_features"));
    if (getFeatures == nullptr)
        return features;
    for (const ggml_backend_feature* feature = getFeatures(registry); feature != nullptr && feature->name != nullptr;
         ++feature) // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): ggml's terminated array
    {
        const std::string value = text(feature->value);
        if (value == "0" || value.empty())
            continue;
        features.push_back(value == "1" ? text(feature->name) : text(feature->name) + "=" + value);
    }
    return features;
}

// A GPU's id: its PCI bus id when the backend knows it (stable across runs), else the backend's device name.
std::string deviceId(const ggml_backend_dev_props& props)
{
    return props.device_id != nullptr ? text(props.device_id) : text(props.name);
}

bool isGraphicsDevice(const ggml_backend_dev_props& props) noexcept
{
    return props.type == GGML_BACKEND_DEVICE_TYPE_GPU || props.type == GGML_BACKEND_DEVICE_TYPE_IGPU;
}
} // namespace

std::string_view toString(GpuInfo::Kind kind) noexcept
{
    return kind == GpuInfo::Kind::integrated ? "integrated" : "discrete";
}

HardwareSnapshot probeHardware()
{
    HardwareSnapshot snapshot;
    snapshot.os = operatingSystem();
    snapshot.architecture = architecture();
    snapshot.logicalCores = juce::SystemStats::getNumCpus();
    snapshot.physicalCores = juce::SystemStats::getNumPhysicalCpus();
    snapshot.cpuName = juce::SystemStats::getCpuModel().trim().toStdString();
    snapshot.memoryTotalBytes =
        static_cast<std::uint64_t>(juce::SystemStats::getMemorySizeInMegabytes()) * 1024U * 1024U;

    for (std::size_t index = 0; index < ggml_backend_dev_count(); ++index)
    {
        ggml_backend_dev_t device = ggml_backend_dev_get(index);
        ggml_backend_dev_props props{};
        ggml_backend_dev_get_props(device, &props);
        const std::string backend = text(ggml_backend_reg_name(ggml_backend_dev_backend_reg(device)));
        if (props.type == GGML_BACKEND_DEVICE_TYPE_CPU)
        {
            const std::string description = text(props.description);
            if (!description.empty() && description != "CPU")
                snapshot.cpuName = description;
            snapshot.cpuFeatures = cpuFeatures(ggml_backend_dev_backend_reg(device));
            continue;
        }
        if (!isGraphicsDevice(props))
            continue; // accelerators such as BLAS run beside a device; they are not one to choose
        GpuInfo gpu;
        gpu.name = text(props.name);
        gpu.id = deviceId(props);
        gpu.description = text(props.description);
        gpu.backend = backend;
        gpu.kind = props.type == GGML_BACKEND_DEVICE_TYPE_IGPU ? GpuInfo::Kind::integrated : GpuInfo::Kind::discrete;
        // ggml registers Metal as "MTL". Every Apple Silicon GPU shares the system's memory; ggml keeps its own
        // has_unified_memory flag private, so the architecture decides.
        gpu.unifiedMemory = backend == metalBackend && snapshot.architecture == "arm64";
        gpu.memoryTotalBytes = props.memory_total;
        gpu.memoryFreeBytes = props.memory_free;
        snapshot.gpus.push_back(std::move(gpu));
    }
    return snapshot;
}

std::string toJson(const HardwareSnapshot& snapshot)
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("os", snapshot.os).set("architecture", snapshot.architecture);
    auto cpu = root.setObject("cpu");
    cpu.set("name", snapshot.cpuName)
        .set("logical_cores", snapshot.logicalCores)
        .set("physical_cores", snapshot.physicalCores);
    auto features = cpu.setArray("features");
    for (const auto& feature : snapshot.cpuFeatures)
        features.append(feature);
    root.set("memory_total_bytes", static_cast<std::int64_t>(snapshot.memoryTotalBytes));
    auto gpus = root.setArray("gpus");
    for (const auto& gpu : snapshot.gpus)
    {
        gpus.appendObject()
            .set("id", gpu.id)
            .set("name", gpu.name)
            .set("description", gpu.description)
            .set("backend", gpu.backend)
            .set("kind", toString(gpu.kind))
            .set("unified_memory", gpu.unifiedMemory)
            .set("memory_total_bytes", static_cast<std::int64_t>(gpu.memoryTotalBytes))
            .set("memory_free_bytes", static_cast<std::int64_t>(gpu.memoryFreeBytes));
    }
    return writer.toString();
}

Result<std::string> computeDeviceName(std::string_view gpuId)
{
    for (std::size_t index = 0; index < ggml_backend_dev_count(); ++index)
    {
        ggml_backend_dev_t device = ggml_backend_dev_get(index);
        ggml_backend_dev_props props{};
        ggml_backend_dev_get_props(device, &props);
        const bool wanted = gpuId.empty() ? props.type == GGML_BACKEND_DEVICE_TYPE_CPU
                                          : isGraphicsDevice(props) && deviceId(props) == gpuId;
        if (wanted)
            return text(ggml_backend_dev_name(device));
    }
    return makeError("device_missing", gpuId.empty()
                                           ? std::string("The processor's compute backend is not loaded.")
                                           : "The graphics device " + std::string(gpuId) + " is not present.");
}

Result<HardwareSnapshot> hardwareFromJson(std::string_view jsonText)
{
    const auto document = json::Document::parse(jsonText);
    if (!document.ok())
        return makeError("invalid_snapshot", document.error().message);
    const auto schema = embeddedSchema("hardware.json");
    if (!schema.ok())
        return schema.error();
    const auto root = document.value().root();
    if (const auto problem = schema.value()->validate(root))
        return makeError("invalid_snapshot", "The hardware snapshot" + problem->path + " " + problem->problem);

    HardwareSnapshot snapshot;
    snapshot.os = root["os"].asString().value_or("");
    snapshot.architecture = root["architecture"].asString().value_or("");
    const auto cpu = root["cpu"];
    snapshot.cpuName = cpu["name"].asString().value_or("");
    snapshot.logicalCores = static_cast<int>(cpu["logical_cores"].asInt64().value_or(0));
    snapshot.physicalCores = static_cast<int>(cpu["physical_cores"].asInt64().value_or(0));
    const auto features = cpu["features"];
    for (std::size_t i = 0; i < features.size(); ++i)
        snapshot.cpuFeatures.push_back(features.at(i).asString().value_or(""));
    snapshot.memoryTotalBytes = static_cast<std::uint64_t>(root["memory_total_bytes"].asInt64().value_or(0));
    const auto gpus = root["gpus"];
    for (std::size_t i = 0; i < gpus.size(); ++i)
    {
        const auto entry = gpus.at(i);
        snapshot.gpus.push_back(GpuInfo{
            .id = entry["id"].asString().value_or(""),
            .name = entry["name"].asString().value_or(""),
            .description = entry["description"].asString().value_or(""),
            .backend = entry["backend"].asString().value_or(""),
            .kind = entry["kind"].asString() == "integrated" ? GpuInfo::Kind::integrated : GpuInfo::Kind::discrete,
            .unifiedMemory = entry["unified_memory"].asBool().value_or(false),
            .memoryTotalBytes = static_cast<std::uint64_t>(entry["memory_total_bytes"].asInt64().value_or(0)),
            .memoryFreeBytes = static_cast<std::uint64_t>(entry["memory_free_bytes"].asInt64().value_or(0))});
    }
    return snapshot;
}
} // namespace sideman::engine
