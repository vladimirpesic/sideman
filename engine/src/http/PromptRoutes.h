#pragma once

namespace httplib
{
class Server;
}

namespace sideman::engine
{
class CacheStore;

// The prompt routes of plan §6.4:
// - POST /v1/prompts/suggest (prompts-suggest.json → prompts-suggest-result.json): ranked, filled templates for an
//   instrument, from the song's analysis tags when an analysis_id is given (400 analysis_not_found when the cache no
//   longer holds it);
// - POST /v1/prompts/check (prompts-check.json → prompts-check-result.json): coverage and hints G1–G8 (§6.9);
// - GET /v1/prompts/guide?instrument=<track> (prompts-guide-result.json): the guide and menus of §6.8.
void addPromptRoutes(httplib::Server& server, const CacheStore& cache);
} // namespace sideman::engine
