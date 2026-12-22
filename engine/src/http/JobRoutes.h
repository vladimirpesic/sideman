#pragma once

namespace httplib
{
class Server;
}

namespace sideman::engine
{
class Scheduler;

// The job routes of plan §8.6: POST /v1/jobs, GET /v1/jobs/{id}?wait_ms=N&since=V, POST /v1/jobs/{id}/pause and
// /resume, DELETE /v1/jobs/{id}. Bodies follow engine/src/http/schemas/job-*.json.
void addJobRoutes(httplib::Server& server, Scheduler& scheduler);
} // namespace sideman::engine
