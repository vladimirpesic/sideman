#include "http/ModelRoutes.h"

#include "common/Json.h"
#include "http/HttpServer.h"
#include "http/Schemas.h"
#include "jobs/Scheduler.h"
#include "models/ModelDownloads.h"
#include "models/ModelManager.h"

#include <httplib.h>

#include <string>
#include <utility>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr const char* jsonType = "application/json";

void replyError(httplib::Response& response, int status, const Error& error,
                const std::vector<std::pair<std::string, std::string>>& details = {})
{
    response.status = status;
    response.set_content(errorBody(error.code, error.message, details), jsonType);
}

// The HTTP status of a failed delete.
int deleteStatus(const std::string& code)
{
    if (code == "unknown_set")
        return 400;
    if (code == "set_busy")
        return 409;
    return 500;
}

void addDeleteRoute(httplib::Server& server, ModelManager& models, Scheduler& jobs, std::function<void()> unloadModels)
{
    server.Post(
        "/v1/models/delete",
        [&models, &jobs, unload = std::move(unloadModels)](const httplib::Request& request, httplib::Response& response)
        {
            const auto body = json::Document::parse(request.body);
            const auto schema = embeddedSchema("models-delete.json");
            if (!schema.ok())
            {
                replyError(response, 500, schema.error());
                return;
            }
            if (!body.ok() || schema.value()->validate(body.value().root()))
            {
                replyError(response, 400, makeError("invalid_request", "The request body names no model set."));
                return;
            }
            if (jobs.hasActiveJobs())
            {
                replyError(response, 409, makeError("jobs_running", "Model files are deleted only while no job runs."));
                return;
            }
            if (unload)
                unload();
            const auto freed = models.removeSet(body.value().root()["set"].asString().value_or(""));
            if (!freed.ok())
            {
                replyError(response, deleteStatus(freed.error().code), freed.error());
                return;
            }
            const json::Writer writer;
            writer.root().set("freed_bytes", freed.value());
            response.set_content(writer.toString(), jsonType);
        });
}
} // namespace

void addModelRoutes(httplib::Server& server, ModelManager& models, Scheduler& jobs, std::function<void()> unloadModels)
{
    server.Get("/v1/models", [&models](const httplib::Request& /*request*/, httplib::Response& response)
               { response.set_content(models.reportJson(), jsonType); });

    server.Post("/v1/models/download",
                [&models, &jobs](const httplib::Request& request, httplib::Response& response)
                {
                    const auto body = json::Document::parse(request.body);
                    if (!body.ok())
                    {
                        replyError(response, 400, makeError("invalid_request", "The request body is not valid JSON."));
                        return;
                    }
                    const auto schema = embeddedSchema("models-download.json");
                    if (!schema.ok())
                    {
                        replyError(response, 500, schema.error());
                        return;
                    }
                    if (const auto problem = schema.value()->validate(body.value().root()))
                    {
                        replyError(response, 400,
                                   makeError("invalid_request",
                                             "The request body" + problem->path + " " + problem->problem + "."),
                                   {{"path", problem->path}, {"problem", problem->problem}});
                        return;
                    }
                    // Unknown sets are refused here rather than as a failed job.
                    const auto sets = resolveModelSets(models.manifest(), body.value().root()["sets"]);
                    if (!sets.ok())
                    {
                        replyError(response, 400, sets.error());
                        return;
                    }
                    const auto submitted = jobs.submit("models.download", body.value().root());
                    if (!submitted.ok())
                    {
                        replyError(response, submitted.error().code == "stopping" ? 503 : 500, submitted.error());
                        return;
                    }
                    const json::Writer writer;
                    writer.root().set("job_id", submitted.value()).set("state", "queued");
                    response.status = 202;
                    response.set_content(writer.toString(), jsonType);
                });

    addDeleteRoute(server, models, jobs, std::move(unloadModels));
}
} // namespace sideman::engine
