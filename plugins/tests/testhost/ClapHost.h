// sideman-testhost's CLAP host (plan §9.2, §10.2 T5). JUCE cannot host CLAP, so the test host loads CLAP plugins
// through the CLAP C API and provides the host side of the extensions that a JUCE-based CLAP uses.
#pragma once

#include <juce_core/juce_core.h>

#include <clap/clap.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace sideman::testhost
{
// Parameter value changes at sample 0: the input events of one process() or flush() call.
class ParameterChanges
{
public:
    ParameterChanges() = default;
    ~ParameterChanges() = default;

    // The event list refers to this object.
    ParameterChanges(const ParameterChanges&) = delete;
    ParameterChanges& operator=(const ParameterChanges&) = delete;
    ParameterChanges(ParameterChanges&&) = delete;
    ParameterChanges& operator=(ParameterChanges&&) = delete;

    void add(const clap_param_info& parameter, double value);

    [[nodiscard]] const clap_input_events* events() const noexcept { return &list; }

private:
    static std::uint32_t size(const clap_input_events* list);
    static const clap_event_header_t* get(const clap_input_events* list, std::uint32_t index);

    std::vector<clap_event_param_value> values;
    clap_input_events list{.ctx = this, .size = size, .get = get};
};

// Output events the test host does not need: every event is accepted and dropped.
[[nodiscard]] const clap_output_events* ignoredOutputEvents() noexcept;

// A CLAP library (a .clap file, or a .clap bundle on macOS), loaded and initialised until the object is destroyed.
class ClapLibrary
{
public:
    ClapLibrary() = default;
    ~ClapLibrary();

    ClapLibrary(const ClapLibrary&) = delete;
    ClapLibrary& operator=(const ClapLibrary&) = delete;
    ClapLibrary(ClapLibrary&&) = delete;
    ClapLibrary& operator=(ClapLibrary&&) = delete;

    // Loads the library at `clap` and initialises its entry point. Returns an empty string, or what went wrong.
    [[nodiscard]] std::string load(const juce::File& clap);

    // The plugin factory; nullptr until load() has succeeded.
    [[nodiscard]] const clap_plugin_factory* factory() const noexcept { return pluginFactory; }

private:
    juce::DynamicLibrary library;
    const clap_plugin_entry* entry = nullptr;
    const clap_plugin_factory* pluginFactory = nullptr;
};

// One plugin instance and the host it talks to. The thread that creates the object is the host's main thread;
// process() runs on a separate audio thread (runOnAudioThread), as in a real host.
class ClapInstance
{
public:
    // Creates and initialises the plugin `pluginId`; plugin() is nullptr when either step fails.
    ClapInstance(const clap_plugin_factory& factory, const char* pluginId);
    ~ClapInstance();

    ClapInstance(const ClapInstance&) = delete;
    ClapInstance& operator=(const ClapInstance&) = delete;
    ClapInstance(ClapInstance&&) = delete;
    ClapInstance& operator=(ClapInstance&&) = delete;

    [[nodiscard]] const clap_plugin* plugin() const noexcept { return instance; }

    // The plugin's extension `id` (e.g. CLAP_EXT_AUDIO_PORTS) as `Extension`, or nullptr.
    template <typename Extension>
    [[nodiscard]] const Extension* extension(const char* id) const
    {
        return instance == nullptr ? nullptr : static_cast<const Extension*>(instance->get_extension(instance, id));
    }

    // Serves the host side for `duration`: the test host's own message loop, main-thread callbacks and parameter
    // flushes the plugin asked for, due timers and readable file descriptors (Linux).
    void pump(std::chrono::milliseconds duration);

    // Runs `work` on a new audio thread and waits until it has finished.
    template <typename Work>
    void runOnAudioThread(Work&& work)
    {
        std::thread audio(
            [this, &work]
            {
                audioThread = std::this_thread::get_id();
                std::forward<Work>(work)();
                audioThread = std::thread::id{};
            });
        audio.join();
    }

private:
    struct Timer
    {
        clap_id id;
        std::chrono::milliseconds period;
        std::chrono::steady_clock::time_point due;
    };

    struct FileDescriptor
    {
        int fd;
        clap_posix_fd_flags_t flags;
    };

    static ClapInstance& from(const clap_host* host);
    static const void* getExtension(const clap_host* host, const char* id);
    static void requestRestart(const clap_host* host);
    static void requestProcess(const clap_host* host);
    static void requestCallback(const clap_host* host);
    static bool isMainThread(const clap_host* host);
    static bool isAudioThread(const clap_host* host);
    static void log(const clap_host* host, clap_log_severity severity, const char* message);
    static void rescanParameters(const clap_host* host, clap_param_rescan_flags flags);
    static void clearParameter(const clap_host* host, clap_id id, clap_param_clear_flags flags);
    static void requestParameterFlush(const clap_host* host);
    static void markStateDirty(const clap_host* host);
    static void latencyChanged(const clap_host* host);
    static bool isAudioPortRescanFlagSupported(const clap_host* host, std::uint32_t flag);
    static void rescanAudioPorts(const clap_host* host, std::uint32_t flags);
    static void guiResizeHintsChanged(const clap_host* host);
    static bool guiRequestResize(const clap_host* host, std::uint32_t width, std::uint32_t height);
    static bool guiRequestShow(const clap_host* host);
    static bool guiRequestHide(const clap_host* host);
    static void guiClosed(const clap_host* host, bool wasDestroyed);
    static bool registerTimer(const clap_host* host, std::uint32_t periodMs, clap_id* timerId);
    static bool unregisterTimer(const clap_host* host, clap_id timerId);
    static bool registerFd(const clap_host* host, int fd, clap_posix_fd_flags_t flags);
    static bool modifyFd(const clap_host* host, int fd, clap_posix_fd_flags_t flags);
    static bool unregisterFd(const clap_host* host, int fd);

    void serveOnce();
    void runTimers();
    void runFileDescriptors();

    clap_host host{};
    const clap_plugin* instance = nullptr;
    std::thread::id mainThread = std::this_thread::get_id();
    std::atomic<std::thread::id> audioThread;
    std::atomic<bool> callbackRequested{false};
    std::atomic<bool> flushRequested{false};
    std::vector<Timer> timers;
    std::vector<FileDescriptor> fileDescriptors;
    clap_id nextTimerId = 1;
};
} // namespace sideman::testhost
