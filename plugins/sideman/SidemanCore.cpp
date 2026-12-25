#include "SidemanCore.h"

#include <sideman/Product.h>

#include <chrono>
#include <thread>

namespace sideman
{
namespace
{
std::optional<EngineLauncher> makeLauncher(const juce::File& engineExecutable, const Result<StorageLocations>& storage)
{
    if (!storage.ok())
        return std::nullopt;
    return EngineLauncher(engineExecutable, storage.value(), product::engineProtocol);
}

std::string storageErrorCode(const Result<StorageLocations>& storage)
{
    return storage.ok() ? std::string{} : storage.error().code;
}
} // namespace

SidemanCore::SidemanCore(const juce::File& engineExecutable, const Result<StorageLocations>& storage)
    : juce::Thread("Sideman engine connection")
    , launcher(makeLauncher(engineExecutable, storage))
    , storageError(storageErrorCode(storage))
    , tracker([this] { return connectForJobs(); })
{
}

SidemanCore::~SidemanCore()
{
    alive->store(false);
    requests.removeAllJobs(true, 5000);
    tracker.cancelAll(); // the plugin is removed: the engine stops working on this instance's jobs
    signalThreadShouldExit();
    notify();
    stopThread(15000);
    broadcaster.removeAllChangeListeners();
    jobBroadcaster.removeAllChangeListeners();
}

juce::File SidemanCore::bundledEngineExecutable()
{
    return engineInPluginPackage(juce::File::getSpecialLocation(juce::File::currentExecutableFile));
}

void SidemanCore::setEngineWatched(bool shouldWatch)
{
    {
        const std::scoped_lock lock(mutex);
        watched = shouldWatch;
        if (!shouldWatch || pending == Request::restart)
            return;
        pending = Request::connect;
    }
    if (!isThreadRunning())
        startThread(juce::Thread::Priority::low);
    notify();
}

void SidemanCore::restartEngine()
{
    {
        const std::scoped_lock lock(mutex);
        pending = Request::restart;
    }
    if (!isThreadRunning())
        startThread(juce::Thread::Priority::low);
    notify();
}

SidemanCore::EngineStatus SidemanCore::engineStatus() const
{
    const std::scoped_lock lock(mutex);
    return status;
}

void SidemanCore::setStatus(EngineStatus newStatus)
{
    {
        const std::scoped_lock lock(mutex);
        status = std::move(newStatus);
    }
    broadcaster.sendChangeMessage();
}

std::string SidemanCore::submitJob(std::string type, std::string params)
{
    auto id = tracker.submit(std::move(type), std::move(params));
    if (!isThreadRunning())
        startThread(juce::Thread::Priority::low);
    notify();
    return id;
}

void SidemanCore::run()
{
    while (!threadShouldExit())
    {
        // Jobs are followed with long-polls while there are any; the health check waits meanwhile.
        if (tracker.busy())
        {
            if (tracker.poll(std::chrono::milliseconds(jobPollMs)))
                jobBroadcaster.sendChangeMessage();
            if (!tracker.busy())
                jobBroadcaster.sendChangeMessage();
            wait(jobIdleMs);
            continue;
        }
        Request request = Request::none;
        bool isWatched = false;
        {
            const std::scoped_lock lock(mutex);
            std::swap(request, pending);
            isWatched = watched;
        }

        if (request == Request::connect)
            connect(EngineState::starting);
        else if (request == Request::restart)
            restart();
        else if (isWatched && engineStatus().state == EngineState::ready)
            checkHealth();

        wait(healthCheckIntervalMs);
    }
}

void SidemanCore::connect(EngineState whileConnecting)
{
    if (!launcher.has_value())
    {
        setStatus({.state = EngineState::failed, .errorCode = storageError, .activeDevice = std::nullopt});
        return;
    }
    setStatus({.state = whileConnecting, .errorCode = {}, .activeDevice = std::nullopt});

    auto connection = launcher->connect([this] { return threadShouldExit(); });
    if (!connection.ok())
    {
        {
            const std::scoped_lock lock(mutex);
            client.reset();
        }
        if (connection.error().code != "cancelled")
            setStatus(
                {.state = EngineState::failed, .errorCode = connection.error().code, .activeDevice = std::nullopt});
        return;
    }

    const auto device = connection.value().health.activeDevice;
    {
        const std::scoped_lock lock(mutex);
        client.emplace(std::move(connection).value().client);
    }
    setStatus({.state = EngineState::ready, .errorCode = {}, .activeDevice = device});
}

void SidemanCore::restart()
{
    if (!launcher.has_value())
    {
        setStatus({.state = EngineState::failed, .errorCode = storageError, .activeDevice = std::nullopt});
        return;
    }
    setStatus({.state = EngineState::restarting, .errorCode = {}, .activeDevice = std::nullopt});

    // Ask the running engine (if any) to stop, and wait until it has removed its discovery file.
    if (const auto running = launcher->discover(); running.ok())
    {
        if (running.value().client.shutdown().ok())
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (launcher->discover().ok() && std::chrono::steady_clock::now() < deadline && !threadShouldExit())
                std::this_thread::sleep_for(EngineLauncher::pollInterval);
        }
    }
    connect(EngineState::restarting);
}

