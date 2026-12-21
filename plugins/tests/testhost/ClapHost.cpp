#include "ClapHost.h"

#include <juce_events/juce_events.h>
#include <sideman/Product.h>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <iterator>
#include <mutex>
#include <string_view>

#if !defined(_WIN32)
#include <poll.h>
#endif

namespace sideman::testhost
{
namespace
{
std::uint32_t noInputEventCount(const clap_input_events* /*list*/)
{
    return 0;
}

const clap_event_header_t* noInputEvent(const clap_input_events* /*list*/, std::uint32_t /*index*/)
{
    return nullptr;
}

bool dropOutputEvent(const clap_output_events* /*list*/, const clap_event_header_t* /*event*/)
{
    return true;
}

const clap_input_events emptyInput{.ctx = nullptr, .size = noInputEventCount, .get = noInputEvent};
const clap_output_events droppedOutput{.ctx = nullptr, .try_push = dropOutputEvent};

std::mutex& logMutex()
{
    static std::mutex mutex;
    return mutex;
}
} // namespace

const clap_output_events* ignoredOutputEvents() noexcept
{
    return &droppedOutput;
}

// --- ParameterChanges
// -------------------------------------------------------------------------------------------------

void ParameterChanges::add(const clap_param_info& parameter, double value)
{
    clap_event_param_value event{};
    event.header.size = sizeof(clap_event_param_value);
    event.header.time = 0;
    event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    event.header.type = CLAP_EVENT_PARAM_VALUE;
    event.header.flags = 0;
    event.param_id = parameter.id;
    event.cookie = parameter.cookie;
    event.note_id = -1;
    event.port_index = -1;
    event.channel = -1;
    event.key = -1;
    event.value = value;
    values.push_back(event);
}

std::uint32_t ParameterChanges::size(const clap_input_events* list)
{
    return static_cast<std::uint32_t>(static_cast<const ParameterChanges*>(list->ctx)->values.size());
}

const clap_event_header_t* ParameterChanges::get(const clap_input_events* list, std::uint32_t index)
{
    const auto& values = static_cast<const ParameterChanges*>(list->ctx)->values;
    return index < values.size() ? &values[index].header : nullptr;
}

// --- ClapLibrary
// ------------------------------------------------------------------------------------------------------

ClapLibrary::~ClapLibrary()
{
    if (entry != nullptr)
        entry->deinit();
    library.close();
}

std::string ClapLibrary::load(const juce::File& clap)
{
    // A .clap bundle (macOS) keeps its binary in Contents/MacOS; on Windows and Linux the .clap file is the binary.
    const auto binary =
        clap.isDirectory()
            ? clap.getChildFile("Contents").getChildFile("MacOS").getChildFile(clap.getFileNameWithoutExtension())
            : clap;
    if (!library.open(binary.getFullPathName()))
        return "cannot load " + binary.getFullPathName().toStdString();
    const auto* candidate = static_cast<const clap_plugin_entry*>(library.getFunction("clap_entry"));
    if (candidate == nullptr)
        return binary.getFullPathName().toStdString() + " has no clap_entry";
    if (!clap_version_is_compatible(candidate->clap_version))
        return "the plugin's CLAP version is not compatible with the test host's";
    if (!candidate->init(clap.getFullPathName().toRawUTF8()))
        return "the plugin's entry point did not initialise";
    entry = candidate;
    pluginFactory = static_cast<const clap_plugin_factory*>(entry->get_factory(std::data(CLAP_PLUGIN_FACTORY_ID)));
    if (pluginFactory == nullptr)
        return "the plugin library has no plugin factory";
    return {};
}

// --- ClapInstance
// -----------------------------------------------------------------------------------------------------

ClapInstance::ClapInstance(const clap_plugin_factory& factory, const char* pluginId)
{
    host.clap_version = CLAP_VERSION;
    host.host_data = this;
    host.name = "sideman-testhost";
    host.vendor = product::company;
    host.url = "";
    host.version = product::version;
    host.get_extension = getExtension;
    host.request_restart = requestRestart;
    host.request_process = requestProcess;
    host.request_callback = requestCallback;

    const auto* created = factory.create_plugin(&factory, &host, pluginId);
    if (created == nullptr)
        return;
    if (!created->init(created))
    {
        created->destroy(created);
        return;
    }
    instance = created;
}

ClapInstance::~ClapInstance()
{
    if (instance != nullptr)
        instance->destroy(instance);
}

void ClapInstance::pump(std::chrono::milliseconds duration)
{
    const auto end = std::chrono::steady_clock::now() + duration;
    serveOnce();
    while (std::chrono::steady_clock::now() < end)
        serveOnce();
}

void ClapInstance::serveOnce()
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
    if (instance == nullptr)
        return;
    if (callbackRequested.exchange(false))
        instance->on_main_thread(instance);
    if (flushRequested.exchange(false))
    {
        if (const auto* parameters = extension<clap_plugin_params>(std::data(CLAP_EXT_PARAMS)); parameters != nullptr)
            parameters->flush(instance, &emptyInput, &droppedOutput);
    }
    runTimers();
    runFileDescriptors();
}

