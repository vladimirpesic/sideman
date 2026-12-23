#include "common/EngineLauncher.h"

#include <sideman/Product.h>

#include <array>
#include <thread>
#include <utility>

#if defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <crt_externs.h>
#include <spawn.h>
#endif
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
// Waits for the intermediate child of startDetachedProcess, which exits as soon as the engine is started.
Result<void> waitForIntermediateChild(pid_t child, const std::string& path)
{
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

#if defined(__APPLE__)
// posix_spawn settings for the engine: standard input, output and error read and write /dev/null, and the kernel closes
// every other descriptor (POSIX_SPAWN_CLOEXEC_DEFAULT). Closing descriptors one by one is not an option on macOS: JUCE
// raises the descriptor limit to unlimited, so there is no useful upper bound to count to.
class EngineSpawnSettings
{
public:
    explicit EngineSpawnSettings(int nullDevice) noexcept
        : actionsReady(::posix_spawn_file_actions_init(&fileActions) == 0)
        , attributesReady(::posix_spawnattr_init(&spawnAttributes) == 0)
        , configured(actionsReady && attributesReady && configure(nullDevice))
    {
    }

    ~EngineSpawnSettings()
    {
        if (actionsReady)
            ::posix_spawn_file_actions_destroy(&fileActions);
        if (attributesReady)
            ::posix_spawnattr_destroy(&spawnAttributes);
    }

    EngineSpawnSettings(const EngineSpawnSettings&) = delete;
    EngineSpawnSettings& operator=(const EngineSpawnSettings&) = delete;
    EngineSpawnSettings(EngineSpawnSettings&&) = delete;
    EngineSpawnSettings& operator=(EngineSpawnSettings&&) = delete;

    [[nodiscard]] bool ok() const noexcept { return configured; }

    [[nodiscard]] const posix_spawn_file_actions_t* actions() const noexcept { return &fileActions; }

    [[nodiscard]] const posix_spawnattr_t* attributes() const noexcept { return &spawnAttributes; }

private:
    bool configure(int nullDevice) noexcept
    {
        return ::posix_spawn_file_actions_adddup2(&fileActions, nullDevice, STDIN_FILENO) == 0
               && ::posix_spawn_file_actions_adddup2(&fileActions, nullDevice, STDOUT_FILENO) == 0
               && ::posix_spawn_file_actions_adddup2(&fileActions, nullDevice, STDERR_FILENO) == 0
               && ::posix_spawnattr_setflags(&spawnAttributes, static_cast<short>(POSIX_SPAWN_CLOEXEC_DEFAULT)) == 0;
    }

    posix_spawn_file_actions_t fileActions{};
    posix_spawnattr_t spawnAttributes{};
    bool actionsReady = false;
    bool attributesReady = false;
    bool configured = false;
};

// Starts `executable` detached from the host: an intermediate child starts a new session and spawns the engine, then
// exits at once, so launchd adopts the engine (no zombie in the host) and it keeps running when the host exits. Between
// fork and exit the intermediate child only calls setsid, chdir and posix_spawn, a system call wrapper that does not
// allocate; everything it needs is prepared beforehand.
Result<void> startDetachedProcess(const juce::File& executable)
{
    const std::string path = executable.getFullPathName().toStdString();
    const std::string workingDirectory = executable.getParentDirectory().getFullPathName().toStdString();
    std::string argument0 = path;
    std::array<char*, 2> arguments{argument0.data(), nullptr};
    // A plugin is a bundle, which has no access to `environ`; this is the process environment.
    char* const* const environment = *::_NSGetEnviron();

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
    const int nullDevice = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (nullDevice < 0)
        return makeError("engine_launch_failed", "Cannot open /dev/null");
    const EngineSpawnSettings spawn(nullDevice);
    if (!spawn.ok())
    {
        ::close(nullDevice);
        return makeError("engine_launch_failed", "Cannot prepare the engine process for " + path);
    }

    const pid_t child = ::fork();
    if (child < 0)
    {
        ::close(nullDevice);
        return makeError("engine_launch_failed", "fork failed");
    }

    if (child == 0)
    {
        ::setsid();
        if (::chdir(workingDirectory.c_str()) != 0)
            ::_exit(126);
        pid_t engine = 0;
        const int spawned =
            ::posix_spawn(&engine, path.c_str(), spawn.actions(), spawn.attributes(), arguments.data(), environment);
        ::_exit(spawned == 0 ? 0 : 127);
    }

    ::close(nullDevice);
    return waitForIntermediateChild(child, path);
}
#else
// Starts `executable` in a new session through a double fork, so the engine is adopted by init at once (no zombie in
// the host) and keeps running when the host exits. Between fork and exec the children only make async-signal-safe
// calls; everything they need is prepared beforehand.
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
        ::close_range(STDERR_FILENO + 1, ~0U, 0); // every other descriptor
        if (::chdir(workingDirectory.c_str()) != 0)
            ::_exit(126);
        ::execv(path.c_str(), arguments.data());
        ::_exit(127);
    }

    ::close(nullDevice);
    return waitForIntermediateChild(child, path);
}
#endif
#endif
} // namespace

juce::File engineInPluginPackage(const juce::File& pluginBinary)
{
    const auto binaryFolder = pluginBinary.getParentDirectory();
    const auto grandparent = binaryFolder.getParentDirectory();
    const auto resourcesParent = grandparent.getFileName() == "Contents" ? grandparent : binaryFolder;
    return resourcesParent.getChildFile("Resources")
        .getChildFile("engine")
        .getChildFile(product::enginePlatformFolder)
        .getChildFile(product::engineExecutableName);
}

juce::File noticesInPluginPackage(const juce::File& pluginBinary)
{
    // Resources/engine/<platform>/<engine> → Resources/licenses/THIRD_PARTY_NOTICES.md
    return engineInPluginPackage(pluginBinary)
        .getParentDirectory()
        .getParentDirectory()
        .getParentDirectory()
        .getChildFile("licenses")
        .getChildFile("THIRD_PARTY_NOTICES.md");
}

juce::File documentInPluginPackage(const juce::File& pluginBinary, const juce::String& name)
{
    // Resources/engine/<platform>/<engine> → Resources/docs/<name>
    return engineInPluginPackage(pluginBinary)
        .getParentDirectory()
        .getParentDirectory()
        .getParentDirectory()
        .getChildFile("docs")
        .getChildFile(name);
}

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
    auto launchedAt = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (shouldStop())
            return makeError("cancelled", "Stopped waiting for the engine");
        std::this_thread::sleep_for(pollInterval);
        if (auto found = discover(); found.ok())
            return found;
        // An engine that is stopping removes its discovery file before it lets go of the instance lock, so an engine
        // started in between exits at once: start one again now and then. While an engine is still starting up, the
        // extra one finds the lock taken and exits as well.
        if (std::chrono::steady_clock::now() - launchedAt >= relaunchInterval)
        {
            if (auto launched = launch(); !launched.ok())
                return launched.error();
            launchedAt = std::chrono::steady_clock::now();
        }
    }
    return makeError("engine_start_timeout", "The engine did not report ready within "
                                                 + std::to_string(launchTimeout.count() / 1000) + " seconds");
}
} // namespace sideman
