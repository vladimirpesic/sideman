#pragma once

#include "common/Result.h"

namespace sideman::engine
{
class Scheduler;
struct AudioServices;

// Registers audio.transcribe (light worker; plan §8.10, task P8.6) with its schema (audio-transcribe.json): a pitched
// take → <take>.notes.json beside it (in the cache or among the kept takes). The take is read, mixed to mono and
// brought to 22 050 Hz; the transcriber's activation maps (on half the cores, cancellable between windows) become
// note events with the instrument's profile, then played notes, the key (the request's, else from the notes), the
// quantised notation and the statistics. The take itself is never changed.
Result<void> registerTranscribeJob(Scheduler& scheduler, AudioServices& services);
} // namespace sideman::engine
