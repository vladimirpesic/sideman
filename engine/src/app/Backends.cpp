#include "app/Backends.h"

#include <ggml-backend.h>
#include <ggml.h>

#include <mutex>
#include <string_view>

namespace sideman::engine
{
namespace
{
// ggml writes a message in fragments (continuations use GGML_LOG_LEVEL_CONT); whole lines go to the log.
struct ComputeLibraryLog
{
    Log* log = nullptr;
    std::mutex mutex;
    std::string pending;
    Log::Level pendingLevel = Log::Level::info;
};

ComputeLibraryLog& computeLibraryLog()
{
    static ComputeLibraryLog state;
    return state;
}

Log::Level levelFor(ggml_log_level level, Log::Level previous) noexcept
{
    switch (level)
    {
    case GGML_LOG_LEVEL_ERROR:
        return Log::Level::error;
    case GGML_LOG_LEVEL_WARN:
        return Log::Level::warning;
    case GGML_LOG_LEVEL_CONT:
        return previous;
    case GGML_LOG_LEVEL_NONE:
    case GGML_LOG_LEVEL_DEBUG:
    case GGML_LOG_LEVEL_INFO:
        return Log::Level::info;
    }
    return Log::Level::info;
}

void forwardComputeLibraryLog(ggml_log_level level, const char* text, void* /*userData*/)
{
    if (level == GGML_LOG_LEVEL_DEBUG || text == nullptr)
        return;
    auto& state = computeLibraryLog();
    const std::scoped_lock lock(state.mutex);
    state.pendingLevel = levelFor(level, state.pendingLevel);
    state.pending += text;
    std::size_t newline = 0;
    while ((newline = state.pending.find('\n')) != std::string::npos)
    {
        const std::string_view line(state.pending.data(), newline);
        if (!line.empty() && state.log != nullptr)
            state.log->write(state.pendingLevel, std::string("compute: ") + std::string(line));
        state.pending.erase(0, newline + 1);
    }
}
} // namespace

ComputeLibraryLogRoute::ComputeLibraryLogRoute(Log& log)
{
    auto& state = computeLibraryLog();
    {
        const std::scoped_lock lock(state.mutex);
        state.log = &log;
        state.pending.clear();
    }
    ggml_log_set(forwardComputeLibraryLog, nullptr);
}

ComputeLibraryLogRoute::~ComputeLibraryLogRoute()
{
    ggml_log_set(nullptr, nullptr); // ggml's default: standard error
    auto& state = computeLibraryLog();
    const std::scoped_lock lock(state.mutex);
    state.log = nullptr;
    state.pending.clear();
}

std::vector<std::string> loadComputeBackends(const juce::File& directory)
{
    ggml_backend_load_all_from_path(directory.getFullPathName().toRawUTF8());

    std::vector<std::string> names;
    const auto count = ggml_backend_reg_count();
    names.reserve(count);
    for (std::size_t index = 0; index < count; ++index)
        names.emplace_back(ggml_backend_reg_name(ggml_backend_reg_get(index)));
    return names;
}
} // namespace sideman::engine
