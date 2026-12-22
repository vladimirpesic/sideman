#include "http/JobRoutes.h"

#include "common/Json.h"
#include "http/HttpServer.h"
#include "http/Schemas.h"
#include "jobs/Scheduler.h"

#include <httplib.h>

#include <charconv>
#include <chrono>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr const char* jsonType = "application/json";
constexpr std::int64_t maxWaitMs = 30'000; // plan §8.6: long-poll at most 30 s

int statusFor(const Error& error)
{
    if (error.code == "job_not_found")
        return 404;
    if (error.code == "job_not_pausable" || error.code == "job_state_conflict")
        return 409;
    if (error.code == "stopping")
        return 503;
    if (error.code == "unknown_job_type" || error.code == "invalid_params" || error.code == "invalid_request"
        || error.code == "invalid_query" || error.code == "path_outside_allowed" || error.code == "file_not_found"
        || error.code == "analysis_not_found" || error.code == "song_too_long")
        return 400;
    return 500;
}

void reply(httplib::Response& response, const Result<JobSnapshot>& snapshot)
{
    if (!snapshot.ok())
    {
        response.status = statusFor(snapshot.error());
        response.set_content(errorBody(snapshot.error().code, snapshot.error().message), jsonType);
        return;
    }
    response.status = 200;
    response.set_content(snapshot.value().toJson(), jsonType);
}

void replyError(httplib::Response& response, const Error& error,
                const std::vector<std::pair<std::string, std::string>>& details = {})
{
    response.status = statusFor(error);
    response.set_content(errorBody(error.code, error.message, details), jsonType);
}

// A non-negative decimal integer query parameter, or nothing when absent; an error for anything else.
Result<std::optional<std::int64_t>> integerParameter(const httplib::Request& request, const char* name,
                                                     std::int64_t maximum)
{
    if (!request.has_param(name))
        return std::optional<std::int64_t>{};
    const std::string text = request.get_param_value(name);
    std::int64_t value = 0;
    const auto* end = text.data() + text.size();
    const auto [stop, problem] = std::from_chars(text.data(), end, value);
    if (text.empty() || problem != std::errc{} || stop != end || value < 0 || value > maximum)
    {
        return makeError("invalid_query",
                         std::string(name) + " must be a whole number from 0 to " + std::to_string(maximum) + ".");
    }
    return std::optional<std::int64_t>{value};
}
} // namespace

void addJobRoutes(httplib::Server& server, Scheduler& scheduler)
{
    server.Post("/v1/jobs",
                [&scheduler](const httplib::Request& request, httplib::Response& response)
                {
                    const auto body = json::Document::parse(request.body);
                    if (!body.ok())
                    {
                        replyError(response, makeError("invalid_request", "The request body is not valid JSON."));
                        return;
                    }
                    const auto schema = embeddedSchema("job-request.json");
                    if (!schema.ok())
                    {
                        replyError(response, schema.error());
                        return;
                    }
                    if (const auto problem = schema.value()->validate(body.value().root()))
                    {
                        replyError(response,
                                   makeError("invalid_request",
                                             "The request body" + problem->path + " " + problem->problem + "."),
                                   {{"path", problem->path}, {"problem", problem->problem}});
                        return;
                    }
                    const auto root = body.value().root();
                    const auto submitted = scheduler.submit(root["type"].asString().value_or(""), root["params"]);
                    if (!submitted.ok())
                    {
                        replyError(response, submitted.error());
                        return;
                    }
                    const json::Writer writer;
                    writer.root().set("job_id", submitted.value()).set("state", "queued");
                    response.status = 202;
                    response.set_content(writer.toString(), jsonType);
                });

    server.Get(R"(/v1/jobs/([^/]+))",
               [&scheduler](const httplib::Request& request, httplib::Response& response)
               {
                   const auto waitMs = integerParameter(request, "wait_ms", maxWaitMs);
                   const auto since = integerParameter(request, "since", std::numeric_limits<std::int64_t>::max());
                   if (!waitMs.ok() || !since.ok())
                   {
                       replyError(response, !waitMs.ok() ? waitMs.error() : since.error());
                       return;
                   }
                   const std::string id = request.matches[1];
                   if (!waitMs.value().has_value() || *waitMs.value() == 0)
                   {
                       reply(response, scheduler.get(id));
                       return;
                   }
                   const std::optional<std::uint64_t> seen =
                       since.value() ? std::optional<std::uint64_t>(static_cast<std::uint64_t>(*since.value()))
                                     : std::nullopt;
                   reply(response, scheduler.wait(id, seen, std::chrono::milliseconds(*waitMs.value())));
               });

    server.Post(R"(/v1/jobs/([^/]+)/pause)", [&scheduler](const httplib::Request& request, httplib::Response& response)
                { reply(response, scheduler.pause(request.matches[1].str())); });

    server.Post(R"(/v1/jobs/([^/]+)/resume)", [&scheduler](const httplib::Request& request, httplib::Response& response)
                { reply(response, scheduler.resume(request.matches[1].str())); });

    server.Delete(R"(/v1/jobs/([^/]+))", [&scheduler](const httplib::Request& request, httplib::Response& response)
                  { reply(response, scheduler.cancel(request.matches[1].str())); });
}
} // namespace sideman::engine
