#include "system/Settings.h"

#include "common/AtomicFile.h"
#include "http/Schemas.h"

#include <cmath>
#include <string_view>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr std::int64_t settingsVersion = 1;

std::string_view deviceName(EngineSettings::Device device) noexcept
{
    switch (device)
    {
    case EngineSettings::Device::cpu:
        return "cpu";
    case EngineSettings::Device::gpu:
        return "gpu";
    case EngineSettings::Device::automatic:
        break;
    }
    return "auto";
}

// A name valid against settings.json.
EngineSettings::Device deviceFromName(std::string_view name) noexcept
{
    if (name == "cpu")
        return EngineSettings::Device::cpu;
    if (name == "gpu")
        return EngineSettings::Device::gpu;
    return EngineSettings::Device::automatic;
}
} // namespace

std::string EngineSettings::toJson() const
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("version", settingsVersion).set("device", deviceName(device));
    if (device == Device::gpu)
        root.set("gpu_id", gpuId);
    else
        root.setNull("gpu_id");
    if (memoryBudgetGb)
        root.set("memory_budget_gb", *memoryBudgetGb);
    else
        root.setNull("memory_budget_gb");
    if (defaultQuality)
        root.set("default_quality", *defaultQuality);
    else
        root.setNull("default_quality");
    root.set("cache_limit_gb", cacheLimitGb);
    root.setObject("timeouts").set("idle_shutdown_s", idleShutdownSeconds);
    return writer.toString();
}

std::int64_t EngineSettings::cacheLimitBytes() const noexcept
{
    constexpr double gib = 1024.0 * 1024.0 * 1024.0;
    return static_cast<std::int64_t>(cacheLimitGb * gib);
}

Result<EngineSettings> EngineSettings::fromJson(json::Value value)
{
    const auto schema = embeddedSchema("settings.json");
    if (!schema.ok())
        return schema.error();
    if (const auto problem = schema.value()->validate(value))
        return makeError("invalid_settings", "settings" + problem->path + " " + problem->problem);
    EngineSettings settings;
    settings.device = deviceFromName(value["device"].asString().value_or("auto"));
    settings.gpuId = value["gpu_id"].asString().value_or("");
    settings.memoryBudgetGb = value["memory_budget_gb"].asNumber();
    settings.defaultQuality = value["default_quality"].asString();
    settings.cacheLimitGb = value["cache_limit_gb"].asNumber().value_or(defaultCacheLimitGb);
    // The schema admits integral numbers in either notation (900 or 900.0) between 60 and 86400.
    settings.idleShutdownSeconds = static_cast<int>(
        std::llround(value["timeouts"]["idle_shutdown_s"].asNumber().value_or(defaultIdleShutdownSeconds)));
    return settings;
}

SettingsStore::SettingsStore(juce::File file)
    : path(std::move(file))
{
}

Result<void> SettingsStore::load()
{
    if (!path.existsAsFile())
        return {};
    const auto text = path.loadFileAsString().toStdString();
    const auto document = json::Document::parse(text);
    auto parsed = document.ok() ? EngineSettings::fromJson(document.value().root())
                                : Result<EngineSettings>(makeError("invalid_settings", document.error().message));
    if (parsed.ok())
    {
        const std::scoped_lock lock(mutex);
        current = std::move(parsed).value();
        return {};
    }
    const auto aside = path.getSiblingFile(path.getFileName() + ".invalid");
    aside.deleteFile();
    path.moveFileTo(aside);
    return makeError("invalid_settings", path.getFullPathName().toStdString() + " was not valid ("
                                             + parsed.error().message + "); it was moved aside and defaults apply");
}

EngineSettings SettingsStore::get() const
{
    const std::scoped_lock lock(mutex);
    return current;
}

Result<EngineSettings> SettingsStore::replace(json::Value value)
{
    auto parsed = EngineSettings::fromJson(value);
    if (!parsed.ok())
        return parsed.error();
    const std::scoped_lock lock(mutex);
    if (!path.getParentDirectory().createDirectory())
        return makeError("io_error", "Cannot create " + path.getParentDirectory().getFullPathName().toStdString());
    if (const auto written = writeFileAtomically(path, parsed.value().toJson()); !written.ok())
        return written.error();
    current = parsed.value();
    return std::move(parsed).value();
}
} // namespace sideman::engine
