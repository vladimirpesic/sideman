#pragma once

namespace httplib
{
class Server;
}

namespace sideman::engine
{
class CacheStore;

// POST /v1/prompts/suggest (prompts-suggest.json → prompts-suggest-result.json, plan §6.4): ranked, filled templates
// for an instrument, from the song's analysis tags when an analysis_id is given (400 analysis_not_found when the cache
// no longer holds it).
void addPromptRoutes(httplib::Server& server, const CacheStore& cache);
} // namespace sideman::engine
