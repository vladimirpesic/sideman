#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string_view>

namespace sideman::engine
{
// The engine's log file, <logs>/engine.log, rotated by size: when it would exceed `maxBytes` it becomes engine.1.log,
// older files move up by one, and only `keptFiles` files remain. Thread-safe. Descriptions written by users are never
// passed to it unless verbose logging is on (plan §8.8).
class Log
{
public:
    enum class Level
    {
        info,
        warning,
        error
    };

    static constexpr std::int64_t defaultMaxBytes = std::int64_t{5} * 1024 * 1024;
    static constexpr int defaultKeptFiles = 5;

    explicit Log(juce::File directory, std::int64_t maxBytes = defaultMaxBytes, int keptFiles = defaultKeptFiles);

    // Creates the folder and opens engine.log for appending.
    Result<void> open();

    void write(Level level, std::string_view message);

    void info(std::string_view message) { write(Level::info, message); }

    void warning(std::string_view message) { write(Level::warning, message); }

    void error(std::string_view message) { write(Level::error, message); }

    [[nodiscard]] juce::File currentFile() const;

private:
    [[nodiscard]] juce::File rotatedFile(int index) const;
    void rotate();
    Result<void> openStream();

    juce::File folder;
    std::int64_t limit;
    int kept;
    std::mutex mutex;
    std::unique_ptr<juce::FileOutputStream> stream;
};
} // namespace sideman::engine
