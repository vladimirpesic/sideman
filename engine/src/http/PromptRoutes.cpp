#include "http/PromptRoutes.h"

#include "common/Json.h"
#include "http/HttpServer.h"
#include "http/Schemas.h"
#include "prompts/Guidance.h"
#include "prompts/Suggestions.h"
#include "prompts/Templates.h"
#include "prompts/Vocabulary.h"
#include "storage/CacheStore.h"

#include <httplib.h>

#include <string>
#include <utility>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr const char* jsonType = "application/json";
constexpr int defaultCount = 6;

void replyError(httplib::Response& response, int status, const Error& error,
                const std::vector<std::pair<std::string, std::string>>& details = {})
{
    response.status = status;
    response.set_content(errorBody(error.code, error.message, details), jsonType);
}

// The request body, parsed and valid against `schemaName`, or the error reply already set.
std::optional<json::Document> validBody(const httplib::Request& request, httplib::Response& response,
                                        const char* schemaName)
{
    auto body = json::Document::parse(request.body);
    if (!body.ok())
    {
        replyError(response, 400, makeError("invalid_request", "The request body is not valid JSON."));
        return std::nullopt;
    }
    const auto schema = embeddedSchema(schemaName);
    if (!schema.ok())
    {
        replyError(response, 500, schema.error());
        return std::nullopt;
    }
    if (const auto problem = schema.value()->validate(body.value().root()))
    {
        replyError(response, 400,
                   makeError("invalid_request", "The request body" + problem->path + " " + problem->problem + "."),
                   {{"path", problem->path}, {"problem", problem->problem}});
        return std::nullopt;
    }
    return std::move(body).value();
}

// The tags kept with an analysis (plan §6.4), or analysis_not_found.
Result<SongTags> analysisTags(const CacheStore& cache, const std::string& analysisId)
{
    const auto folder = cache.analysisFolder(analysisId);
    const auto file = folder.getChildFile("analysis.json");
    const auto document = json::Document::parse(file.loadFileAsString().toStdString());
    const auto notFound = makeError("analysis_not_found", "The song's analysis is no longer in the cache.");
    if (!document.ok())
        return notFound;
    auto tags = parseTags(document.value().root()["tags"].toJson());
    if (!tags)
        return notFound;
    cache.touch(file);
    return std::move(*tags);
}

std::string suggestionsJson(const std::vector<Suggestion>& suggestions)
{
    const json::Writer writer(json::Writer::Root::array);
    for (const auto& suggestion : suggestions)
    {
        auto item = writer.root().appendObject();
        item.set("template_id", suggestion.entry->id)
            .set("title", suggestion.entry->title)
            .set("caption", suggestion.caption);
        auto chips = item.setArray("chips");
        for (const auto& chip : suggestion.entry->chips)
        {
            const auto& state = suggestion.chips.at(chip.id);
            auto entry = chips.appendObject();
            entry.set("id", chip.id)
                .set("label", chip.label)
                .set("dimension", toString(chip.dimension))
                .set("text", state.text)
                .set("active", state.active);
            auto alternatives = entry.setArray("alternatives");
            if (state.text != chip.text)
                alternatives.append(chip.text);
            for (const auto& alternative : chip.alternatives)
            {
                if (alternative != state.text)
                    alternatives.append(alternative);
            }
        }
    }
    return writer.toString();
}
} // namespace

void addPromptRoutes(httplib::Server& server, const CacheStore& cache)
{
    server.Post("/v1/prompts/suggest",
                [&cache](const httplib::Request& request, httplib::Response& response)
                {
                    const auto body = validBody(request, response, "prompts-suggest.json");
                    if (!body)
                        return;
                    const auto& vocabulary = Vocabulary::embedded();
                    const auto& library = TemplateLibrary::embedded();
                    if (!vocabulary.ok() || !library.ok())
                    {
                        replyError(response, 500, vocabulary.ok() ? library.error() : vocabulary.error());
                        return;
                    }
                    const auto root = body->root();
                    SuggestRequest suggestRequest{.instrument = root["instrument"].asString().value_or(""),
                                                  .song = std::nullopt,
                                                  .hostBpm = root["host_bpm"].asNumber().value_or(120.0),
                                                  .timeSignature = root["time_signature"].asString().value_or("4/4"),
                                                  .count =
                                                      static_cast<int>(root["count"].asInt64().value_or(defaultCount))};
                    if (const auto analysisId = root["analysis_id"].asString())
                    {
                        auto tags = analysisTags(cache, *analysisId);
                        if (!tags.ok())
                        {
                            replyError(response, 400, tags.error());
                            return;
                        }
                        suggestRequest.song = std::move(tags).value();
                    }
                    response.set_content(suggestionsJson(suggest(library.value(), vocabulary.value(), suggestRequest)),
                                         jsonType);
                });

    server.Post("/v1/prompts/check",
                [](const httplib::Request& request, httplib::Response& response)
                {
                    const auto body = validBody(request, response, "prompts-check.json");
                    if (!body)
                        return;
                    const auto& vocabulary = Vocabulary::embedded();
                    const auto& guidance = Guidance::embedded();
                    if (!vocabulary.ok() || !guidance.ok())
                    {
                        replyError(response, 500, vocabulary.ok() ? guidance.error() : vocabulary.error());
                        return;
                    }
                    const auto root = body->root();
                    const CheckRequest checked{.instrument = root["instrument"].asString().value_or(""),
                                               .caption = root["caption"].asString().value_or(""),
                                               .hostBpm = root["host_bpm"].asNumber()};
                    response.set_content(checkJson(guidance.value().check(vocabulary.value(), checked)), jsonType);
                });

    server.Get("/v1/prompts/guide",
               [](const httplib::Request& request, httplib::Response& response)
               {
                   const auto instrument = request.get_param_value("instrument");
                   const auto& vocabulary = Vocabulary::embedded();
                   const auto& guidance = Guidance::embedded();
                   if (!vocabulary.ok() || !guidance.ok())
                   {
                       replyError(response, 500, vocabulary.ok() ? guidance.error() : vocabulary.error());
                       return;
                   }
                   if (vocabulary.value().chips(instrument) == nullptr)
                   {
                       replyError(response, 400,
                                  makeError("invalid_request", "Name one of the ten instruments: ?instrument=bass."),
                                  {{"path", "instrument"}, {"problem", "is not an instrument"}});
                       return;
                   }
                   response.set_content(guidance.value().guideJson(vocabulary.value(), instrument), jsonType);
               });
}
} // namespace sideman::engine
