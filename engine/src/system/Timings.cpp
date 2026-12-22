#include "system/Timings.h"

#include "common/AtomicFile.h"
#include "common/Json.h"
#include "http/Schemas.h"

#include <cmath>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr std::int64_t timingsVersion = 1;
constexpr double smoothing = 1.0 / 3.0;
} // namespace

TimingsStore::TimingsStore(juce::File file)
    : path(std::move(file))
{
}

Result<void> TimingsStore::load()
{
    if (!path.existsAsFile())
        return {};
    const auto document = json::Document::parse(path.loadFileAsString().toStdString());
    std::optional<std::string> problem;
    if (!document.ok())
    {
        problem = document.error().message;
    }
    else if (const auto schema = embeddedSchema("timings.json"); !schema.ok())
    {
        return schema.error();
    }
    else if (const auto invalid = schema.value()->validate(document.value().root()))
    {
        problem = "timings" + invalid->path + " " + invalid->problem;
    }
    if (problem)
    {
        const auto aside = path.getSiblingFile(path.getFileName() + ".invalid");
        aside.deleteFile();
        path.moveFileTo(aside);
        return makeError("invalid_timings", path.getFullPathName().toStdString() + " was not valid (" + *problem
                                                + "); it was moved aside and measuring starts again");
    }
    const std::scoped_lock lock(mutex);
    devices.clear();
    document.value().root()["devices"].forEachMember(
        [this](std::string_view device, json::Value measures)
        {
            auto& entries = devices[std::string(device)];
            measures.forEachMember(
                [&entries](std::string_view measure, json::Value entry)
                {
                    entries[std::string(measure)] = Entry{.seconds = entry["seconds"].asNumber().value_or(0.0),
                                                          .samples = entry["samples"].asInt64().value_or(0)};
                });
        });
    return {};
}

Result<void> TimingsStore::record(std::string_view device, std::string_view measure, double seconds)
{
    if (!std::isfinite(seconds) || seconds < 0.0)
        return makeError("invalid_measurement", "A time must be a finite number of seconds, at least 0.");
    const std::scoped_lock lock(mutex);
    auto& entry = devices[std::string(device)][std::string(measure)];
    entry.seconds = entry.samples == 0 ? seconds : entry.seconds + (smoothing * (seconds - entry.seconds));
    ++entry.samples;
    if (!path.getParentDirectory().createDirectory())
        return makeError("io_error", "Cannot create " + path.getParentDirectory().getFullPathName().toStdString());
    return writeFileAtomically(path, toJson());
}

std::optional<double> TimingsStore::estimate(std::string_view device, std::string_view measure) const
{
    const std::scoped_lock lock(mutex);
    const auto deviceEntry = devices.find(device);
    if (deviceEntry == devices.end())
        return std::nullopt;
    const auto entry = deviceEntry->second.find(measure);
    if (entry == deviceEntry->second.end())
        return std::nullopt;
    return entry->second.seconds;
}

std::string TimingsStore::toJson() const
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("version", timingsVersion);
    auto deviceNodes = root.setObject("devices");
    for (const auto& [device, measures] : devices)
    {
        auto measureNodes = deviceNodes.setObject(device);
        for (const auto& [measure, entry] : measures)
            measureNodes.setObject(measure).set("seconds", entry.seconds).set("samples", entry.samples);
    }
    return writer.toString();
}
} // namespace sideman::engine
