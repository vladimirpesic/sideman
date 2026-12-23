#include "http/SystemRoutes.h"

#include "common/Json.h"
#include "http/HttpServer.h"
#include "http/Schemas.h"
#include "jobs/AudioJobs.h"
#include "jobs/GenerationRequest.h"
#include "system/Settings.h"
#include "system/Tiers.h"

#include <httplib.h>

#include <charconv>
#include <string>

namespace sideman::engine
{
namespace
{
constexpr const char* jsonType = "application/json";

std::string systemJson(const HardwareSnapshot& hardware, const TierChoice& choice)
{
    // Both parts are already JSON objects; they are combined through the parser so the result stays well formed.
    const auto hardwareDocument = json::Document::parse(toJson(hardware));
    const auto choiceDocument = json::Document::parse(choice.toJson());
    const json::Writer writer;
    writer.root().set("hardware", hardwareDocument.value().root()).set("selection", choiceDocument.value().root());
    return writer.toString();
}
} // namespace

void addSystemRoutes(httplib::Server& server, SystemServices& services)
{
    server.Get(
        "/v1/system",
        [&services](const httplib::Request& /*request*/, httplib::Response& response)
        {
            const auto hardware = services.hardware();
            if (!hardware)
            {
                response.status = 503;
                response.set_header("Retry-After", "1");
                response.set_content(errorBody("backends_loading", "The engine is still loading its compute backends."),
                                     jsonType);
                return;
            }
            response.set_content(systemJson(*hardware, chooseTier(*hardware, services.settings->get())), jsonType);
        });

    // How long one take is expected to take on this computer (msg.generate.etaPerTake): null before one was measured.
    server.Get(
        "/v1/estimate",
        [&services](const httplib::Request& request, httplib::Response& response)
        {
            const auto hardware = services.hardware();
            if (!hardware)
            {
                response.status = 503;
                response.set_header("Retry-After", "1");
                response.set_content(errorBody("backends_loading", "The engine is still loading its compute backends."),
                                     jsonType);
                return;
            }
            const auto quality = request.get_param_value("quality");
            const auto durationText = request.get_param_value("duration_s");
            int duration = 0;
            const auto parsed =
                std::from_chars(durationText.data(), durationText.data() + durationText.size(), duration);
            constexpr int longest = 240;
            if ((quality != "draft" && quality != "good" && quality != "best") || parsed.ec != std::errc{}
                || parsed.ptr != durationText.data() + durationText.size() || duration < 1 || duration > longest)
            {
                response.status = 400;
                response.set_content(errorBody("invalid_request",
                                               "Give quality (draft, good or best) and duration_s (1 to 240 seconds)."),
                                     jsonType);
                return;
            }
            const auto choice = chooseTier(*hardware, services.settings->get());
            const auto expected = services.timings != nullptr ? expectedTakeSeconds(*services.timings, choice, duration,
                                                                                    stepsForQuality(quality))
                                                              : std::nullopt;
            const json::Writer writer;
            if (expected)
                writer.root().set("seconds_per_take", *expected);
            else
                writer.root().setNull("seconds_per_take");
            response.set_content(writer.toString(), jsonType);
        });

    server.Get("/v1/settings", [&services](const httplib::Request& /*request*/, httplib::Response& response)
               { response.set_content(services.settings->get().toJson(), jsonType); });

    server.Put(
        "/v1/settings",
        [&services](const httplib::Request& request, httplib::Response& response)
        {
            const auto body = json::Document::parse(request.body);
            if (!body.ok())
            {
                response.status = 400;
                response.set_content(errorBody("invalid_request", "The request body is not valid JSON."), jsonType);
                return;
            }
            const auto saved = services.settings->replace(body.value().root());
            if (!saved.ok())
            {
                const bool invalid = saved.error().code == "invalid_settings";
                response.status = invalid ? 400 : 500;
                response.set_content(errorBody(invalid ? "invalid_request" : saved.error().code, saved.error().message),
                                     jsonType);
                return;
            }
            response.set_content(saved.value().toJson(), jsonType);
        });
}
} // namespace sideman::engine