// The job tracker's way to the engine: finds or starts it like connect(), and keeps the status up to date.
void SidemanCore::get(std::string path, ResponseHandler done)
{
    request(Method::get, std::move(path), {}, std::move(done));
}

void SidemanCore::post(std::string path, std::string body, ResponseHandler done)
{
    request(Method::post, std::move(path), std::move(body), std::move(done));
}

void SidemanCore::put(std::string path, std::string body, ResponseHandler done)
{
    request(Method::put, std::move(path), std::move(body), std::move(done));
}

void SidemanCore::request(Method method, std::string path, std::string body, ResponseHandler done)
{
    std::optional<EngineClient> current;
    {
        const std::scoped_lock lock(mutex);
        current = client;
    }
    requests.addJob(
        [method, current, path = std::move(path), body = std::move(body), done = std::move(done),
         flag = alive]() mutable
        {
            auto result = Result<std::string>(makeError("engine_not_running", "The sound engine is not running."));
            if (current.has_value())
            {
                switch (method)
                {
                case Method::get:
                    result = current->get(path);
                    break;
                case Method::post:
                    result = current->post(path, body);
                    break;
                case Method::put:
                    result = current->put(path, body);
                    break;
                }
            }
            juce::MessageManager::callAsync(
                [done = std::move(done), result = std::move(result), flag]() mutable
                {
                    if (flag->load())
                        done(std::move(result));
                });
        });
}

Result<EngineClient> SidemanCore::connectForJobs()
{
    if (!launcher.has_value())
        return makeError(storageError, "The per-user folders are not available.");
    auto connection = launcher->connect([this] { return threadShouldExit(); });
    if (!connection.ok())
    {
        if (connection.error().code != "cancelled")
            setStatus(
                {.state = EngineState::failed, .errorCode = connection.error().code, .activeDevice = std::nullopt});
        return connection.error();
    }
    const auto device = connection.value().health.activeDevice;
    auto engineClient = connection.value().client;
    {
        const std::scoped_lock lock(mutex);
        client.emplace(engineClient);
    }
    setStatus({.state = EngineState::ready, .errorCode = {}, .activeDevice = device});
    return engineClient;
}

void SidemanCore::checkHealth()
{
    std::optional<EngineClient> current;
    {
        const std::scoped_lock lock(mutex);
        current = client;
    }
    if (!current.has_value())
        return;

    const auto health = current->health();
    if (health.ok())
    {
        if (health.value().activeDevice != engineStatus().activeDevice)
            setStatus({.state = EngineState::ready, .errorCode = {}, .activeDevice = health.value().activeDevice});
        return;
    }
    // The engine stopped (idle shutdown, crash or another plugin's restart): find or start it again.
    connect(EngineState::starting);
}
} // namespace sideman
