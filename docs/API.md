# Engine API

`sideman-engine` serves a local HTTP API on 127.0.0.1 for the plugin (plan §8.6). The engine writes its port and a
session token to the discovery file in the per-user engine folder; every request carries `Authorization: Bearer
<token>`. Request and response bodies are JSON; their JSON Schemas in `engine/src/http/schemas/` are the reference,
and the tests validate every body against them. Errors are `{"error": {"code", "message", "details"}}` (`error.json`);
the plugin maps codes to its own copy and never shows the message.

## Routes

| Route | Body → response (schemas) |
| --- | --- |
| `GET /v1/health` | → `health.json`: version, protocol, pid, uptime, devices and backends |
| `POST /v1/shutdown` | → `{"stopping": true}`; the engine stops gracefully |
| `GET /v1/system` | → `system.json`: the probed hardware (`hardware.json`) and the choice of device, sets and limits |
| `GET /v1/settings`, `PUT /v1/settings` | `settings.json`: device, graphics card, memory budget, default quality, cache limit, idle shutdown |
| `GET /v1/estimate?quality=&duration_s=` | → `estimate.json`: seconds per take on this computer, once a take was timed |
| `GET /v1/models` | → `models.json`: every model set with its files, sizes and state |
| `POST /v1/models/download` | `models-download.json` → a `models.download` job |
| `POST /v1/models/delete` | `models-delete.json` → `models-delete-result.json`: a set's files removed after the models are unloaded; refused while jobs run (409) |
| `POST /v1/prompts/suggest` | `prompts-suggest.json` → `prompts-suggest-result.json`: ranked description suggestions |
| `POST /v1/prompts/check` | `prompts-check.json` → `prompts-check-result.json`: coverage of the four dimensions, hints and the chips |
| `GET /v1/prompts/guide` | → `prompts-guide-result.json`: works-well and avoid lists, examples per instrument |
| `POST /v1/jobs` | `job-request.json` (`{type, params}`) → `job-created.json` (`{job_id}`) |
| `GET /v1/jobs/{id}?wait_ms=&since=` | → `job-status.json`, long-polled until its version exceeds `since` |
| `POST /v1/jobs/{id}/pause`, `/resume` | pausable jobs (downloads) |
| `DELETE /v1/jobs/{id}` | cancels a job; running jobs stop at their next check |

## Jobs

| Type | Worker | Params → result |
| --- | --- | --- |
| `audio.analyze` | light | `audio-analyze.json` → `audio-analyze-result.json`: key (published first as a partial result), caption, tags, tempo check |
| `audio.generate` | heavy | `audio-generate.json` → `audio-generate-result.json`: takes in `<cache>/results/<job>/` |
| `audio.fit_tempo` | light | `audio-fit-tempo.json` → `audio-fit-tempo-result.json`: the take stretched to a new tempo |
| `audio.transcribe` | light | `audio-transcribe.json` → `audio-transcribe-result.json`: `<take>.notes.json` (`notes.schema.json`) beside the take |
| `prompt.polish` | light | `prompt-polish.json` → `prompt-polish-result.json` |
| `models.download` | download | `models-download.json` → `models-download-result.json` |

Paths in requests must lie inside the cache or the kept takes (`path_outside_allowed`, `file_not_found` when a job is
submitted); outputs go only to the cache or beside an input take. The protocol version (`cmake/Product.cmake`) changes
whenever a route or a schema changes incompatibly.
