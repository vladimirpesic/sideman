#pragma once

#include "common/Json.h"
#include "common/Result.h"
#include "jobs/Scheduler.h"
#include "models/ModelManager.h"

#include <vector>

namespace sideman::engine
{
// The sets named by a JSON array of set IDs, in order and without repeats; error "unknown_model_set".
Result<std::vector<const ModelSet*>> resolveModelSets(const Manifest& manifest, json::Value setIds);

// The models.download job type (plan §8.6; params and result in engine/src/http/schemas/models-download*.json): on
// the download worker, pausable. It checks what is already present (phase "verifying"), refuses to start without
// enough free space (error "insufficient_space"), then downloads the missing files with resume (phase "download",
// step and total in bytes, ETA from the measured rate) and records each verified file. A truncated file is continued
// rather than downloaded again. Errors also include those of downloadFile() and "models_folder_unwritable".
Result<JobType> modelDownloadJobType(ModelManager& models);

// Free space the download leaves on the volume beyond the files themselves.
inline constexpr std::int64_t downloadSpaceMargin = std::int64_t{256} << 20;
} // namespace sideman::engine
