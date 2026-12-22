#include "common/DiscoveryFile.h"

#include "common/AtomicFile.h"
#include "common/Json.h"

#include <algorithm>
#include <limits>

namespace sideman
{
namespace
{
constexpr std::size_t tokenLength = 64;

Error invalid(const std::string& what)
{
    return makeError("invalid_discovery", "Engine discovery file is invalid: " + what);
}

} // namespace

bool isWellFormedToken(std::string_view token) noexcept
{
    return token.size() == tokenLength
           && std::ranges::all_of(token, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::string toJson(const EngineDiscovery& discovery)
{
    const json::Writer writer;
    writer.root()
        .set("pid", discovery.pid)
        .set("port", discovery.port)
        .set("token", discovery.token)
        .set("version", discovery.version)
        .set("protocol", discovery.protocol)
        .set("started_at", discovery.startedAt);
    return writer.toString();
}

Result<EngineDiscovery> discoveryFromJson(std::string_view text)
{
    auto parsed = json::Document::parse(text);
    if (!parsed.ok())
        return invalid(parsed.error().message);
    const auto root = parsed.value().root();
    if (!root.isObject())
        return invalid("not a JSON object");

    EngineDiscovery discovery;
    const auto pid = root["pid"].asInt64();
    const auto port = root["port"].asInt64();
    const auto token = root["token"].asString();
    const auto version = root["version"].asString();
    const auto protocol = root["protocol"].asInt64();
    const auto startedAt = root["started_at"].asString();

    if (!pid.has_value() || *pid <= 0)
        return invalid("pid");
    if (!port.has_value() || *port < 1 || *port > 65535)
        return invalid("port");
    if (!token.has_value() || !isWellFormedToken(*token))
        return invalid("token");
    if (!version.has_value() || version->empty())
        return invalid("version");
    if (!protocol.has_value() || *protocol < 1 || *protocol > std::numeric_limits<int>::max())
        return invalid("protocol");
    if (!startedAt.has_value() || startedAt->empty())
        return invalid("started_at");

    discovery.pid = *pid;
    discovery.port = static_cast<int>(*port);
    discovery.token = *token;
    discovery.version = *version;
    discovery.protocol = static_cast<int>(*protocol);
    discovery.startedAt = *startedAt;
    return discovery;
}

Result<void> writeDiscoveryFile(const juce::File& file, const EngineDiscovery& discovery)
{
    if (const auto created = file.getParentDirectory().createDirectory(); created.failed())
        return makeError("io_error", created.getErrorMessage().toStdString());
    return writeFileAtomically(file, toJson(discovery));
}

Result<EngineDiscovery> readDiscoveryFile(const juce::File& file)
{
    if (!file.existsAsFile())
        return makeError("engine_not_running", "No engine discovery file at " + file.getFullPathName().toStdString());
    juce::MemoryBlock content;
    if (!file.loadFileAsData(content))
        return makeError("io_error", "Cannot read " + file.getFullPathName().toStdString());
    return discoveryFromJson(std::string_view(static_cast<const char*>(content.getData()), content.getSize()));
}
} // namespace sideman