void ClapInstance::runTimers()
{
    const auto* support = extension<clap_plugin_timer_support>(std::data(CLAP_EXT_TIMER_SUPPORT));
    if (support == nullptr)
        return;
    // A timer callback may register or unregister timers, so the due timers are collected first.
    const auto now = std::chrono::steady_clock::now();
    std::vector<clap_id> due;
    for (auto& timer : timers)
    {
        if (timer.due <= now)
        {
            due.push_back(timer.id);
            timer.due = now + timer.period;
        }
    }
    for (const auto id : due)
        support->on_timer(instance, id);
}

void ClapInstance::runFileDescriptors()
{
#if !defined(_WIN32)
    const auto* support = extension<clap_plugin_posix_fd_support>(std::data(CLAP_EXT_POSIX_FD_SUPPORT));
    if (support == nullptr || fileDescriptors.empty())
        return;
    std::vector<pollfd> polled;
    polled.reserve(fileDescriptors.size());
    nfds_t count = 0; // nfds_t differs between platforms, so it is counted rather than converted
    for (const auto& entry : fileDescriptors)
    {
        int events = 0;
        if ((entry.flags & CLAP_POSIX_FD_READ) != 0)
            events |= POLLIN;
        if ((entry.flags & CLAP_POSIX_FD_WRITE) != 0)
            events |= POLLOUT;
        polled.push_back(pollfd{.fd = entry.fd, .events = static_cast<short>(events), .revents = 0});
        ++count;
    }
    if (::poll(polled.data(), count, 0) <= 0)
        return;
    for (const auto& result : polled)
    {
        clap_posix_fd_flags_t flags = 0;
        if ((result.revents & POLLIN) != 0)
            flags |= CLAP_POSIX_FD_READ;
        if ((result.revents & POLLOUT) != 0)
            flags |= CLAP_POSIX_FD_WRITE;
        if ((result.revents & (POLLERR | POLLHUP)) != 0)
            flags |= CLAP_POSIX_FD_ERROR;
        if (flags != 0)
            support->on_fd(instance, result.fd, flags);
    }
#endif
}

// --- Host callbacks
// ---------------------------------------------------------------------------------------------------

ClapInstance& ClapInstance::from(const clap_host* host)
{
    return *static_cast<ClapInstance*>(host->host_data);
}

const void* ClapInstance::getExtension(const clap_host* /*host*/, const char* id)
{
    static const clap_host_thread_check threadCheck{.is_main_thread = isMainThread, .is_audio_thread = isAudioThread};
    static const clap_host_log logging{.log = log};
    static const clap_host_params parameters{
        .rescan = rescanParameters, .clear = clearParameter, .request_flush = requestParameterFlush};
    static const clap_host_state state{.mark_dirty = markStateDirty};
    static const clap_host_latency latency{.changed = latencyChanged};
    static const clap_host_audio_ports audioPorts{.is_rescan_flag_supported = isAudioPortRescanFlagSupported,
                                                  .rescan = rescanAudioPorts};
    static const clap_host_gui gui{.resize_hints_changed = guiResizeHintsChanged,
                                   .request_resize = guiRequestResize,
                                   .request_show = guiRequestShow,
                                   .request_hide = guiRequestHide,
                                   .closed = guiClosed};
    static const clap_host_timer_support timerSupport{.register_timer = registerTimer,
                                                      .unregister_timer = unregisterTimer};

    if (id == nullptr)
        return nullptr;
    const std::string_view name(id);
    if (name == std::data(CLAP_EXT_THREAD_CHECK))
        return &threadCheck;
    if (name == std::data(CLAP_EXT_LOG))
        return &logging;
    if (name == std::data(CLAP_EXT_PARAMS))
        return &parameters;
    if (name == std::data(CLAP_EXT_STATE))
        return &state;
    if (name == std::data(CLAP_EXT_LATENCY))
        return &latency;
    if (name == std::data(CLAP_EXT_AUDIO_PORTS))
        return &audioPorts;
    if (name == std::data(CLAP_EXT_GUI))
        return &gui;
    if (name == std::data(CLAP_EXT_TIMER_SUPPORT))
        return &timerSupport;
#if !defined(_WIN32)
    static const clap_host_posix_fd_support posixFdSupport{
        .register_fd = registerFd, .modify_fd = modifyFd, .unregister_fd = unregisterFd};
    if (name == std::data(CLAP_EXT_POSIX_FD_SUPPORT))
        return &posixFdSupport;
#endif
    return nullptr;
}

