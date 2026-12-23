# Progress (status: todo | in-progress | review | done | blocked)

| ID | Task | Status | Notes / commits |
| --- | --- | --- | --- |
| P0.1 | Repository, licence and agent files | done | 2ded6a6; ADR-001…ADR-020 |
| P0.2 | Submodules and pins | done | 4d0aa79; ADR-021 |
| P0.3 | Prerequisite checker | done | 59a50cc; ADR-022; passed on the owner's machine 2026-12-18 |
| P0.4 | CMake skeleton and presets | done | 41f47df, c69bbf0; ADR-024, ADR-025. dev-linux and asan built and tested; all Linux presets configure cleanly; macOS and Windows presets are checked by CI (P0.8). OpenMP for shipped engines decided in P3.1 |
| P0.5 | Minimal real functionality | done | 4637a63; ADR-026…ADR-028. Unit, integration and host-load tests pass in dev-linux, asan and tsan; pluginval strictness 10 passes; owner confirmed "Engine ready" in REAPER on Ubuntu (2026-12-18) |
| P0.6 | Fixture corpus (needs owner recordings) | done | e9ecdee; ADR-030. 24 composed songs (two per family, 370 s, 81 stems, 179 MB without LFS); `compose_fixtures.py`, `render_fixtures.py`, `verify_fixtures.py` (T1, `ctest -L unit`) |
| P0.7 | Model manifest and fetch tool | done | ADR-031. Manifest pinned to `666ac70` (7 sets, 11.80 GB); `fetch_models.py --set ace-core` succeeded locally (interrupted and resumed); CI fetch of `ace-core` in P0.8 |
| P0.8 | CI | done | 8269b7f, 26614ea, 93da4a8, 2b42276, 31df319, cc89c87, 99c42a5; ADR-032. First green run of all nine jobs: 50826983758 (Linux, newest Ubuntu, asan, tsan, coverage, Windows, macOS universal and x86_64: T1, T2 on Linux, T5 VST3 and AU, pluginval 10, auval). CI found and fixed: engine never launched on macOS (descriptor loop), engine ready only after Metal shader compilation, CRLF fixtures on Windows. Branch protection set by the owner (2026-12-21): linear history, no force pushes or deletions, no required pull requests or status checks, enforced for admins |
| P0.9 | CLAP format | done | dc93d87, 44d2780; ADR-029 (amended: denormal warning accepted), ADR-033. CI run 50847361484 green on all nine jobs: clap-validator 0 problems on Linux, Windows, macOS arm64 and x86_64 (only warnings accepted by ADR-029); T5 CLAP on every OS and on the Linux artifact; licence notices generated and checked. Owner loaded the CLAP in REAPER on Ubuntu and saw "Engine ready" (2026-12-21) |
| P1.1 | UX spec | done | 240a152; ADR-034. `design/UX_SPEC.md`: layout, components, all states and flows with final copy, description guidance, tooltip catalogue (§8), message and error catalogue (§9), keyboard, accessibility, motion, host variations. Open choices decided by the owner 2026-12-22 (§14, D1–D21); the specification as a whole is approved with the prototype in P1.4 |
| P1.2 | Tokens and assets | done | ADR-035. `design/tokens.json` (both themes at WCAG AA, checked), `tools/design/generate_tokens.py` → `plugins/sideman/ui/DesignTokens.h` (CI `--check`, unit tests), Inter 4.1 variable font, Lucide 1.95.0 subset (50 icons) and three Sideman instrument icons, with licences; values approved with the prototype in P1.4 |
| P1.3 | Clickable prototype | done | ADR-036. `design/prototype/` (run: `python3 -m http.server` from the repository root, open `/design/prototype/`): every region, state, flow and overlay of the specification with its copy read from `UX_SPEC.md` at run time, design values from `tokens.json` (`tokens.css` generated and checked), a simulated DAW built from the fixture songs, 74 jumps to states; checked in headless Chrome (all states, interactions, both themes, all window sizes, no console errors). Captions of the 24 fixture songs recorded with `ace-understand` and both Arrangers, 0.6B and 1.7B (`tools/fixtures/record_captions.py`, `fixtures/captions/<arranger>/`). The owner kept both proposed layouts (2026-12-22, UX_SPEC D22, D23); `UX_SPEC.md` §3.4 amended for short windows |
| P1.4 | Owner review | done | ADR-038. The owner reviewed the prototype, kept both proposed layouts (D22, D23), decided the key estimator (ADR-037) and asked to continue with the plan (2026-12-22). Reference screenshots of all 74 states in `design/reference/` (`tools/design/export_reference.py`) |
| P2.1 | Job system | done | ADR-039. Scheduler (heavy, light and download workers; states, progress, ETA, partial results, versions for long-polling, cooperative cancel, pause and resume, retention), job routes of §8.6 with JSON Schemas embedded from `engine/src/http/schemas/` and a validator for the keywords they use; idle shutdown waits for jobs; HTTP pool 16 threads. T1: 19 test cases (also under TSan, 25 repeated runs clean, and ASan); T2: routes, errors and schema-valid bodies over real HTTP. Job types arrive with their tasks (P2.3, P3.3) |
| P2.2 | Hardware probe and tiers | done | ADR-040. Probe through ggml's device registry (`sideman-engine --probe`), tier choice of §8.7 (rows by memory as sold, free graphics memory for the sets, integrated cards only when chosen), memory budget, `GET /v1/system`, settings (`GET/PUT /v1/settings`, atomic file, invalid file set aside, idle shutdown from settings), timings store; JSON numbers compared by value. T1: every §8.7 row and boundary, settings overrides, both stores, the owner's recorded probe; T2: `/v1/system`, settings kept across restarts, invalid settings file, `--probe`; ASan and TSan clean. CI run 51082094361 green on all nine jobs; its probes of ubuntu-24.04, ubuntu-26.04, windows-2025 and macos-15-intel are committed with their expected choices (all the processor row for 12 to 24 GB). The macos-26 probe showed that ggml registers Metal as `MTL`, so unified memory went undetected; fixed, and CI run 51090815450 (all nine jobs green) recorded the macos-26 probe with unified memory, now committed (virtual M1, 7 GiB: the smallest sets with the 60 s limit) |
| P2.3 | Model manager and downloader | done | ADR-041. Embedded manifest (refused when incomplete), SHA-256 (FIPS 180-4), verification records in `<app data>/model-checks.json` with background checks, `models.download` job (range resume, `.part`, pause and resume, back-off, free-space check, atomic rename, truncated files continued), `GET /v1/models`, `POST /v1/models/download`, libcurl check on Linux, Time Machine exclusion on macOS. T1: NIST vectors, manifest rules, every file condition and set status; T2: real `vae-BF16.gguf` download killed mid-way, resumed, paused, verified (only the missing bytes travel) and repaired after truncation; free-space failure on a real 16 MiB RAM disk (CI mounts it; locally `run_on_small_volume.sh`). Not yet run in CI (owner pushes after the night run) |
| P2.4 | Cache and file contract | done | ADR-042. Cache layout (`inputs/`, `results/`, `analysis/`), size limit `cache_limit_gb` (settings, default 8 GB), LRU cleanup at engine start that keeps entries used in the last 24 hours and never follows links or touches kept takes and exports; path guard (canonical paths, component-wise containment, outputs only in the cache or beside kept takes). T1: traversal, lookalike siblings, relative and NUL paths, symbolic-link escapes (macOS, Linux), outputs, cleanup order and protection; T2: the engine cleans a 1.3 GB cache down to its 1 GB limit at start and leaves kept takes and exports alone. Not yet run in CI |
| P3.1 | ACE-Step build integration | done | ADR-043. Build per §9.4 with embedded backends from P0.4–P0.9; OpenMP measured (no gain) and turned off for every engine build; device selection by id (`computeDeviceName`); backend checks per build (Metal on macOS arm64, Vulkan module on Windows and Linux); `ace-synth` developer tool. Not yet run in CI |
| P3.2 | AceAdapter | done | ADR-044. acestep.cpp linked into the engine; one model task at a time; store policy by memory budget; idle unload after 5 min; progress from acestep.cpp's per-step cancel checks; understand, polish (format mode), arrange, perform (lego, text2music, extract); lego without the arranger (acestep.cpp ignores its codes there); standard error into the log with descriptions redacted; WAV reader and writer. T3 (`ctest -L realmodel`, new target): listening, bit-identical part from audio or encoding, two takes, cancel, no-song mode, polish and idle unload. Not yet run in CI |
| P3.3 | Analyze and generate jobs | done | ADR-045. `audio.analyze` (listen phase, encoding kept under `analysis_id`, caption null without model files) and `audio.generate` (lego and text_then_extract; request assembly of §6.7; takes with consecutive seeds; ETA from the timings store; takes in `<cache>/results/<job>/`); paths checked at submission (`JobType::check`). T1: every §6.7 mapping row; T2: validation, path refusal, no model files; T3: analyse a fixture song and play a bass part over it through the engine. Not yet run in CI |
| P4.1 | Resampler | done | ADR-046. r8brain through its C interface (`sideman-r8brain`), 24-bit quality, latency consumed, exact output length, 8–384 kHz; songs converted to 48 kHz when read. T1: level within ±0.05 dB up to 90 % of Nyquist for every 48 kHz conversion, sweeps above the new Nyquist at least 110 dB down, click positions within one sample. acestep.cpp and r8brain added to the notices. Not yet run in CI |
| P4.2 | Onset envelope and aligner | done | ADR-047. Onset envelope (spectral flux, compressed magnitudes, 2.7 ms steps), cross-correlation within ±250 ms preferring the smallest of near-equal peaks, parabolic refinement. T1: recordings moved by up to half a beat found within 5 ms; stems against their mixes within 30 ms (instruments' onsets differ by 5–25 ms). Not yet run in CI |
| P4.3 | Tempo check, stretch, fit_tempo | done | ADR-047. Tempo from the envelope autocorrelation within ±8 % of the request; Signalsmith Stretch whole-buffer `changeTempo`; `audio.fit_tempo` job (beside kept takes, else in the cache). T1: loops stretched ±3 % measured and brought back within 0.2 %; T2: fit_tempo beside a kept take and in the cache, path refusal. Not yet run in CI |
| P4.4 | Loudness | done | ADR-047. BS.1770-4 integrated loudness (K-weighting at any rate, gates) and true peak (Annex 2 filter); normalisation gain under a ceiling. T1: EBU Tech 3341 cases 1–5 within ±0.1 LU, true peaks within +0.2/−0.4 dB, −18 LUFS or ceiling-limited. Not yet run in CI |
| P4.5 | Post-processing wiring | done | ADR-047. `audio.generate` locks each take (phase `locking`): tempo fit above 0.5 %, offset removed from 20 ms, cut or padded to the song, `target_lufs` (default −18) under −1 dBTP; per-take report in the result. T1: a slow, late take locked back; T3: generated take's length, loudness and residual offset < 20 ms. Not yet run in CI |
| P4.6 | Key estimator | review | ADR-048, `docs/analysis/KEY_EVALUATION.md`. Matcher in the new `sideman-notation`; audio chroma, tuning, bass, notes, timeline with bar-accurate changes; key phase of `audio.analyze` (partial result); `--estimate-key`; `tools/analysis/evaluate_keys.py`. Every synthetic target met (24/24 per variant, changes on the bar, no key for silence and noise, 60 s within 250 ms). Fixture songs 16/24, MIREX 0.75 (target 22/24, 0.90): the fixtures label several songs by their first chord, and their own notes give 15/24. Owner: decide on the fixture target, provide labelled recordings (τ, T3a), listening check |
| P5.1 | Vocabulary | done | ADR-049. `engine/prompts/vocabulary.json` + schema, embedded in the engine; reader by dimension with relation phrases first; chip menus, ghost texts, GM programs; stem captions recorded (`record_captions.py --stems`); mapping tested on the 129 recorded captions; menus of UX_SPEC §7.2 extended to 12 phrases, spec tooltips |
| P5.2 | Template library | done | ADR-050. 282 templates (`engine/prompts/templates.json` + `template.schema.json`), 11–12 families per instrument, roles, chips with alternatives; engine checks (`invalid_templates`); T1: schema, slots fillable, chip alternatives valid, no duplicate captions |
| P5.3 | Ranking and filling | done | ADR-051. Tags from the caption in `audio.analyze` and kept with the analysis; `POST /v1/prompts/suggest` (schemas, deterministic, prompt library read at start); scoring by family, mood and energy, complementarity, tempo; genre and feel chips filled from the song. T1 ranking expectations (funk song with drums and keys: bass locked to the kick first), ≤ 50 ms; T2 route |
| P5.4 | Polish | done | ADR-052. `prompt.polish` job (format pass, no audio codes, caption unlocked for this pass only); T3 passes (rewrites "funky bass…" in seconds). The rewrite describes a whole song (other parts named): owner decides with P5.6/P5.7 whether *Polish* ships |
| P5.5 | Description check and guide content | done | ADR-053. `guidance.json` + schema; rules G1–G8 with relation exemptions; `POST /v1/prompts/check`, `GET /v1/prompts/guide`; *Polish* result re-checked. T1: corpus of 236 labelled descriptions, zero hints on every template caption, guide examples and ghost texts, under 20 ms; T2 routes |
| P5.6 | Generation settings study | blocked | Needs the owner: listening ratings for every setting, the decisions of §6.11 and the owner-approved plan update. The engine side is ready (prompt routes, polish, check); the study runner `tools/prompts/evaluate.py` and the study-only request settings come with the study run (CPU about 1 min per 10 s take here, or a rented GPU machine) |
| P5.7 | Evaluation round 1 | blocked | After P5.6: listening ratings of the 282 templates (median ≥ 3.5), `docs/prompts/EVALUATION.md` |
| P6.1 | HostContext | done | ADR-054. `TempoMap` (gradual changes linear in time, as measured in REAPER), `HostPosition` from JUCE's PositionInfo, `HostContext` with a lock-free triple buffer from `processBlock`; T1 against REAPER's own conversions on five fixture projects (`tools/reaper/record_tempo_maps.py`) |
| P6.2 | ReaperBridge | review | ADR-055. `sideman-reaper` (functions by name, soft failure, message thread only, undo blocks, audio accessors, notes through the tempo map, media folder, tempo map); T8 bridge stage (`tools/reaper/run_acceptance.sh`, probe VST3) passes on REAPER 7.86. Owner: CLAP route (clap-juce-extensions accessor upstream or fork), AU check on macOS |
| P6.3 | EngineClient hardening | done | ADR-056. Typed job calls and `JobStatus`; `JobTracker` (back-off, engine stopped → failed and relaunched once, retry, cancel) followed by `SidemanCore`'s worker with the editor open or closed. T2: kill mid-job → `engine_stopped` → relaunch → retry succeeds |
| P6.4 | TakeStore and StateCodec | todo | |
| P6.5 | UI kit | todo | |
| P7.1 | First run and models | todo | |
| P7.2 | Listen | todo | |
| P7.3 | Song card | todo | |
| P7.4 | Describe | todo | |
| P7.5 | Generate | todo | |
| P7.6 | Takes | todo | |
| P7.7 | Settings and About | todo | |
| P7.8 | Persistence | todo | |
| P7.9 | Tips, tooltips and tour | todo | |
| P7.10 | Design review | todo | |
| P8.1 | Reference data and weights | todo | |
| P8.2 | Transcriber | todo | |
| P8.3 | Note events and instrument profiles | todo | |
| P8.4 | Quantiser and notation model | todo | |
| P8.5 | Notes JSON and writers | todo | |
| P8.6 | audio.transcribe job | todo | |
| P8.7 | Notes in the plugin | todo | |
| P8.8 | Notes evaluation (owner rating) | todo | |
| P9.1 | Release workflow and installers | todo | |
| P9.2 | macOS checks | todo | |
| P9.3 | Windows installer | todo | |
| P9.4 | Linux installer | todo | |
| P9.5 | Pre-release | todo | |
| P10.1 | Performance | todo | |
| P10.2 | Robustness | todo | |
| P10.3 | Fuzzing | todo | |
| P10.4 | Accessibility | todo | |
| P10.5 | Usability study | todo | |
| P10.6 | DAW matrix | todo | |
| P10.7 | Prompt evaluation round 2 | todo | |
| P11.1 | Documentation complete | todo | |
| P11.2 | Release candidates | todo | |
| P11.3 | Licence audit | todo | |
| P11.4 | Release 1.0 | todo | |

## Pending owner checks

(none)
