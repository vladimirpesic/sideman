#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace sideman::engine
{
// Measured time per unit of work (a diffusion step, a generated code, a decoded tile …) per device, in
// <app data>/timings.json (plan §8.7, engine/src/http/schemas/timings.json). Time estimates are made from them.
// Each measurement moves the stored value a third of the way towards it, so the estimate follows the computer's
// current speed without jumping on one slow run. Thread-safe.
class TimingsStore
{
public:
    explicit TimingsStore(juce::File file);

    // Reads the file; a missing file means nothing is measured yet. An invalid file is moved aside to
    // timings.json.invalid and measuring starts again; the returned error says why, for the log.
    Result<void> load();

    // Adds a measurement and saves the file; error "io_error". `device` is TierChoice::timingsKey().
    Result<void> record(std::string_view device, std::string_view measure, double seconds);

    // The measured seconds per unit, or nothing before the first measurement.
    [[nodiscard]] std::optional<double> estimate(std::string_view device, std::string_view measure) const;

private:
    struct Entry
    {
        double seconds = 0.0;
        std::int64_t samples = 0;
    };

    [[nodiscard]] std::string toJson() const; // the caller holds `mutex`

    juce::File path;
    mutable std::mutex mutex;
    std::map<std::string, std::map<std::string, Entry, std::less<>>, std::less<>> devices;
};
} // namespace sideman::engine
