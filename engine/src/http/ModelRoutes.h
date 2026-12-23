#pragma once

#include <functional>

namespace httplib
{
class Server;
}

namespace sideman::engine
{
class ModelManager;
class Scheduler;

// GET /v1/models (models.json), POST /v1/models/download (models-download.json → job-created.json) and POST
// /v1/models/delete (models-delete.json → models-delete-result.json), plan §8.6. A download is a models.download job:
// its progress, pause, resume and cancel go through the job routes. A delete is refused while jobs are queued or
// running (409 jobs_running), unloads the models (`unloadModels`), then removes the set's files that no other ready
// set uses.
void addModelRoutes(httplib::Server& server, ModelManager& models, Scheduler& jobs, std::function<void()> unloadModels);
} // namespace sideman::engine