void ClapInstance::requestRestart(const clap_host* /*host*/) {}

void ClapInstance::requestProcess(const clap_host* /*host*/) {}

void ClapInstance::requestCallback(const clap_host* host)
{
    from(host).callbackRequested = true;
}

bool ClapInstance::isMainThread(const clap_host* host)
{
    return std::this_thread::get_id() == from(host).mainThread;
}

bool ClapInstance::isAudioThread(const clap_host* host)
{
    return std::this_thread::get_id() == from(host).audioThread.load();
}

void ClapInstance::log(const clap_host* /*host*/, clap_log_severity severity, const char* message)
{
    if (severity == CLAP_LOG_DEBUG || message == nullptr)
        return;
    const std::scoped_lock lock(logMutex());
    std::cout << "  plugin log (severity " << severity << "): " << message << '\n';
}

void ClapInstance::rescanParameters(const clap_host* /*host*/, clap_param_rescan_flags /*flags*/) {}

void ClapInstance::clearParameter(const clap_host* /*host*/, clap_id /*id*/, clap_param_clear_flags /*flags*/) {}

void ClapInstance::requestParameterFlush(const clap_host* host)
{
    from(host).flushRequested = true;
}

void ClapInstance::markStateDirty(const clap_host* /*host*/) {}

void ClapInstance::latencyChanged(const clap_host* /*host*/) {}

bool ClapInstance::isAudioPortRescanFlagSupported(const clap_host* /*host*/, std::uint32_t /*flag*/)
{
    return false;
}

void ClapInstance::rescanAudioPorts(const clap_host* /*host*/, std::uint32_t /*flags*/) {}

void ClapInstance::guiResizeHintsChanged(const clap_host* /*host*/) {}

bool ClapInstance::guiRequestResize(const clap_host* /*host*/, std::uint32_t /*width*/, std::uint32_t /*height*/)
{
    return false;
}

bool ClapInstance::guiRequestShow(const clap_host* /*host*/)
{
    return false;
}

bool ClapInstance::guiRequestHide(const clap_host* /*host*/)
{
    return false;
}

void ClapInstance::guiClosed(const clap_host* /*host*/, bool /*wasDestroyed*/) {}

bool ClapInstance::registerTimer(const clap_host* host, std::uint32_t periodMs, clap_id* timerId)
{
    if (timerId == nullptr)
        return false;
    auto& self = from(host);
    const std::chrono::milliseconds period{std::max<std::uint32_t>(periodMs, 1)};
    self.timers.push_back(
        Timer{.id = self.nextTimerId, .period = period, .due = std::chrono::steady_clock::now() + period});
    *timerId = self.nextTimerId++;
    return true;
}

bool ClapInstance::unregisterTimer(const clap_host* host, clap_id timerId)
{
    return std::erase_if(from(host).timers, [timerId](const Timer& timer) { return timer.id == timerId; }) > 0;
}

bool ClapInstance::registerFd(const clap_host* host, int fd, clap_posix_fd_flags_t flags)
{
    auto& self = from(host);
    if (std::ranges::any_of(self.fileDescriptors, [fd](const FileDescriptor& entry) { return entry.fd == fd; }))
        return false;
    self.fileDescriptors.push_back(FileDescriptor{.fd = fd, .flags = flags});
    return true;
}

bool ClapInstance::modifyFd(const clap_host* host, int fd, clap_posix_fd_flags_t flags)
{
    for (auto& entry : from(host).fileDescriptors)
    {
        if (entry.fd == fd)
        {
            entry.flags = flags;
            return true;
        }
    }
    return false;
}

bool ClapInstance::unregisterFd(const clap_host* host, int fd)
{
    return std::erase_if(from(host).fileDescriptors, [fd](const FileDescriptor& entry) { return entry.fd == fd; }) > 0;
}
} // namespace sideman::testhost
