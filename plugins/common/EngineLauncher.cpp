#include "common/EngineLauncher.h"

#include <array>
#include <thread>
#include <utility>

#if defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace sideman
{
namespace
{
#if defined(_WIN32)
Result<void> startDetachedProcess(const juce::File& executable)
{
    const auto path = executable.getFullPathName();
    const juce::String quotedPath = "\"" + path + "\"";
    std::wstring mutableCommandLine(quotedPath.toWideCharPointer());

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const BOOL started =
        CreateProcessW(path.toWideCharPointer(), mutableCommandLine.data(), nullptr, nullptr, FALSE,
                       DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr,
                       executable.getParentDirectory().getFullPathName().toWideCharPointer(), &startup, &process);
    if (started == 0)
    {
        return makeError("engine_launch_failed", "CreateProcess failed for " + path.toStdString() + " (error "
                                                     + std::to_string(GetLastError()) + ")");
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return {};
}
#else
// Closes every descriptor from `first` upwards. Async-signal-safe.
void closeDescriptorsFrom(int first) noexcept
{
#if defined(__linux__)
    ::close_range(static_cast<unsigned int>(first), ~0U, 0);
#else
    const long limit = ::sysconf(_SC_OPEN_MAX);
    for (int descriptor = first; descriptor < (limit > 0 ? limit : 1024); ++descriptor)
        ::close(descriptor);
#endif
}

// Starts `executable` in a new session through a double fork, so the engine is adopted by init/launchd at once
// (no zombie in the host) and keeps running when the host exits. Between fork and exec the children only make
// async-signal-safe calls; everything they need is prepared beforehand.
Result<void> startDetachedProcess(const juce::File& executable)
{
    const std::string path = executable.getFullPathName().toStdString();
    const std::string workingDirectory = executable.getParentDirectory().getFullPathName().toStdString();
    std::string argument0 = path;
    std::array<char*, 2> arguments{argument0.data(), nullptr};

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
    const int nullDevice = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (nullDevice < 0)
        return makeError("engine_launch_failed", "Cannot open /dev/null");

    const pid_t child = ::fork();
    if (child < 0)
    {
        ::close(nullDevice);
        return makeError("engine_launch_failed", "fork failed");
    }

    if (child == 0)
    {
        ::setsid();
        const pid_t grandchild = ::fork();
        if (grandchild != 0)
            ::_exit(grandchild < 0 ? 1 : 0);

        ::dup2(nullDevice, STDIN_FILENO);
        ::dup2(nullDevice, STDOUT_FILENO);
        ::dup2(nullDevice, STDERR_FILENO);
        closeDescriptorsFrom(STDERR_FILENO + 1);
        if (::chdir(workingDirectory.c_str()) != 0)
            ::_exit(126);
        ::execv(path.c_str(), arguments.data());
        ::_exit(127);
    }

    ::close(nullDevice);
    int status = 0;
    while (::waitpid(child, &status, 0) < 0)
    {
        if (errno != EINTR)
            return makeError("engine_launch_failed", "waitpid failed");
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return makeError("engine_launch_failed", "Could not start a background process for " + path);
    return {};
}
#endif
} // namespace

EngineLauncher::EngineLauncher(juce::File engineExecutable, StorageLocations locations, int protocol)
    : engine(std::move(engineExecutable))
    , storage(std::move(locations))
    , engineProtocol(protocol)
{
}

Result<EngineConnection> EngineLauncher::discover() const
{
    auto discovery = readDiscoveryFile(storage.discoveryFile(engineProtocol));
    if (!discovery.ok())
        return discovery.error();
    if (discovery.value().protocol != engineProtocol)
        return makeError("protocol_mismatch",
                         "Engine discovery file names protocol " + std::to_string(discovery.value().protocol));

    EngineClient client(discovery.value().port, discovery.value().token);
    auto health = client.health();
    if (!health.ok())
        return health.error();
    if (health.value().protocol != engineProtocol || health.value().pid != discovery.value().pid)
        return makeError("protocol_mismatch", "The engine on port " + std::to_string(client.port())
                                                  + " is not the engine named by the discovery file");

    return EngineConnection{
        .discovery = std::move(discovery).value(), .health = std::move(health).value(), .client = std::move(client)};
}

Result<void> EngineLauncher::launch() const
{
    if (!engine.existsAsFile())
        return makeError("engine_missing", "Engine executable not found: " + engine.getFullPathName().toStdString());
    if (const auto created = storage.engineDirectory().createDirectory(); created.failed())
        return makeError("io_error", created.getErrorMessage().toStdString());
    return startDetachedProcess(engine);
}

Result<EngineConnection> EngineLauncher::connect(const std::function<bool()>& shouldStop) const
{
    if (auto existing = discover(); existing.ok())
        return existing;

    if (auto launched = launch(); !launched.ok())
        return launched.error();

    const auto deadline = std::chrono::steady_clock::now() + launchTimeout;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (shouldStop())
            return makeError("cancelled", "Stopped waiting for the engine");
        std::this_thread::sleep_for(pollInterval);
        if (auto found = discover(); found.ok())
            return found;
    }
    return makeError("engine_start_timeout", "The engine did not report ready within "
                                                 + std::to_string(launchTimeout.count() / 1000) + " seconds");
}
} // namespace sideman
