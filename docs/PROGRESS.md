# Progress (status: todo | in-progress | review | done | blocked)

| ID | Task | Status | Notes / commits |
| --- | --- | --- | --- |
| P0.1 | Repository, licence and agent files | done | Branch `phase-0`; ADR-001…ADR-020 |
| P0.2 | Submodules and pins | done | Branch `phase-0`; ADR-021 |
| P0.3 | Prerequisite checker | done | Branch `phase-0`; ADR-022; passed on the owner's machine 2026-12-18 |
| P0.4 | CMake skeleton and presets | in-progress | Done: `cmake/Product.cmake`, `cmake/Product.h.in` (identity, version from `git describe`, generated `sideman/Product.h`). Next: root `CMakeLists.txt`, `CMakePresets.json`, `CompilerWarnings.cmake`, `Dependencies.cmake`, engine target. acestep.cpp as a subproject needs: `GGML_SOURCE_DIR` cache entry set first; include dirs for `mp3/` and its `version.h` added to its targets; `GGML_MAX_NAME=128` on our ggml-facing code; `BUILD_SHARED_LIBS` ON only in its scope (required by `GGML_BACKEND_DL`); engine output in the build root beside the backend modules. Signalsmith CMake needs 3.24 (decide at P4.3) |
| P0.5 | Minimal real functionality | todo | |
| P0.6 | Fixture corpus (needs owner recordings) | todo | |
| P0.7 | Model manifest and fetch tool | todo | |
| P0.8 | CI | todo | |
| P1.1 | UX spec | todo | |
| P1.2 | Tokens and assets | todo | |
| P1.3 | Clickable prototype | todo | |
| P1.4 | Owner review | todo | |
| P2.1 | Job system | todo | |
| P2.2 | Hardware probe and tiers | todo | |
| P2.3 | Model manager and downloader | todo | |
| P2.4 | Cache and file contract | todo | |
| P3.1 | ACE-Step build integration | todo | |
| P3.2 | AceAdapter | todo | |
| P3.3 | Analyze and generate jobs | todo | |
| P4.1 | Resampler | todo | |
| P4.2 | Onset envelope and aligner | todo | |
| P4.3 | Tempo check, stretch, fit_tempo | todo | |
| P4.4 | Loudness | todo | |
| P4.5 | Post-processing wiring | todo | |
| P5.1 | Vocabulary | todo | |
| P5.2 | Template library | todo | |
| P5.3 | Ranking and filling | todo | |
| P5.4 | Polish | todo | |
| P5.5 | Description check and guide content | todo | |
| P5.6 | Generation settings study | todo | |
| P5.7 | Evaluation round 1 | todo | |
| P6.1 | HostContext | todo | |
| P6.2 | ReaperBridge | todo | |
| P6.3 | EngineClient hardening | todo | |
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
