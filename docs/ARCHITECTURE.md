# Architecture

Sideman is two programs: the **plugin** (VST3, AU and CLAP, built with JUCE) and the **sound engine**
(`sideman-engine`), a background process shared by every plugin instance on the computer. They talk over the local
HTTP API of [API.md](API.md). The plan (`docs/DEVELOPMENT_PLAN.md`) is the full specification; decisions are in
`docs/DECISIONS.md`.

## Plugin (`plugins/`)

- `plugins/sideman/`: the processor (audio thread: song monitor, take playback through `TakePlayer`, the Song input
  recorded by `SongRecorder`; no locks, allocation or I/O), `SidemanCore` (engine connection, job tracker, the
  engine's synchronous routes off the message thread), `Session` (song, description, takes, notes and the jobs that
  connect them; message thread; saved with the project through `StateCodec`), `ModelSetup` (first run and
  downloads), `Preferences`, and the editor's regions (`editor/`) built from the UI kit (`ui/`, copy in
  `ui/Strings.h`, design tokens generated from `design/tokens.json`).
- `plugins/common/`: what the plugin and its tests share: the engine launcher and client, discovery file, job tracker,
  storage folders, take store, state codec, host context and tempo maps, JSON (yyjson), SHA-256.
- `plugins/reaper/`: REAPER's extension API (Grab from project, Place on track, Place notes on new track, tempo map),
  reached through the VST3 host interface or the CLAP host extension.

## Engine (`engine/`)

- `app/`: start-up, the single-instance lock, discovery file, log, idle shutdown, hardware probe and backends.
- `http/`: routes, auth and JSON Schema validation (`http/schemas/`).
- `jobs/`: the scheduler (heavy, light and download workers; progress, cancel, pause), the audio jobs and the
  transcribe job.
- `ace/`: the adapter around acestep.cpp (understanding, generation, decoding) and ggml backends (CPU, Metal, Vulkan).
- `audio/`: WAV I/O, resampling (r8brain), post-processing (alignment, time-stretching, loudness), the key estimator.
- `prompts/`: vocabulary, templates, suggestions and the description check, built from `engine/prompts/*.json`.
- `transcribe/`: the native port of the Basic Pitch model (weights embedded from `engine/transcribe/`), note creation,
  instrument profiles and the note-level metric.
- `models/`, `storage/`, `system/`: the model manifest and downloader, cache and path guard, tiers, settings, timings.

## Notation (`notation/`)

`sideman-notation`, linked by both programs: the notes JSON codec, quantiser and notation model (grid, swing, ties,
voices, staves, spelling, key profiles), and the MIDI and MusicXML writers. The engine writes `<take>.notes.json`; the
plugin writes MIDI and MusicXML from it when the user drags or exports.

## Data and files

Per-user folders (`StorageLocations`): models (verified by SHA-256 against `engine/models/manifest.json`), the cache
(songs, analyses, generated takes; size-limited), kept takes per project (moved there with their notes when the
project is saved), exports, preferences, logs and the engine's discovery and lock files.

## Tests and tools

Test tiers T1–T10 (plan §10.2): unit and integration tests per component (`engine/tests`, `plugins/tests`,
`notation/tests`), host-load, real-model and accuracy tests, the REAPER acceptance (`tools/reaper/`), fuzz targets
(`fuzz/`), and the CI and nightly workflows in `.github/workflows/`. Python tools in `tools/` use the standard library.
