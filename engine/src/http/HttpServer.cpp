#include "http/HttpServer.h"

#include "common/Json.h"
#include "http/Auth.h"
#include "http/JobRoutes.h"
#include "http/ModelRoutes.h"
#include "http/PromptRoutes.h"
#include "http/SystemRoutes.h"

#include <httplib.h>

#include <exception>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr const char* jsonType = "application/json";
constexpr const char* loopbackHost = "127.0.0.1";

std::string_view errorCodeFor(int status) noexcept
{
    switch (status)
    {
    case 400:
        return "bad_request";
    case 401:
        return "unauthorized";
    case 404:
        return "not_found";
    case 405:
        return "method_not_allowed";
    case 413:
        return "payload_too_large";
    default:
        return status >= 500 ? "internal_error" : "request_failed";
    }
}

std::string_view errorMessageFor(int status) noexcept
{
    switch (status)
    {
    case 400:
        return "The request is malformed.";
    case 401:
        return "A valid session token is required.";
    case 404:
        return "No such endpoint.";
    case 405:
        return "This endpoint does not accept that method.";
    case 413:
        return "The request body is too large.";
    default:
        return status >= 500 ? "The engine failed to handle the request." : "The request failed.";
    }
}
} // namespace

std::string errorBody(std::string_view code, std::string_view message,
                      const std::vector<std::pair<std::string, std::string>>& details)
{
    const json::Writer writer;
    auto error = writer.root().setObject("error");
    error.set("code", code).set("message", message);
    auto detail = error.setObject("details");
    for (const auto& [name, text] : details)
        detail.set(name, text);
    return writer.toString();
}

HttpServer::HttpServer(std::string sessionToken, Routes routes)
    : token(std::move(sessionToken))
    , handlers(std::move(routes))
    , server(std::make_unique<httplib::Server>())
    , lastActivityTicks(std::chrono::steady_clock::now().time_since_epoch().count())
{
    server->new_task_queue = []
    {
        // httplib takes ownership of the queue it receives.
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
        return new httplib::ThreadPool(workerThreads);
    };
    server->set_payload_max_length(maxRequestBytes);

    server->set_pre_routing_handler(
        [this](const httplib::Request& request, httplib::Response& response)
        {
            const std::string authorization = request.get_header_value("Authorization");
            const auto presented = bearerToken(authorization);
            if (!presented.has_value() || !tokensEqual(token, *presented))
            {
                response.status = 401;
                response.set_header("WWW-Authenticate", "Bearer");
                response.set_content(errorBody(errorCodeFor(401), errorMessageFor(401)), jsonType);
                return httplib::Server::HandlerResponse::Handled;
            }
            markActivity();
            return httplib::Server::HandlerResponse::Unhandled;
        });

    server->set_error_handler(
        [](const httplib::Request& /*request*/, httplib::Response& response)
        {
            if (response.body.empty())
                response.set_content(errorBody(errorCodeFor(response.status), errorMessageFor(response.status)),
                                     jsonType);
        });

    server->set_exception_handler(
        [](const httplib::Request& /*request*/, httplib::Response& response, const std::exception_ptr& /*error*/)
        {
            response.status = 500;
            response.set_content(errorBody(errorCodeFor(500), errorMessageFor(500)), jsonType);
        });

    server->Get("/v1/health", [this](const httplib::Request& /*request*/, httplib::Response& response)
                { response.set_content(handlers.health(), jsonType); });

    server->Post("/v1/shutdown",
                 [this](const httplib::Request& /*request*/, httplib::Response& response)
                 {
                     response.set_content(R"({"stopping":true})", jsonType);
                     handlers.shutdown();
                 });

    if (handlers.jobs != nullptr)
        addJobRoutes(*server, *handlers.jobs);
    if (handlers.system != nullptr)
        addSystemRoutes(*server, *handlers.system);
    if (handlers.models != nullptr && handlers.jobs != nullptr)
        addModelRoutes(*server, *handlers.models, *handlers.jobs, handlers.unloadModels);
    if (handlers.prompts != nullptr)
        addPromptRoutes(*server, *handlers.prompts);
}

HttpServer::~HttpServer()
{
    stop();
}

Result<int> HttpServer::bind()
{
    const int port = server->bind_to_any_port(loopbackHost);
    if (port <= 0)
        return makeError("bind_failed", "Cannot listen on 127.0.0.1");
    return port;
}

Result<void> HttpServer::serve()
{
    if (!server->listen_after_bind())
        return makeError("serve_failed", "The HTTP server stopped with an error");
    return {};
}

void HttpServer::stop()
{
    if (server->is_running())
        server->stop();
}

std::chrono::steady_clock::time_point HttpServer::lastActivity() const noexcept
{
    return std::chrono::steady_clock::time_point(std::chrono::steady_clock::duration(lastActivityTicks.load()));
}

void HttpServer::markActivity() noexcept
{
    lastActivityTicks.store(std::chrono::steady_clock::now().time_since_epoch().count());
}
} // namespace sideman::engine
