#pragma once

#include "app/Log.h"

#include <string>
#include <string_view>
#include <thread>

namespace sideman::engine
{
// Sends what the process writes to standard error into the engine log, one "compute: " line per line, while the object
// exists. acestep.cpp writes its diagnostics there (and, once its models load, ggml's as well), and plugins start the
// engine with standard error discarded, so without this they would be lost. Descriptions are never logged (plan §8.8):
// the text after "caption:" is replaced. Only one capture may exist at a time; it must not outlive `log`.
class StandardErrorCapture
{
public:
    explicit StandardErrorCapture(Log& log);
    ~StandardErrorCapture();

    StandardErrorCapture(const StandardErrorCapture&) = delete;
    StandardErrorCapture& operator=(const StandardErrorCapture&) = delete;
    StandardErrorCapture(StandardErrorCapture&&) = delete;
    StandardErrorCapture& operator=(StandardErrorCapture&&) = delete;

    // True when standard error is being captured (creating the pipe can fail; the engine then runs without it).
    [[nodiscard]] bool active() const noexcept { return savedDescriptor >= 0; }

    // A captured line as it is logged: descriptions removed.
    [[nodiscard]] static std::string redacted(std::string_view line);

private:
    void readLoop(int descriptor);

    Log& target;
    int savedDescriptor = -1;
    std::thread reader;
};
} // namespace sideman::engine
