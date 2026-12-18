#include "common/DiscoveryFile.h"

#include "common/Json.h"

#include <algorithm>
#include <limits>

#if defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace sideman
{
namespace
{
constexpr std::size_t tokenLength = 64;

Error invalid(const std::string& what)
{
    return makeError("invalid_discovery", "Engine discovery file is invalid: " + what);
}

#if defined(_WIN32)
Result<void> writeAtomically(const juce::File& file, const std::string& content)
{
    const auto temporary = file.getSiblingFile(file.getFileName() + ".tmp-" + juce::String(GetCurrentProcessId()));
    {
        juce::FileOutputStream stream(temporary);
        if (!stream.openedOk())
            return makeError("io_error", "Cannot create " + temporary.getFullPathName().toStdString());
        stream.setPosition(0);
        stream.truncate();
        if (!stream.write(content.data(), content.size()))
            return makeError("io_error", "Cannot write " + temporary.getFullPathName().toStdString());
        stream.flush();
        if (stream.getStatus().failed())
            return makeError("io_error", stream.getStatus().getErrorMessage().toStdString());
    }
    if (MoveFileExW(temporary.getFullPathName().toWideCharPointer(), file.getFullPathName().toWideCharPointer(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
        == 0)
    {
        temporary.deleteFile();
        return makeError("io_error", "Cannot replace " + file.getFullPathName().toStdString());
    }
    return {};
}
#else
std::string systemError(const std::string& what)
{
    return what + ": " + std::strerror(errno); // NOLINT(concurrency-mt-unsafe): message only, read immediately
}

Result<void> writeAtomically(const juce::File& file, const std::string& content)
{
    const auto temporary = file.getSiblingFile(file.getFileName() + ".tmp-" + juce::String(getpid()));
    const auto temporaryPath = temporary.getFullPathName().toStdString();

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
    const int descriptor = ::open(temporaryPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, S_IRUSR | S_IWUSR);
    if (descriptor < 0)
        return makeError("io_error", systemError("Cannot create " + temporaryPath));

    // A pre-existing temporary file keeps its old mode with O_CREAT; enforce owner-only access either way.
    bool written = ::fchmod(descriptor, S_IRUSR | S_IWUSR) == 0;
    std::size_t offset = 0;
    while (written && offset < content.size())
    {
        const auto count = ::write(descriptor, content.data() + offset, content.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        written = count > 0;
        if (written)
            offset += static_cast<std::size_t>(count);
    }
    written = written && ::fsync(descriptor) == 0;
    const auto failure = systemError("Cannot write " + temporaryPath);
    const bool closed = ::close(descriptor) == 0;
    if (!written || !closed)
    {
        ::unlink(temporaryPath.c_str());
        return makeError("io_error", failure);
    }

    if (::rename(temporaryPath.c_str(), file.getFullPathName().toRawUTF8()) != 0)
    {
        const auto renameFailure = systemError("Cannot replace " + file.getFullPathName().toStdString());
        ::unlink(temporaryPath.c_str());
        return makeError("io_error", renameFailure);
    }
    return {};
}
#endif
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
    return writeAtomically(file, toJson(discovery));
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
