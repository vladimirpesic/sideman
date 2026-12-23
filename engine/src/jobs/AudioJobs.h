#pragma once

#include "common/Result.h"
#include "system/Hardware.h"

#include <functional>
#include <optional>

namespace sideman::engine
{
class AceAdapter;
class CacheStore;
class Log;
class ModelManager;
class PathGuard;
class Scheduler;
class SettingsStore;
class TimingsStore;
struct TierChoice;

// What the audio jobs use from the engine.
struct AudioServices
{
    PathGuard* paths = nullptr;
    CacheStore* cache = nullptr;
    ModelManager* models = nullptr;
    AceAdapter* ace = nullptr;
    TimingsStore* timings = nullptr;
    SettingsStore* settings = nullptr;
    Log* log = nullptr;
    // The computer as probed now, or nothing while the compute backends are still loading.
    std::function<std::optional<HardwareSnapshot>()> hardware;
    // audio.generate accepts its study settings (sideman-engine --study, plan §6.11).
    bool studyMode = false;
};

// Registers audio.analyze (light worker; the listen phase of plan §6.4), audio.generate (heavy worker; plan §6.7, §8.5;
// takes locked to the song by post-processing) and audio.fit_tempo (light worker; a take re-stretched to a new tempo)
// with their schemas (engine/src/http/schemas/audio-*.json). Paths are checked when a job is submitted
// (400 path_outside_allowed, file_not_found). Takes go to <cache>/results/<job id>/take<n>.wav; a song's encoding is
// kept in <cache>/analysis/<analysis id>/ and reused by generations that name it.
Result<void> registerAudioJobs(Scheduler& scheduler, AudioServices& services);

// How long one take of `durationSeconds` at `steps` is expected to take on the chosen device, from the timings measured
// there (plan §8.7): the performer's steps and the decoder's tiles; nothing before a take was measured.
std::optional<double> expectedTakeSeconds(const TimingsStore& timings, const TierChoice& choice, double durationSeconds,
                                          int steps);
} // namespace sideman::engine
