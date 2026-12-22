#pragma once

namespace httplib
{
class Server;
}

namespace sideman::engine
{
class ModelManager;
class Scheduler;

// GET /v1/models (models.json) and POST /v1/models/download (models-download.json → job-created.json), plan §8.6.
// A download is a models.download job: its progress, pause, resume and cancel go through the job routes.
void addModelRoutes(httplib::Server& server, ModelManager& models, Scheduler& jobs);
} // namespace sideman::engine
