#include "app/EngineApp.h"

#include "ace/AceAdapter.h"
#include "app/Backends.h"
#include "app/InstanceLock.h"
#include "app/Log.h"
#include "app/SessionToken.h"
#include "app/StandardErrorCapture.h"
#include "common/DiscoveryFile.h"
#include "common/Json.h"
#include "common/StorageLocations.h"
#include "common/Time.h"
#include "http/HttpServer.h"
#include "http/SystemRoutes.h"
#include "jobs/AudioJobs.h"
#include "jobs/Scheduler.h"
#include "jobs/TranscribeJob.h"
#include "models/Manifest.h"
#include "models/ModelDownloads.h"
#include "models/ModelManager.h"
#include "prompts/Guidance.h"
#include "prompts/Templates.h"
#include "prompts/Vocabulary.h"
#include "storage/CacheStore.h"
#include "storage/PathGuard.h"
#include "system/Hardware.h"
#include "system/Settings.h"
#include "system/Timings.h"

#include <sideman/Product.h>

#include <juce_core/juce_core.h>

#include <atomic>
#include <csignal>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace sideman::engine
{
namespace
{
constexpr auto monitorInterval = std::chrono::milliseconds(100);

// Set by the signal handlers; a signal handler can only communicate through such a global.
volatile std::sig_atomic_t stopSignal = 0; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

#if defined(_WIN32)
BOOL WINAPI handleConsoleControl(DWORD /*type*/)
{
    stopSignal = 1;
    return TRUE;
}

bool installStopSignalHandlers()
{
    return SetConsoleCtrlHandler(handleConsoleControl, TRUE) != 0;
}

std::int64_t currentProcessId()
{
    return static_cast<std::int64_t>(GetCurrentProcessId());
}
#else
extern "C" void handleStopSignal(int /*signal*/)
{
    stopSignal = 1;
}

bool installStopSignalHandlers()
{
    // A client that disconnects mid-response must not terminate the engine, hence SIGPIPE is ignored.
    return std::signal(SIGINT, handleStopSignal) != SIG_ERR && std::signal(SIGTERM, handleStopSignal) != SIG_ERR
           && std::signal(SIGPIPE, SIG_IGN) != SIG_ERR;
}

std::int64_t currentProcessId()
{
    return static_cast<std::int64_t>(::getpid());
}
#endif

// `backends` lists the compute backends loaded so far: none while they are still loading.
std::string healthJson(std::int64_t pid, std::chrono::steady_clock::time_point started,
                       const std::vector<std::string>& backends, const std::optional<std::string>& activeDevice)
{
    const std::chrono::duration<double> uptime = std::chrono::steady_clock::now() - started;
    const json::Writer writer;
    auto root = writer.root();
    root.set("version", product::version)
        .set("protocol", product::engineProtocol)
        .set("pid", pid)
        .set("uptime_s", uptime.count());
    auto names = root.setArray("backends");
    for (const auto& name : backends)
        names.append(name);
    if (activeDevice)
        root.set("active_device", *activeDevice);
    else
        root.setNull("active_device"); // no models loaded
    return writer.toString();
}

// Job types register here as their tasks implement them (the audio jobs arrive with P3.3).
// An engine started for the settings study says so in its log (plan §6.11).
void announceStudyMode(Log& log, bool study)
{
    if (study)
        log.info("Study settings of audio.generate are accepted (--study).");
}

Result<void> registerJobTypes(Scheduler& scheduler, ModelManager& models, AudioServices& audio)
{
    const auto download = modelDownloadJobType(models);
    if (!download.ok())
        return download.error();
    if (const auto added = scheduler.registerType(download.value()); !added.ok())
        return added;
    if (const auto added = registerAudioJobs(scheduler, audio); !added.ok())
        return added;
    return registerTranscribeJob(scheduler, audio);
}

// Keeps the cache within its size limit (ADR-042); kept takes and exports are never touched.
void cleanUpCache(const CacheStore& cache, const EngineSettings& settings, Log& log)
{
    const auto cleanup = cache.cleanUp(settings.cacheLimitBytes());
    if (cleanup.removedEntries > 0)
    {
        log.info("Cache cleanup: removed " + std::to_string(cleanup.removedEntries)
                 + (cleanup.removedEntries == 1 ? " entry (" : " entries (") + std::to_string(cleanup.removedBytes)
                 + " bytes); " + std::to_string(cleanup.remainingBytes) + " bytes remain");
    }
}

// A discovery file left behind means the engine that wrote it stopped without shutting down (plan §8.3 crash recovery):
// logged as a crash marker, and the file is removed. The caller holds the instance lock.
void reportCrashMarker(const juce::File& discoveryFile, Log& log)
{
    if (!discoveryFile.existsAsFile())
        return;
    const auto previous = readDiscoveryFile(discoveryFile);
    log.warning(previous.ok() ? "Crash marker: the previous engine (pid " + std::to_string(previous.value().pid)
                                    + ", started " + previous.value().startedAt + ") stopped without shutting down"
                              : "Crash marker: a previous engine stopped without shutting down");
    discoveryFile.deleteFile();
}

// Removes the discovery file if it still describes this engine.
// The prompt library is read once, at start, so that the first suggestion is quick; a library that cannot be read is
// reported here and by the prompt routes (500), while everything else keeps working.
void loadPromptLibrary(Log& log)
{
    if (const auto& vocabulary = Vocabulary::embedded(); !vocabulary.ok())
        log.error(vocabulary.error().message);
    if (const auto& library = TemplateLibrary::embedded(); !library.ok())
        log.error(library.error().message);
    if (const auto& guidance = Guidance::embedded(); !guidance.ok())
        log.error(guidance.error().message);
}

void removeOwnDiscoveryFile(const juce::File& file, const std::string& token)
{
    const auto current = readDiscoveryFile(file);
    if (current.ok() && current.value().token == token)
        file.deleteFile();
}
} // namespace

int runEngine(const EngineOptions& options)
{
    const auto startedSteady = std::chrono::steady_clock::now();
    const auto startedWall = std::chrono::system_clock::now();
    const auto pid = currentProcessId();
    const bool signalsHandled = installStopSignalHandlers();

    const auto locations = StorageLocations::resolve(processEnvironment());
    if (!locations.ok())
    {
        std::cerr << product::engineName << ": " << locations.error().message << '\n';
        return exitFailure;
    }

    const auto lock = InstanceLock::acquire(locations.value().lockFile(product::engineProtocol));
    if (!lock.ok())
    {
        if (lock.error().code == "already_running")
            return exitAlreadyRunning;
        std::cerr << product::engineName << ": " << lock.error().message << '\n';
        return exitFailure;
    }

    Log log(locations.value().logsDirectory());
    if (const auto opened = log.open(); !opened.ok())
    {
        std::cerr << product::engineName << ": " << opened.error().message << '\n';
        return exitFailure;
    }
    log.info(std::string("Engine ") + product::version + " starting (protocol "
             + std::to_string(product::engineProtocol) + ", pid " + std::to_string(pid) + ")");
    const StandardErrorCapture errorCapture(log); // ends before `log`; acestep.cpp's diagnostics go to the log
    if (!errorCapture.active())
        log.warning("Standard error could not be captured; compute diagnostics are not logged");
    const ComputeLibraryLogRoute computeLibraryLog(log); // ends before `log`, also for messages logged at exit
    // Ends before the route: the backends load while the engine starts up and serves (plan §8.3).
    const ComputeBackendLoader backends(
        juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory(), log);
    if (!signalsHandled)
        log.warning("Stop signals could not be handled; the engine stops on request or when idle");

    const auto discoveryFile = locations.value().discoveryFile(product::engineProtocol);
    reportCrashMarker(discoveryFile, log);

    const auto token = generateSessionToken();
    if (!token.ok())
    {
        log.error(token.error().message);
        return exitFailure;
    }

    SettingsStore settings(locations.value().appData.getChildFile("settings.json"));
    if (const auto loaded = settings.load(); !loaded.ok())
        log.warning(loaded.error().message);
    CacheStore cache(locations.value().cache,
                     {locations.value().keptTakesDirectory(), locations.value().exportsDirectory()});
    cleanUpCache(cache, settings.get(), log);
    auto paths = PathGuard::create(locations.value().cache, locations.value().keptTakesDirectory(),
                                   locations.value().exportsDirectory());
    if (!paths.ok())
    {
        log.error(paths.error().message);
        return exitFailure;
    }
    TimingsStore timings(locations.value().appData.getChildFile("timings.json"));
    if (const auto loaded = timings.load(); !loaded.ok())
        log.warning(loaded.error().message);

    // The manifest is part of the engine; an incomplete one is refused (.claude/rules/engine.md).
    const auto& manifest = Manifest::embedded();
    if (!manifest.ok())
    {
        log.error(manifest.error().message);
        return exitFailure;
    }
    // Declared before the scheduler: download jobs use it until the scheduler has stopped.
    ModelManager models(manifest.value(), locations.value().models,
                        locations.value().appData.getChildFile("model-checks.json"));
    models.startVerifier();

    // ggml's device queries are not documented as thread-safe; requests and jobs probe one at a time.
    std::mutex probeMutex;
    const auto probe = [&]() -> std::optional<HardwareSnapshot>
    {
        if (!backends.names().has_value())
            return std::nullopt;
        const std::scoped_lock probing(probeMutex);
        return probeHardware();
    };

    // Declared before the scheduler: jobs use them until the scheduler has stopped.
    AceAdapter ace;
    AudioServices audio{.paths = &paths.value(),
                        .cache = &cache,
                        .models = &models,
                        .ace = &ace,
                        .timings = &timings,
                        .settings = &settings,
                        .log = &log,
                        .hardware = probe,
                        .studyMode = options.study};
    announceStudyMode(log, options.study);
    loadPromptLibrary(log);
    Scheduler scheduler;
    if (const auto registered = registerJobTypes(scheduler, models, audio); !registered.ok())
    {
        log.error(registered.error().message);
        return exitFailure;
    }
    SystemServices system{.settings = &settings, .timings = &timings, .hardware = probe};
    const auto idleTimeout = [&]
    {
        return options.idleTimeout.value_or(std::chrono::seconds(settings.get().idleShutdownSeconds));
    };

    std::atomic<bool> shutdownRequested{false};
    HttpServer server(token.value(),
                      HttpServer::Routes{.health =
                                             [&]
                                         {
                                             return healthJson(pid, startedSteady,
                                                               backends.names().value_or(std::vector<std::string>{}),
                                                               ace.activeDevice());
                                         },
                                         .shutdown = [&] { shutdownRequested = true; },
                                         .jobs = &scheduler,
                                         .system = &system,
                                         .models = &models,
                                         .unloadModels = [&ace] { ace.unloadModels(); },
                                         .prompts = &cache});

    const auto port = server.bind();
    if (!port.ok())
    {
        log.error(port.error().message);
        return exitFailure;
    }

    const EngineDiscovery discovery{.pid = pid,
                                    .port = port.value(),
                                    .token = token.value(),
                                    .version = product::version,
                                    .protocol = product::engineProtocol,
                                    .startedAt = iso8601Utc(startedWall)};
    if (const auto written = writeDiscoveryFile(discoveryFile, discovery); !written.ok())
    {
        log.error(written.error().message);
        return exitFailure;
    }
    log.info("Listening on 127.0.0.1:" + std::to_string(port.value()) + "; idle shutdown after "
             + std::to_string(idleTimeout().count()) + " s");

    std::atomic<bool> serving{true};
    std::string stopReason = "the server stopped";
    std::thread monitor(
        [&]
        {
            while (serving)
            {
                if (shutdownRequested)
                    stopReason = "shutdown requested";
                else if (stopSignal != 0)
                    stopReason = "stop signal received";
                else if (std::chrono::steady_clock::now() - server.lastActivity() >= idleTimeout()
                         && !scheduler.hasActiveJobs())
                    stopReason = "idle"; // plan §8.3: idle means no requests and no jobs
                else
                {
                    std::this_thread::sleep_for(monitorInterval);
                    continue;
                }
                // Repeat until serve() returns: a stop issued before the server started listening has no effect.
                while (serving)
                {
                    server.stop();
                    std::this_thread::sleep_for(monitorInterval);
                }
            }
        });

    const auto served = server.serve();
    serving = false;
    monitor.join();
    scheduler.stop(); // cancels what is still queued or running and waits for the handlers to return

    removeOwnDiscoveryFile(discoveryFile, token.value());
    if (!served.ok())
    {
        log.error(served.error().message);
        return exitFailure;
    }
    log.info("Engine stopped: " + stopReason);
    return exitSuccess;
}
} // namespace sideman::engine
