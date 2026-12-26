# Architecture decision records

Each record states the context, the decision and its consequences. Records are never deleted; a later record
supersedes an earlier one by number. Fixed decisions F-01…F-17 of the plan (§3.1) are recorded as ADR-001…ADR-017.

Status values: proposed | accepted | superseded by ADR-NNN.

## ADR-001: Product identifiers (F-01)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Plugin formats, hosts and installers identify the product by several names and codes that must never
  change after release. The owner proposed `B1ST`/`BSST` and `SDMN`; JUCE requires, for AU compatibility, at least one
  upper-case letter in the manufacturer code and exactly one in the plugin code, and GarageBand requires the first
  letter upper-case and the rest lower-case (plan §3.2).
- **Decision:** Product `Sideman`, vendor `bass1st`, bundle ID `com.bass1st.sideman`, manufacturer code `B1st`,
  plugin code `Sdmn`, AU `aufx`/`Sdmn`/`B1st`, VST3 category `Fx`, engine executable `sideman-engine` with protocol
  version `1`. All names come from `cmake/Product.cmake`.
- **Consequences:** One source of truth; renaming before 1.0 touches one CMake file. The codes are frozen at the first
  release.

## ADR-002: Language, framework and formats (F-02)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** One codebase must produce VST3 on Windows, macOS and Linux and AU on macOS (for Logic Pro).
- **Decision:** C++20, JUCE 9.0.7, CMake ≥ 3.22 (4.2 on the development machine), VST3 SDK 3.8.0 as bundled with JUCE
  (MIT). Formats VST3 and AU.
- **Consequences:** All formats share one code path; AU validation runs on macOS CI only.

## ADR-003: Proprietary licence from day one (F-03)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** The repository is public during development but the product is commercial.
- **Decision:** Proprietary licence ("Copyright (c) 2026 bass1st. All rights reserved.") from the first commit; JUCE
  under the JUCE 9 licence, Starter tier; no outside contributions.
- **Consequences:** Closing the source later is only a visibility change (plan §17). Acceptance of the JUCE EULA is
  recorded in ADR-018.

## ADR-004: ACE-Step 1.5 through acestep.cpp (F-04)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Generation needs a native, portable, cancellable implementation of every ACE-Step task Sideman uses,
  without Python at run time.
- **Decision:** ACE-Step 1.5 via `acestep.cpp` (MIT), linked as `acestep-core`. No Python at run time.
- **Consequences:** The engine depends on a pinned acestep.cpp commit and its ggml fork; upgrades are deliberate and
  fully tested.

## ADR-005: One shared engine process over loopback HTTP (F-05)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Models are gigabytes in size and must load once for all plugin instances; an engine crash must never
  take the DAW down.
- **Decision:** One shared engine process spawned on demand; HTTP/1.1 + JSON on 127.0.0.1 with a per-session bearer
  token, using the `cpp-httplib` copy vendored by acestep.cpp.
- **Consequences:** Plugin instances talk to the engine through `EngineClient`; the engine owns models, jobs and
  files; crash recovery relaunches the engine.

## ADR-006: Audio effect with a sidechain song input (F-06)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Generated parts live on audio tracks; the plugin hears the rest of the song only through an input.
- **Decision:** Audio effect; main bus stereo (mono accepted) in and out; sidechain bus "Song" stereo (mono accepted).
- **Consequences:** Hosts without sidechain routing use dropped bounces or, in REAPER, *Grab from project*.

## ADR-007: Render, then play (F-07)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Generation is slower than real time.
- **Decision:** Takes are rendered completely before playback; reported latency is 0.
- **Consequences:** Playback is a sample-accurate read of a finished buffer driven by host position.

## ADR-008: Native JUCE UI (F-08)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** The UI needs OS drag-and-drop to and from the DAW on all OSes, low memory use and one rendering stack.
- **Decision:** Native JUCE UI (`juce_gui_basics`, `juce_animation`, `melatonin_blur`); no WebView, no OpenGL.
- **Consequences:** No WebKitGTK dependency on Linux; effects use cached blur layers (plan §5.2).

## ADR-009: Time-stretch and resampling libraries (F-09)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Takes must be fitted to the project tempo and played at the host sample rate.
- **Decision:** Signalsmith Stretch 1.4.0 for time-stretch; r8brain-free-src 6.5 for resampling.
- **Consequences:** Both are MIT-licensed and compatible with closed-source distribution.

## ADR-010: Test frameworks and validation tools (F-10)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Tests must run on all three OSes; plugins must pass strict validation.
- **Decision:** Catch2 v3.16.1 for tests; pluginval v1.0.4 as an external validation tool only.
- **Consequences:** pluginval (GPL-3.0) is never linked into shipped targets.

## ADR-011: GitHub-hosted CI runners (F-11)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** No permanent macOS or Windows machines are available.
- **Decision:** GitHub-hosted runners `ubuntu-24.04` (Linux release builds, glibc 2.39 baseline), `ubuntu-26.04`,
  `macos-26` (arm64; universal build), `macos-15-intel` and `windows-2025`.
- **Consequences:** macOS and Windows hands-on checks are tracked as pending owner checks until machines are available.

## ADR-012: Models downloaded on first use to fixed folders (F-12)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Model files are 5–12 GB; installers must stay small and downloads verifiable.
- **Decision:** Models are downloaded on first use to fixed per-OS folders (plan §8.9), using a manifest with sizes and
  SHA-256 from a pinned Hugging Face commit.
- **Consequences:** No location prompt; `SIDEMAN_MODELS_DIR` overrides the folder for power users and CI.

## ADR-013: No telemetry; network only for downloads (F-13)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Privacy, and offline use after setup.
- **Decision:** No telemetry; the network is used only for user-started model downloads.
- **Consequences:** Diagnostics reach support only when the user copies them (*Copy diagnostics*).

## ADR-014: Python tools use the standard library only (F-14)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Virtual environments add friction on development and CI machines.
- **Decision:** Project Python tools use only the Python standard library. Sole exception:
  `tools/transcribe/make_reference.py` uses pinned packages and runs only in its own CI workflow (P8.1); its outputs
  are committed.
- **Consequences:** Tools run with the system `python3` everywhere.

## ADR-015: Notes from transcribing takes with a C++ port of Basic Pitch (F-15)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** ACE-Step 1.5 has no symbolic output (plan §8.10.1). MuScriptor's weights are CC BY-NC 4.0
  (non-commercial); ONNX Runtime has no macOS x86_64 packages after 1.23.2.
- **Decision:** Notes come from transcribing takes with Basic Pitch (Spotify, ICASSP 2022 model; code and weights
  Apache-2.0), ported to C++ inside the engine, weights embedded in the engine, no ONNX Runtime. Pitched instruments
  only in 1.0.
- **Consequences:** Parity with the Python reference is tested stage by stage against committed reference vectors.

## ADR-016: MIDI and MusicXML deliverables (F-16)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Every DAW imports MIDI; notation software imports MusicXML; engraving libraries are GPL/LGPL or large.
- **Decision:** Notes are delivered as Standard MIDI File type 1 (via `juce::MidiFile`) and MusicXML 4.0 (partwise,
  uncompressed `.musicxml`). No PDF or engraving inside the plugin.
- **Consequences:** Users print scores from notation software such as MuseScore Studio.

## ADR-017: Sideman-only UI language (F-17)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** Owner requirement: a clean, focused product that is about Sideman, not its components.
- **Decision:** The plugin's UI, copy, downloads and user documents never name the models, libraries or techniques
  behind it (plan §5.8); credits live only in the shipped licence notices. Enforced by `tools/ci/check_ui_terms.py`.
- **Consequences:** Engine error texts are mapped to Sideman copy and never shown verbatim.

## ADR-018: JUCE 9 EULA accepted (Starter tier)

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** F-03 requires the owner to accept the JUCE 9 End User Licence Agreement before JUCE is used under the
  Starter tier.
- **Decision:** The owner confirmed acceptance of the JUCE 9 EULA, Starter tier, on 2026-12-18.
- **Consequences:** JUCE is used under the Starter tier (revenue limit US$20,000 per year; no splash screen required).
  The tier is revisited when annual revenue approaches that limit (plan §17).

## ADR-019: Local checkout location

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** The Project card names `~/sideman` as the local checkout. The owner created the repository
  `vladimirpesic/sideman` on GitHub and the checkout at `~/source/github.com/vladimirpesic/sideman`, and asked for
  development to start there.
- **Decision:** The checkout lives at `~/source/github.com/vladimirpesic/sideman`. No code, script or configuration
  depends on the checkout path; tools locate the repository root relative to themselves.
- **Consequences:** None for the build. The Project card entry is informational and is corrected in the next
  owner-approved plan revision.

## ADR-020: Layout skeleton without placeholder files

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.1
- **Context:** P0.1 asks for the layout skeleton of §9.1, while §0.2 rule 3 forbids placeholders and states that
  anything that cannot be finished in the current task is not added in it. Git does not track empty directories, so
  a skeleton of empty folders would need keep-files with no function.
- **Decision:** P0.1 creates the repository-level files and the folders that receive their real content in P0.1
  (`docs/`, `.claude/rules/`). Every other folder of §9.1 is created by the task that adds its first real file. The
  complete target layout is documented in `README.md` and kept in sync with §9.1.
- **Consequences:** The tree only ever contains working files; `README.md` shows where each part of the system will
  live.

## ADR-021: Submodule pins resolved to commits

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.2
- **Context:** The plan (§7) pins dependencies by tag, version or short commit. Tags can move; a pin must name one
  commit.
- **Decision:** Each pin is resolved against its upstream repository on 2026-12-18 and recorded as a full commit in
  `tools/ci/verify_pins.py`, which CI runs as a gate:

  | Submodule | Pin | Commit | Upstream |
  | --- | --- | --- | --- |
  | `external/JUCE` | 9.0.7 | `ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a` | `juce-framework/JUCE` |
  | `external/acestep.cpp` | dea01b4 | `dea01b490beb0a58dfd6d4b8d37bfb8392236176` | `ServeurpersoCom/acestep.cpp` |
  | `external/acestep.cpp/ggml` | 9b044a1 | `9b044a1dabb929ba14444fab3fdff5ddebe067ee` | `ServeurpersoCom/ggml` |
  | `external/melatonin_blur` | 4147dba | `4147dbac5a2d623f611f90eb44956f6e51d4c995` | `sudara/melatonin_blur` |
  | `external/signalsmith-stretch` | 1.4.0 | `a670068d9aeb64913331d5cc29337b19a457a7df` | `Signalsmith-Audio/signalsmith-stretch` |
  | `external/signalsmith-linear` | 0.6.4 | `de55e6a50ffcf6f8f43f649692d94691c7025151` | `Signalsmith-Audio/linear` |
  | `external/r8brain-free-src` | version-6.5 | `3c930bf6825c0cfea4a813210c83b1a650c820b5` | `avaneev/r8brain-free-src` |
  | `external/Catch2` | v3.16.1 | `08092139210881f01a34e60c5f2fd6afa0ea4024` | `catchorg/Catch2` |

  The ggml commit is the one acestep.cpp itself records at `dea01b4`, so `git clone --recursive` yields it without
  extra configuration.
- **Consequences:** Updating a dependency means changing the submodule and its pin in the same commit, with an ADR.
  Signalsmith Stretch 1.4.0 declares its own nested submodule `cmd/util` (command-line example utilities); a recursive
  clone fetches it, but the build never uses it.

## ADR-022: Clang toolchain named by path

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.3
- **Context:** On the development machine a Swift toolchain directory precedes `/usr/bin` in `PATH` and provides its
  own `clang`, `clang-21`, `llvm-cov`, `llvm-profdata` and `ld.lld` (but not `clang++-21`), so bare or versioned tool
  names can mix two different LLVM builds. The Clang build variants (`asan`, `tsan`, `coverage`, `fuzz`; plan §9.3)
  need Ubuntu's LLVM 21 with its sanitizer, profile and libFuzzer runtimes.
- **Decision:** The Clang presets and coverage tooling name the toolchain by its directory, `/usr/lib/llvm-21/bin`
  (Ubuntu packages `clang`, `lld`, `llvm` on 26.04; the same layout comes from apt.llvm.org packages on CI's
  `ubuntu-24.04`). `tools/dev/check_prereqs.sh` verifies the tools and runtimes there and only notes which `clang`
  `PATH` resolves to. `clang-format` and `clang-tidy` must be major version 21 so formatting matches CI.
- **Consequences:** Builds do not depend on `PATH` order; CI installs LLVM 21 at the same location.

## ADR-023: All work on `main`

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.4
- **Context:** Plan §0.2 rule 8 asks for one branch and pull request per phase, squash-merged after CI passes. Phase 0
  started on a local `phase-0` branch. The owner decided that all work happens on `main`.
- **Decision:** Every commit goes directly to `main`; no working, feature or phase branches are created. The commits
  made on `phase-0` (P0.1–P0.4 part 1) were fast-forwarded onto `main` unchanged, so each task keeps its own commit.
  Commits stay small and follow Conventional Commits.
- **Consequences:** Commit hashes in `docs/PROGRESS.md` are final when written. The CI gates of §10.6 run on every
  push to `main` instead of on pull requests; branch protection (P0.8, §11) is set up with the owner so that it does
  not block direct pushes. Rule 8, P0.8 and §11 are updated in the next owner-approved plan revision.

## ADR-024: acestep.cpp as a subproject and ggml configuration per preset

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.4
- **Context:** Plan §9.2 asks to *verify* that acestep.cpp builds as a subproject added with
  `add_subdirectory(... EXCLUDE_FROM_ALL)`; §9.4 sets the ggml options per platform.
- **Decision (verify result):** acestep.cpp `dea01b4` builds as a subproject without patches when Sideman's
  `cmake/Dependencies.cmake`:
  1. caches `GGML_SOURCE_DIR` before adding it (acestep.cpp otherwise looks for ggml under `CMAKE_SOURCE_DIR`, which is
     Sideman's root);
  2. adds acestep.cpp's `src/`, its root (headers include `mp3/…`) and its binary directory (generated `version.h`) to
     the targets Sideman builds (`acestep-core`, `ace-understand`), because acestep.cpp derives these from
     `CMAKE_SOURCE_DIR`/`CMAKE_BINARY_DIR`;
  3. sets `BUILD_SHARED_LIBS` only while acestep.cpp is added, ON exactly when `GGML_BACKEND_DL` is ON (ggml requires
     it for loadable backends); all other Sideman libraries stay static.

  acestep.cpp compiles itself and ggml with `GGML_MAX_NAME=128`; every Sideman target that includes ggml headers must
  define the same value (struct layout). acestep.cpp writes ggml's shared libraries and backend modules to the build
  root, and ggml loads backends from the executable's directory, so `sideman-engine` is built into the build root.
  Its tests register no CTest tests.

  ggml configuration (`GGML_NATIVE=OFF` everywhere, enforced by `Dependencies.cmake`):

  | Presets | Backends |
  | --- | --- |
  | `dev-linux`, `dev-linux-release`, `ci-linux`, `ci-windows` | `GGML_BACKEND_DL`, `GGML_CPU_ALL_VARIANTS`, `GGML_VULKAN` ON |
  | `ci-macos-engine-arm64` | Metal with embedded library; static (DL off) |
  | `ci-macos-engine-x86_64` | CPU only, static; SSE4.2 ON and AVX, AVX2, BMI2, FMA, F16C explicitly OFF |
  | `asan`, `tsan`, `coverage`, `fuzz` | CPU only, static, no Vulkan, no OpenMP (ggml's own thread pool) |

  ggml enables AVX, AVX2, BMI2, FMA and F16C by default even with `GGML_NATIVE=OFF`, so the macOS x86_64 preset turns
  them off to stay at the x86-64-v2 baseline; that this baseline runs correctly is still to be verified on the
  `macos-15-intel` runner (P0.8/P3.1). The instrumented Linux variants build CPU-only because sanitizers need all code
  instrumented and GPU drivers and the OpenMP runtime are not; Vulkan is covered by the other Linux presets. Whether
  shipped engines use OpenMP (GCC and MSVC builds find it, Apple Clang does not) is decided with measurements in P3.1.
- **Consequences:** Updating acestep.cpp means re-checking these three points. The dev-linux configure reports
  Vulkan shader extension support from the installed `glslc` (shaderc 2026.1).

## ADR-025: Build structure, warnings and instrumentation

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.4
- **Context:** P0.4 asks for the targets of §9.2, while §0.2 rule 3 forbids placeholder code (see ADR-020).
- **Decision:**
  - Each §9.2 target is created by the task that adds its first real sources: `sideman-engine` in P0.4 (a complete
    command line: `--version`, `--help`; the server follows in P0.5), `sideman-common`, `Sideman` and
    `sideman-testhost` in P0.5, `sideman-notation` in P8.4. The `ci-macos-universal` preset (plugins and test host)
    arrives with the plugin targets in P0.5.
  - Each dependency is added with its first consumer: Catch2 (P0.5), r8brain-free-src (P4.1), Signalsmith Stretch and
    Linear (P4.3; their CMake files require CMake 3.24, decided then), melatonin_blur (P6.5).
  - CMake minimum 3.22 (F-02), with policies up to 4.2.
  - Warnings: a strict set (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast` and
    more; `/W4 /permissive-` on MSVC) plus warnings-as-errors, applied per source file to Sideman's own sources.
    Third-party headers (JUCE modules, acestep.cpp) are included as system headers; third-party sources keep their own
    flags.
  - Sanitizer, coverage and libFuzzer instrumentation (`SIDEMAN_SANITIZERS`, `SIDEMAN_COVERAGE`, `SIDEMAN_FUZZ`) applies
    to every target, dependencies included, from `cmake/Instrumentation.cmake` (an addition to the §9.1 `cmake/`
    list).
  - The product version is computed at configure time; a new commit shows in binaries after the next configure.
- **Consequences:** The build tree only contains working targets; `ctest -L unit` has tests from P0.5 on (test
  presets fail when a run selects no tests).

## ADR-026: Engine process, discovery and minimal API

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.5
- **Context:** Plan §8.3 and §8.6 define the engine's lifecycle and HTTP API; P0.5 implements the lifecycle and
  `GET /v1/health`.
- **Decision:**
  - Storage folders (§8.9) are resolved by `StorageLocations` from the environment (`XDG_DATA_HOME`/`XDG_CACHE_HOME`/
    `HOME` on Linux, `HOME` on macOS, `LOCALAPPDATA` on Windows; `SIDEMAN_MODELS_DIR` must be absolute).
  - Single instance: an exclusive lock on `engine-p1.lock` (`flock` on POSIX, an unshared handle on Windows); a second
    engine exits with code 3. Exit codes: 0 stopped normally, 1 failure, 2 usage error, 3 already running.
  - Discovery: `engine-p1.json` is written atomically (temporary file created with mode 0600, flushed, renamed) after
    the server is bound; the engine removes it when it stops. A discovery file found at start-up means the previous
    engine died: the engine logs a crash marker and replaces it.
  - Session token: 32 bytes from the OS generator (`getrandom`, `arc4random_buf`, `BCryptGenRandom`) as 64 hex digits,
    compared in constant time; every route requires it (401 with `{"error":{"code":"unauthorized",…}}` otherwise).
  - `GET /v1/health` reports `backends` as the names of the compute backends the engine loaded from its own folder
    (e.g. `["Vulkan","CPU"]`) and `active_device: null` while no models are loaded (device selection is P2.2/P3.1).
    The backends load on a background thread while the engine starts up and serves, so `backends` is empty until
    loading has finished (amended in P0.8, see ADR-032).
    `POST /v1/shutdown` stops the engine gracefully (used by *Restart engine*).
  - The engine stops on `/v1/shutdown`, SIGINT/SIGTERM (console control events on Windows) or after the idle timeout
    (`--idle-timeout <seconds>`, default 600); SIGPIPE is ignored. ggml's diagnostics go to the engine log.
  - Logs: `<app data>/logs/engine.log`, rotated at 5 MiB, five files kept.
  - JSON is read and written with yyjson and HTTP is served with cpp-httplib (both vendored by acestep.cpp, plan §7),
    behind small Sideman wrappers. The JSON Schemas of §8.6 arrive with the job system's request validation (P2.1),
    which then also covers the health and error responses.
- **Consequences:** The engine's code is a library (`sideman-engine-core`) linked by the executable and its unit tests.

## ADR-027: Plugin to engine connection and engine embedding

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.5
- **Context:** Plugins start the shared engine from their own bundle (§8.3, §9.5) and must not keep an engine alive
  that nobody uses (§8.3 idle shutdown).
- **Decision:**
  - `EngineLauncher` (in `sideman-common`) reads the discovery file and checks `/v1/health` with the token; otherwise it
    starts `<bundle>/Contents/Resources/engine/<platform>/sideman-engine` fully detached (an intermediate child with a
    new session; no inherited descriptors besides standard input, output and error on `/dev/null`;
    `DETACHED_PROCESS` on Windows) and polls every 100 ms for up to 20 s. Linux uses a double fork and `close_range`;
    macOS uses `posix_spawn` with `POSIX_SPAWN_CLOEXEC_DEFAULT` from the intermediate child, because JUCE raises the
    descriptor limit to unlimited there, so closing descriptors up to the limit never ends (amended in P0.8, see
    ADR-032). Platform folders: `x86_64-linux`, `x86_64-win`, `macos` (from `cmake/Product.cmake`).
  - `SidemanCore` connects on a background thread when the editor opens and checks health every 2 s only while the
    editor is open; an unwatched engine therefore reaches its idle shutdown, and the next watch finds or starts it
    again. *Restart engine* asks the engine to shut down, waits for its discovery file to disappear and connects again.
  - `cmake/EmbedEngine.cmake` copies the engine, ggml's shared libraries and every run-time-loaded backend module into
    each plugin bundle after every build (engine RPATH `$ORIGIN`). Development presets then install the VST3 bundle to
    `~/.vst3`; JUCE's `COPY_PLUGIN_AFTER_BUILD` is not used because it copies before the engine is embedded.
  - The plugin's first state version (1) holds the three parameters; data that is not Sideman state, or a newer
    version, leaves the current state unchanged.
  - The P0.5 editor shows the engine status and *Restart engine* with JUCE's default look; error codes map to copy in
    `ui/Strings.h`. The designed interface replaces it in Phases 6–7.
- **Consequences:** Hosts that instantiate plugins while scanning do not start engines.

## ADR-028: Test infrastructure

- **Date:** 2026-12-18 · **Status:** accepted · **Task:** P0.5
- **Context:** Plan §10 requires real tests on real processes and files, isolated from the user's data.
- **Decision:**
  - Catch2 test programs are JUCE console apps (`cmake/Testing.cmake`), registered test case by test case with CTest
    and labelled `unit` or `integration`; `sideman-testhost` tests are labelled `hostload`.
  - Tests that start engines point the per-user folders at a temporary folder through the same environment variables
    the engine reads (`ScopedTestStorage`); the engine inherits them, and every test stops the engines it starts.
  - `sideman-testhost` loads the built VST3 like a DAW (layouts with sidechain, bit-exact pass-through over 600 blocks
    of varying size, song monitor, state round trip) and, with `--with-editor`, opens the editor and checks that the
    embedded engine starts, reports the plugin's version and shuts down. On Linux without a display it runs under Xvfb.
  - `tools/ci/run_pluginval.py` runs pluginval at strictness 10 with temporary storage folders and stops the engine
    that the editor tests start.
  - Sanitizer builds link Clang's shared sanitizer runtime (with a run path to Clang's runtime folder), because the
    plugin is a shared library linked with `--no-undefined` and loaded into the instrumented test host.
  - `.clang-tidy` leaves out five style checks that contradict the code style (braces around single statements,
    `#pragma once`, `#ifdef` instead of `#if defined`, enum sizes) and the Catch2 flag-enum false positive
    (`clang-analyzer-optin.core.EnumCastOutOfRange`).
- **Consequences:** `ctest -L unit|integration|hostload` passes in the `dev-linux`, `asan` and `tsan` presets.

## ADR-029: CLAP format through clap-juce-extensions

- **Date:** 2026-12-21 · **Status:** accepted · **Task:** plan revision 6 (implementation: P0.9)
- **Context:** The owner asked whether CLAP can be added alongside VST3 and AU. Plan revision 5 listed CLAP as a 1.0
  non-goal. JUCE 9.0.7 has no CLAP target (`FORMATS`: Standalone, Unity, VST3, AU, AUv3, AAX, VST, LV2).
- **Evaluation (2026-12-21):** `free-audio/clap-juce-extensions` at `cacbc07` (MIT; CLAP SDK 1.2.10, clap-helpers; JUCE 9
  support since its PR #178) was added to a separate build tree through a CMake project include, without changing the
  repository. `clap_juce_extensions_plugin(TARGET Sideman CLAP_ID com.bass1st.sideman CLAP_FEATURES audio-effect stereo
  mono)` built `Sideman.clap` with no warnings in Sideman's code. clap-validator 0.4.1 (MIT), Debug and RelWithDebInfo,
  three runs: 44 tests, 0 failed, 11 skipped (no 64-bit audio, no note ports, no preset discovery, optional port
  extensions), 2 warnings:
  1. `state-invalid-random`: random bytes are "loaded" without error. JUCE's `setStateInformation` cannot reject data,
     so the wrapper always reports success; Sideman ignores unreadable state and keeps its current state (T5 checks
     this). **Accepted.**
  2. `process-audio-denormals`: denormal input processed 3–6× slower, also in RelWithDebInfo. **Not accepted:** P0.9
     finds where the time is spent and fixes it in Sideman or upstream.
     **Amended in P0.9 (2026-12-21): accepted by the owner.** The time is spent in clap-validator 0.4.1, not in Sideman.
     Its test times 50 blocks per phase including its own input fill, and in the denormal phase that fill computes
     random values in ±`f32::MIN_POSITIVE` without flush-to-zero, so the validator's own arithmetic is what slows
     down. Measured with a host that times only the plugin's `process()` (CLAP C API, 20,000 blocks of 512 samples,
     Debug): Sideman 0.67 µs per block with normal input and 0.71 µs with denormal input (ratio 1.06); the
     validator-style fill 10.4 µs and 95.4 µs (ratio 9.2). Sideman's pass-through costs so little that the fill
     dominates the ratio. `tools/ci/run_clap_validator.py` accepts exactly these two warnings; any other warning fails
     the gate. A clap-validator release that times only `process()` removes this exception.
- **Decision:** Plan revision 6 adds CLAP on Windows, macOS and Linux as F-18 with task P0.9, built from the same JUCE
  plugin target. On macOS a `.clap` is a bundle with the engine in `Contents/Resources/engine/macos/`; on Windows and
  Linux it is a single file installed in its own folder (`<CLAP folder>/Sideman/Sideman.clap`) with the engine in
  `Sideman/Resources/engine/<platform>/` (hosts search CLAP folders recursively, CLAP SDK `entry.h`). REAPER gives CLAP
  plugins its API through the host extension `cockos.reaper_extension` and the track/project through
  `clap_get_reaper_context(host, sel)`; the latter needs the plugin's `clap_host` pointer, which the wrapper does not
  expose at `cacbc07`, so P6.2 adds an accessor upstream (or through an owner fork, ADR). Revision 6 also writes the
  owner decisions of ADR-019 and ADR-023 into the plan.
- **Consequences:** One more submodule (with two nested ones) and one more validation tool; each format bundle carries
  its own engine copy (larger macOS package with VST3, AU and CLAP); the wrapper is unofficial, so it is pinned and gated
  (plan §15).

## ADR-030: Synthetic fixture corpus

- **Date:** 2026-12-21 · **Status:** accepted · **Task:** P0.6
- **Context:** Plan §10.3 asks for at least 24 composed songs (two per genre family) rendered with FluidSynth and
  FluidR3_GM as mixes and per-instrument stems with exact ground truth, committed to the repository, with Git LFS and an
  ADR if the audio exceeds 200 MB.
- **Decision:**
  - 24 songs, two per family, 12.6–20 s long (every song at least the engine's 10 s minimum), 370 s in total with 81
    stems. Coverage: every pitched track (bass, guitar, keyboard, strings, synth, brass, woodwinds) plus drums and
    percussion; swing jazz (`jazz_01`) and swing blues shuffle (`blues_01`); 6/8 (`folk_01`); 3/4 (`ambient_02`,
    `jazz_02`, `folk_02`); a mid-bar start (`pop_02`, audio from beat 3 of bar 1); two-instrument songs (`indie_02`,
    `jazz_02`, `folk_02`).
  - Audio: 48 kHz, 16-bit; the mix stereo, the stems mono (the mid signal of each instrument's stereo render;
    transcription and alignment work on mono). Total 179 MB, so the corpus is committed **without Git LFS**.
  - Each instrument is rendered alone (FluidSynth 2.4.8, FluidR3_GM, reverb and chorus off so onsets stay sharp); the
    mix is the sum of the renders; one gain per song puts the mix peak at −1 dBFS, so the mix's mid signal equals the
    sum of the stems up to rounding. Renders are byte-identical on the same FluidSynth version; the renderer and the
    SoundFont's SHA-256 are recorded in `fixtures/songs/render_info.json`. Another FluidSynth version may change the
    audio, so the committed audio is the reference and re-rendering is a deliberate change (new ADR).
  - Composition is deterministic on every machine and Python version (only `random.Random.random()` with integer
    seeds); `ctest -L unit` checks that a fresh composition reproduces the committed MIDI and ground truth byte for byte.
  - Ground truth conventions: times in seconds from the start of the audio, computed from the MIDI tempo; `bpm` in
    quarter notes per minute also for 6/8 (`folk_01`: 96, i.e. 64 dotted quarters); swing places off-beat eighths on
    the third triplet; `start_beat_offset` gives the audio's start inside bar 1 in quarter notes; drums and percussion
    are separate stems on MIDI channel 10.
  - `tools/fixtures/verify_fixtures.py` (T1) checks the corpus, the ground truth, MIDI against ground truth and the audio
    (format, exact length, mix peak, non-silent stems, mix equal to the sum of the stems, stem onsets within
    −5…+50 ms of the first note; measured 1.6–29 ms).
- **Consequences:** The repository grows by 179 MB once; tests read `fixtures/songs/` directly on every OS.

## ADR-031: Model manifest pinned to commit 666ac70

- **Date:** 2026-12-21 · **Status:** accepted · **Task:** P0.7
- **Context:** Plan F-12 and P0.7: the engine downloads model sets listed in a manifest with sizes and SHA-256 from a
  pinned commit of `Serveurperso/ACE-Step-1.5-GGUF`.
- **Decision:**
  - `engine/models/manifest.json` pins commit `666ac70204440867d8c01ba4b119cc79c95b370a` (the repository's commit on
    2026-12-21; MIT, not gated). Seven sets, eight files, 11.80 GB in total; file names as acestep.cpp's `models.sh`
    uses them:

    | Set | Display name | Files | Size |
    | --- | --- | --- | --- |
    | `ace-core` | Core | `vae-BF16.gguf`, `Qwen3-Embedding-0.6B-Q8_0.gguf` | 1.12 GB |
    | `ace-lm-0.6B` | Arranger | `acestep-5Hz-lm-0.6B-Q8_0.gguf` | 0.71 GB |
    | `ace-lm-1.7B` | Arranger | `acestep-5Hz-lm-1.7B-Q8_0.gguf` | 1.98 GB |
    | `ace-dit-base-Q4_K_M` | Performer | `acestep-v15-base-Q4_K_M.gguf` | 1.45 GB |
    | `ace-dit-base-Q8_0` | Performer | `acestep-v15-base-Q8_0.gguf` | 2.55 GB |
    | `ace-dit-turbo-Q4_K_M` | Sketch performer | `acestep-v15-turbo-Q4_K_M.gguf` | 1.45 GB |
    | `ace-dit-turbo-Q8_0` | Sketch performer | `acestep-v15-turbo-Q8_0.gguf` | 2.55 GB |

    Sizes and SHA-256 come from the API tree (`lfs.oid`); URLs are `resolve/<commit>/<file>` and redirect once to the
    file store, which honours range requests. The pinned URL's headers (`x-linked-size`, `x-linked-etag`) repeat size
    and SHA-256, so `make_manifest.py --check` (weekly CI, plan §11) verifies the pins without downloading.
  - Licence fields: MIT for every set; the text encoder derives from Qwen3-Embedding-0.6B (Apache-2.0), confirmed for
    the notices in P11.3.
  - `fetch_models.py` resolves the models folder exactly like the engine (plan §8.9, `SIDEMAN_MODELS_DIR`), verifies
    present files by SHA-256, downloads missing ones to `<file>.part` with range resume and retries, checks free space,
    verifies size and SHA-256 and renames atomically; on macOS it excludes the folder from Time Machine (`tmutil`).
    Verified on 2026-12-21: download of `ace-core` interrupted and resumed; a present file with one changed byte is
    detected and downloaded again.
- **Consequences:** Updating the models means a new pin and a new ADR. CI fetches `ace-core` with this tool (P0.8);
  the engine's downloader (P2.3) reads the same manifest.

## ADR-032: Continuous integration

- **Date:** 2026-12-21 · **Status:** accepted · **Task:** P0.8
- **Context:** Plan §10.6 and §11 define the CI gates and jobs; ADR-023 replaces pull requests with direct pushes to
  `main`.
- **Decision:** `.github/workflows/ci.yml` runs on every push to `main`, on pull requests and on demand:

  | Job | Runner | Content |
  | --- | --- | --- |
  | `lint` | `ubuntu-26.04` | placeholder scan, Sideman-only UI terms, pins, manifest, shellcheck, markdownlint, clang-format 21, clang-tidy 21 |
  | `linux` | `ubuntu-24.04` | `ci-linux` build (glibc 2.39 baseline); T1, T2, T5; pluginval (T4); fetch and verify `ace-core` (P0.7); artifact |
  | `linux-newest` | `ubuntu-26.04` | the `linux` artifact on the newest Ubuntu: T5 (with the editor under Xvfb), pluginval |
  | `sanitizers` | `ubuntu-26.04` | `asan` and `tsan`: T1, T2, T5 |
  | `coverage` | `ubuntu-26.04` | `coverage`: T1, T2, T5, then `tools/ci/coverage_gate.py` (≥ 80 % lines per area, plan §10.5) |
  | `windows` | `windows-2025` | `ci-windows` (Visual Studio 2026); T1, T5; pluginval; artifact |
  | `macos` | `macos-26` | engine slices (arm64 Metal, x86_64 CPU), `lipo`, universal plugins and test host with the prebuilt engine, ad-hoc signing and verification, auval, T1, T5 (VST3 and AU), pluginval (VST3 and AU); artifact |
  | `macos-intel` | `macos-15-intel` | native x86_64 engine with T1; auval and pluginval on the x86_64 slice of the universal artifact |

  - The LunarG Vulkan SDK 1.4.370.0 is pinned with LunarG's published SHA-256 (Linux: only `glslc` is extracted, because
    Ubuntu 24.04's is too old, plan §9.4; Windows: silent install) and cached.
  - On macOS the AU component is installed in `/Library/Audio/Plug-Ins/Components`: the test host and
    `run_pluginval.py` point `HOME` at a temporary folder to isolate Sideman's storage, which would hide a component in
    the user's Library (`SIDEMAN_TEST_AU_COMPONENT` names the installed bundle for the host-load tests).
  - The AU's song input is checked through the Audio Unit API (`plugins/tests/testhost/AudioUnitChecks.cpp`), the way
    AU hosts configure it: Audio Unit version 2 has no disabled buses (a host leaves the input unconnected), and each
    input has its own stream format. JUCE's AU hosting cannot ask for either, because it applies the AU's in/out
    channel pairs to every bus, so through JUCE the AU is asked only for the layouts it can express.
  - When the editor check cannot reach the engine, the test host prints the last discovery result and the files and
    logs in its temporary storage folder; on macOS a failed job prints the engine's crash reports.
  - The macOS job found that ggml's Metal backend compiles its shader library when it registers, which took 22 s on
    the arm64 runner. The engine loaded its compute backends before it wrote its discovery file, so it missed the
    plugin's 20 s launch timeout (plan §8.3). It now loads them on a background thread (ADR-026).
  - The same job found that the launcher never started the engine on macOS: the detached child closed descriptors one
    by one up to `sysconf(_SC_OPEN_MAX)`, which is unbounded once JUCE has raised the limit to unlimited. macOS now
    launches through `posix_spawn` and lets the kernel close the descriptors (ADR-027).
  - The `tsan` job reported a race inside libstdc++ (2026-12-22): `std::ctype<char>::narrow` caches results without
    synchronisation, every thread writing the same value (GCC bug 77704), and two threads compiling a `std::regex` at
    the same time (cpp-httplib's client, in the test host and in the plugin's engine connection) trigger it in about a
    third of the CLAP editor runs. `tools/ci/tsan_suppressions.txt` suppresses exactly that function, loaded through
    the `tsan` test preset's `TSAN_OPTIONS`; the file accepts only races outside Sideman's code, each with its reason.
  - Actions by major version: `checkout@v7`, `cache@v6`, `upload-artifact@v7`, `download-artifact@v8`; markdownlint-cli2
    0.25.0; pluginval v1.0.4.
  - New gate scripts: `tools/ci/check_no_placeholders.py` and `tools/ci/check_ui_terms.py` (plan §10.6; the UI term list
    is kept in the script) and `tools/ci/coverage_gate.py`. Coverage on 2026-12-21: `engine/src` 86.7 %, `plugins/common`
    87.9 %. Raising it found a real defect: the engine's log route for ggml messages outlived the log at process exit;
    it is now a scoped object.
  - Not yet in CI, because their content does not exist yet: T7 visual regression (P6.5), score and MIDI checks (P8.5),
    `nightly.yml`, `weekly.yml`, `release.yml` and `transcribe-reference.yml` (with the tasks that need them). The
    CLAP steps followed in P0.9 (ADR-033).
- **Consequences:** Branch protection keeps `main` linear and refuses force pushes, without requiring pull requests or
  status checks (which would block direct pushes); a red `main` is fixed before new work (plan §0.2 rule 8).

## ADR-033: CLAP implementation

- **Date:** 2026-12-21 · **Status:** accepted · **Task:** P0.9
- **Context:** Plan revision 6 (F-18, ADR-029) adds CLAP through clap-juce-extensions; P0.9 implements it with the
  engine embedded, a CLAP path in the test host, clap-validator in CI and licence notices.
- **Decision:**
  - `external/clap-juce-extensions` at `cacbc07` with the CLAP SDK 1.2.10 (`195b42a`) and clap-helpers (`a380c97`),
    all pinned in `verify_pins.py`. `Dependencies.cmake` adds it when plugins are built and marks the include folders
    of `clap`, `clap-helpers`, `clap_juce_extensions` and `clap_juce_sources` as system headers, so Sideman's strict
    warnings do not apply to them.
  - `clap_juce_extensions_plugin(TARGET Sideman CLAP_ID com.bass1st.sideman CLAP_FEATURES audio-effect stereo mono)`
    with the wrapper's defaults (normalised parameter values, events applied per block). On Windows and Linux
    `Sideman_CLAP` is built into `CLAP/Sideman/` with `Resources/` beside the file, the installed layout of plan §9.5;
    on macOS it is a bundle. `EmbedEngine.cmake` embeds the engine and the licence notices into every package (VST3,
    AU, CLAP); the development presets install the CLAP to `~/.clap/Sideman/` (macOS `~/Library/Audio/Plug-Ins/CLAP`,
    Windows `%LOCALAPPDATA%\Programs\Common\CLAP`).
  - The engine location rule of plan §8.3 is `engineInPluginPackage()` in `sideman-common`, with unit tests for every
    package layout; `SidemanCore::bundledEngineExecutable()` applies it to the plugin's own binary.
  - `SidemanProcessor` also derives from `clap_properties` and `clap_juce_audio_processor_capabilities` without
    overrides: the defaults describe Sideman's ports (input 0 is the main input), and `getExtension()` is there for
    REAPER's API in P6.2.
  - The wrapper exposes stereo ports only (main in and out as an in-place pair, "Song" as a second input) and no audio
    port configurations; mono tracks get the stereo ports from the host. Its `FIXME` macro builds a message once per
    call site, including on the first processed block, even in Release builds: one allocation on the audio thread
    per process lifetime, inside the wrapper rather than in `processBlock`.
  - `sideman-testhost` hosts CLAP through the CLAP C API (`ClapHost.h`, `ClapChecks.h`): it loads the library with
    `juce::DynamicLibrary`, provides thread-check, log, params, state, latency, audio-ports, GUI, timer and (POSIX)
    file-descriptor support, and processes on a separate audio thread. It checks the descriptor, the ports including
    "Song", latency and tail, the parameters, bit-exact pass-through and the song monitor over 600 blocks of varying
    size, a state round trip with unreadable data ignored, and, with `--with-editor`, that creating the GUI starts the
    engine (the shared check in `EngineChecks.h`, also used for VST3 and AU).
  - `tools/ci/run_clap_validator.py` runs `clap-validator validate --json --hide-output` with temporary storage folders
    (shared with `run_pluginval.py` in `tools/ci/engine_storage.py`), stops any engine the plugin started, and fails on
    any failed or crashed test and on every warning except the two accepted in ADR-029. `check_prereqs.sh` checks
    clap-validator 0.4.1.
  - CI downloads the clap-validator 0.4.1 release assets (Linux, Windows, macOS universal) and checks them against the
    SHA-256 digests GitHub publishes. clap-validator runs in the `linux`, `linux-newest`, `windows`, `macos` and
    `macos-intel` jobs; the CLAP host-load tests run wherever ctest runs host-load tests and on the Linux artifact;
    the macOS job signs the `.clap` bundle; the artifacts contain the CLAP.
  - Licence notices: `tools/licenses/notices.yaml` lists the components compiled into shipped binaries (JUCE, the VST3
    SDK, ggml, cpp-httplib, yyjson, clap-juce-extensions, the CLAP SDK, clap-helpers) with the licence text read from
    each pinned source; `generate_notices.py` writes `docs/THIRD_PARTY_NOTICES.md`, and the lint job checks that it is
    up to date. Each package ships it in `Resources/licenses/`. The components vendored inside JUCE's modules (listed in
    JUCE's `JUCE.spdx.json`) and the components later tasks add are entered by those tasks and checked by the licence
    audit (P11.3).
- **Consequences:** Every push validates CLAP on all OSes; the test host covers VST3, AU and CLAP with the same checks.
  The acceptance in REAPER on Ubuntu ("CLAP: Sideman (bass1st)", "Engine ready") is an owner check.

## ADR-034: UX specification

- **Date:** 2026-12-22 · **Status:** accepted (decisions D1–D23 by the owner, 2026-12-22; the whole specification is
  approved with the prototype in P1.4) · **Task:** P1.1
- **Context:** Plan §5, §6.8–§6.9 and Appendix J describe the user experience and draft its copy; P1.1 asks for a
  complete specification with final copy, which the prototype (P1.3) and the UI tasks (P6.5, Phase 7, P8.7) follow.
- **Decision:** `design/UX_SPEC.md` specifies the window and layout, components, every state with its copy, every
  flow, the description guidance, the complete tooltip catalogue, the message and error catalogue, the keyboard map,
  accessibility, motion and the host-specific variations.
  - Copy carries string IDs: `ui.*` labels, `msg.*` messages, `err.*` errors, `phase.*` progress phases, `a11y.*`
    announcements, `tip.<area>.<control>` tooltips (Strings.h) and `hint.<rule>` check hints (`guidance.json`).
  - The choices the plan left open were decided by the owner through a questionnaire with recommendations (all
    recommendations taken); the specification's §14 records them as D1–D21. The main ones: takes play only while the
    DAW plays, with a REAPER-only ▶ that moves REAPER's play cursor to a take and plays it (which adds `GetPlayStateEx`,
    `SetEditCurPos2` and `OnPlayButtonEx` to plan Appendix B); the first new take is selected at once; 1 take by
    default on the processor, 2 on a graphics card; an A/B *Compare* toggle; Ctrl/Cmd+D offers three chip-level
    variations; an edited description survives an instrument change; a new Sideman picks its instrument from the
    track name; a new song keeps the takes; generating without a song covers the loop or time selection, else a
    *Length* choice; Esc cancels a generation only while the progress has focus; *Fit all* for tempo changes; the tray
    shows *With song / Alone* and a level slider, with a "Takes muted" badge for automated playback; a *Takes*
    settings section with per-project embedding; the welcome card with *Not now*; the user guide opens from the
    installation; the engine chip says "CPU" or "GPU".
  - Copy corrections to the plan's drafts: the G1 hint and the guide footer say the key comes from the song, not the
    project; the *Embed takes* warning avoids a word the UI-terms gate forbids.
  - After the prototype (P1.3, ADR-036) the owner kept its two layouts (D22, D23): the check line has its own line
    under the guidance strip (in the strip in short windows), and More options opens in a popover with segmented
    controls instead of a row under the Generate controls.
- **Consequences:** The prototype (P1.3) is built from the specification; changes the owner asks for in P1.4 are made
  in the specification first. Plan Appendix B lists the three REAPER transport functions for P6.2.

## ADR-035: Design values, font and icons

- **Date:** 2026-12-22 · **Status:** accepted (the owner approves the values with the prototype in P1.4) · **Task:** P1.2
- **Context:** Plan §5.5 defines the dark palette, elevation, shape, type and motion and asks for a light theme at WCAG
  AA (text ≥ 4.5:1); plan §7 asks for the latest Inter and Lucide releases; the UX specification adds layout and timing
  values.
- **Decision:**
  - `design/tokens.json` holds both themes, the contrast rules, elevation, radii, spacing, type styles, motion, layout,
    timing and the icon list. `tools/design/generate_tokens.py` checks it (every contrast rule in both themes, with
    translucent colours composited over the page; durations ≤ 400 ms; regions filling the default window; ordered
    sizes; C++-safe names; every icon a 24 × 24 SVG) and writes `plugins/sideman/ui/DesignTokens.h`: JUCE-free
    `constexpr` values, colours as 0xAARRGGBB. CI's lint job runs it with `--check`; a unit test checks contrast,
    layout and motion on the generated values.
  - The plan's dark colours are kept. Two uses of the accent fall short of AA with them: #7C5CFF as text is 4.41:1 on
    the background, and white on #7C5CFF is 4.35:1 (3.44:1 on the hover colour). #7C5CFF therefore stays the accent
    for graphics (focus rings, outlines, indicators; ≥ 3:1), text in the accent colour uses `accentText` #9B85FF
    (5.5–6.6:1), and primary buttons and selected tiles use `accentFill` #6A4AF0 (white 5.45:1, the plan's pressed
    colour), hover #7151F5 (5.0:1) and pressed #5B3BE0 (6.7:1).
  - Light theme: background #F5F6F8, surface-1 white at 85 %, surface-2 #EBEDF1, text #15171C and #555B66, accent
    #6A4AF0, accent text #5B3BE0, success #0E7A45, warning #9A5800, danger #C42537 (all ≥ 4.5:1 on every surface),
    lighter shadows (10 % and 18 %).
  - Inter 4.1 variable font, upright only (`wght` 100–900, `opsz` 14–32, `tnum` for tabular numerals), with its OFL
    licence in `design/fonts/`. It has no small capitals, so step headings are capitals at caption size with wide
    letter spacing.
  - Lucide 1.95.0: the 50 icons named in `tokens.json`, unchanged, with its licence (ISC; MIT for Feather-derived
    icons) in `design/icons/lucide/`. Lucide 1.x renamed some icons (`triangle-exclamation-point`,
    `circle-exclamation-point`, `trash`, `eighth-note`). Instrument tiles: Drums `drum`, Bass `guitar-electric`,
    Guitar `guitar`, Keys `piano`, Synth `audio-waveform`, Woodwinds `wind`, FX `sparkles`; Lucide has no icon for
    Strings, Brass or Percussion, so `design/icons/sideman/` adds Sideman's own (an upright violin, a trumpet, a pair
    of maracas) on Lucide's grid and stroke.
  - Inter and Lucide enter the licence notices when the plugin embeds them (P6.5).
- **Consequences:** UI code takes every visual value from `DesignTokens.h`; changing a value means changing
  `tokens.json` and regenerating, and a value that breaks a contrast rule cannot be generated.

## ADR-036: Clickable prototype and recorded captions

- **Date:** 2026-12-22 · **Status:** accepted (the owner kept both proposed layouts on 2026-12-22; the prototype is
  reviewed with the specification in P1.4) · **Task:** P1.3
- **Context:** P1.3 asks for a clickable prototype of the whole UX specification in plain HTML, CSS and JavaScript,
  with real copy and with real captions recorded by running `ace-understand` on the fixture songs.
- **Decision:**
  - `design/prototype/` is a set of JavaScript modules with no build step and no dependencies, served from the
    repository root (`python3 -m http.server`). At run time it reads `design/UX_SPEC.md` and shows only its copy, by
    string ID (an ID the specification does not define stops the prototype), takes every visual value from
    `design/tokens.json` (`tools/design/generate_tokens.py` now also writes `design/prototype/tokens.css`, checked in
    CI), component sizes from `engine/models/manifest.json`, and songs from `fixtures/`. It is not shipped.
  - A harness around the window plays the DAW and the computer: a fixture song's stems are the DAW's tracks, the stem
    of the instrument Sideman plays is left out of them and stands in for the takes, engine work runs on timers at a
    chosen speed, failures can be provoked, every state of §5 can be reached directly, and host actions and
    screen-reader announcements are logged.
  - Suggestion cards and the description check's word lists are prototype content (`design/prototype/content/`)
    written from the specification's vocabulary; the engine's template library and vocabulary replace them in P5.1.
  - `tools/fixtures/record_captions.py` runs `ace-understand` on every fixture mix with a named Arranger and Performer
    (files taken from the manifest), seed 42, on the processor, and writes `fixtures/captions/<arranger>/<song>.json`
    (what was heard, the known values, how it was recorded). Both Arrangers are recorded. On these General MIDI
    renders the 0.6B got the key right in 3 of 24 songs and the 1.7B in 4 (each 2 more as the relative key), the tempo
    in 10 and 9, and both described about 10 songs as video-game music; the larger model is not clearly better here.
    The prototype shows the 1.7B captions on its graphics-card computer and the 0.6B elsewhere, as they are.
  - The prototype proposed two layouts that differ from the first version of the specification, and the owner kept
    both (UX_SPEC D22, D23): the check line gets its own line under the guidance strip (in the strip it got about
    250 px at 960 px wide; it stays there in short windows), and More options opens in a popover with segmented
    controls (the row left the editor less than two lines at 640 px). Short windows needed a 100 px Listen region and
    tighter Describe spacing (§3.4).
- **Consequences:** P6.5 and Phase 7 build against the specification and this prototype, and P7.10 compares the plugin
  with it. Tempo and time signature come from the DAW, so unreliable listening affects only the key chip and the
  suggestion ranking: P3.3 measures listening on real recordings, and P5.3 should not rank on genre words from the
  caption alone.

## ADR-037: Sideman's own key estimator

- **Date:** 2026-12-22 · **Status:** accepted (owner decisions, 2026-12-22: the estimator, then its key timeline and
  the key policy study) · **Task:** plan revision 7 (F-19, P4.6)
- **Context:** The captions recorded in P1.3 (ADR-036) show that the model's listening named the right key for 3 of the
  24 fixture songs with the 0.6B Arranger and 4 with the 1.7B, and the right tempo for 9–10. The owner judged a wrong
  key or tempo a dealbreaker for users, declined a generation feasibility test, and asked for a proper key estimator in
  the plan.
- **Decision:**
  - Tempo and metre keep coming from the host (unchanged). The key comes from a key estimator written in this project
    (plan §8.11): harmonic–percussive separation, tuning estimate, harmonic and bass pitch-class profiles from the
    song's audio, in REAPER combined with the MIDI notes of the grabbed tracks, matched against 24 major and minor key
    profiles, with a confidence and alternatives. It uses only the pinned FFT (Signalsmith Linear) and resampler
    (r8brain), needs no models, and runs as the first phase of `audio.analyze`, so the key chip fills within a second,
    also before the engine files are downloaded.
  - Below a confidence threshold the key is reported as unknown and the chip shows "Key ?". Leaving the key out of a
    request does not leave it to the song: the Arranger then chooses the key itself, as poorly as its listening did,
    while the generator also hears the song. The generation settings study (P5.6) therefore compares a correct, a
    wrong and an omitted key and fixes what an unsure estimate sends; until then the best estimate is sent. A key the
    user chooses always wins.
  - The estimator also gives a key timeline: 4-bar windows moved by 1 bar, a Viterbi path over the 24 keys that needs
    4 bars of support to change key, and segments with their keys. When the main key covers less than 80 % of the
    section, the section "changes key": the chip shows "{key} · changes key" with a tooltip that lists the segments
    and suggests generating each part separately. The generator takes one key per request; P5.6 decides between the
    main key, no key, and generating segment by segment with lego regions, each with its own key. Scores and MIDI files
    change key signature where a take's notes change key.
  - The key-profile matcher lives in `sideman-notation` and is shared with the notes' key estimation (P8.4). The
    profile set, the bass weight and the threshold are chosen in P4.6 on synthetic signals and the fixture songs and
    checked, without further tuning, on at least 30 real recordings with keys labelled by the owner. Targets: all 24
    keys on synthetic signals, ≥ 22 of 24 fixture songs, MIREX weighted score ≥ 0.80 on the real recordings with
    ≥ 90 % of reported keys exact.
  - The model's `understand` result is used for the caption and tags only; its tempo, key and metre are logged.
  - Until P4.6, the prototype's key chip shows the fixture song's known key in place of the estimator's result.
- **Consequences:** New task P4.6; the job system publishes partial results (P2.1); `audio.analyze` returns a `key`
  object (§6.4, Appendix D); ReaperBridge reads MIDI notes of grabbed tracks (P6.2, Appendix B); T1, T3, T3a and the
  performance budget gain the estimator's checks; the owner supplies and labels the real recordings for P4.6.

## ADR-038: Phase 1 design approved

- **Date:** 2026-12-22 · **Status:** accepted (owner, 2026-12-22) · **Task:** P1.4
- **Context:** P1.4 asks the owner to review the UX specification and the design values with the clickable prototype,
  to record the approval and to export reference screenshots per state. Phase 6 requires the Phase 1 approval.
- **Decision:** The owner reviewed the prototype, kept both layouts it proposed (UX_SPEC D22, D23), decided that the key
  comes from Sideman's own estimator (ADR-037) and asked to continue with the plan. The specification
  (`design/UX_SPEC.md`, with D1–D23) and the design values (`design/tokens.json`, including the accent and light-theme
  values of ADR-035) are approved as they stand. `tools/design/export_reference.py` exports Sideman's window in all
  74 states of the prototype, dark theme, 960 × 640, to `design/reference/`, with an index.
- **Consequences:** Phase 6 may start when its turn comes. The UI kit (P6.5) and the Phase 7 features follow the
  specification and the reference screenshots; the design review (P7.10) compares the plugin with them. Changes to the
  approved design go through the specification first and need the owner's approval.

## ADR-039: Job system

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P2.1
- **Context:** Plan §8.4 and §8.6 describe the engine's jobs: heavy and light workers, progress, cancel, pause and
  resume of downloads, long-polling of at most 30 s, validation against JSON Schemas, and an HTTP pool of 4 threads.
  Plan revision 7 adds partial results (the key phase of `audio.analyze`, §6.4), and the approved UX keeps the window
  usable while the engine files download (UX_SPEC §5.2), with the key chip filling within a second (§8.11).
- **Decision:**
  - `engine/src/jobs/Scheduler`: job types with a worker, a pausable flag, a params schema and a handler; states
    queued, running, paused, succeeded, failed, cancelled; progress (phase, step, total), ETA and partial results
    reported through a `JobContext`; a `version` that grows with every visible change; results must be JSON objects;
    a handler that throws ends its job as failed (`internal_error`), never the engine. Cancel is cooperative: a queued
    or paused job ends at once, a running one when its handler notices. A pausable job paused while queued leaves the
    queue until it is resumed. Finished jobs stay visible for 30 minutes (at most 500). The engine's idle shutdown waits
    while any job is queued, running or paused; stopping cancels every job and waits for the handlers.
  - Three workers, one job at a time each, in submission order: **heavy** (generation), **light** (analysis, polish,
    post-processing, tempo fit, transcription) and **download**. Plan §8.4 put downloads on the light worker; a
    download of several gigabytes would then hold up every analysis and polish for minutes, contradicting the UX and
    the key phase's one-second target.
  - The HTTP pool has **16 threads** instead of the 4 of plan §8.4: each long-poll holds a thread for up to 30 s, and
    several plugin instances wait on their jobs while `prompts/suggest` must answer within 50 ms.
  - API (plan §8.6, schemas in `engine/src/http/schemas/`, embedded into the engine at build time): `POST /v1/jobs`
    answers 202 `{job_id, state}`; `GET /v1/jobs/{id}?wait_ms=N&since=V` waits until the job's `version` exceeds `V`
    (default: its version when the request arrives) or the job has ended; status bodies carry `version` and
    `partial_result` in addition to the plan's fields; error codes `invalid_request` (with the failing place and problem
    in `details`), `unknown_job_type`, `invalid_params`, `invalid_query`, `job_not_found`, `job_not_pausable`,
    `job_state_conflict`, `stopping`.
  - `engine/src/http/JsonSchema`: a validator for the JSON Schema keywords the engine's schemas use; a schema with any
    other keyword is refused, so no rule is silently ignored. Tests validate responses against the schemas.
  - No job type is registered until its task implements it: `models.download` in P2.3 and the audio jobs from P3.3.
    Until then the scheduler is tested with job types defined in the unit tests, and the routes over real HTTP.
- **Consequences:** Plugin clients long-poll with `since` and show partial results as they arrive. Each job type adds
  its params schema to `engine/src/http/schemas/`. The plan's §8.4 numbers are superseded by this ADR (download worker,
  16 HTTP threads).

## ADR-040: Hardware probe, tiers, settings and timings

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P2.2
- **Context:** Plan §8.7 gives the hardware rows by memory size ("≥ 12 GB free VRAM", "6–12 GB", RAM 24 and 12 GB) and
  §8.6 the routes `GET /v1/system` and `GET/PUT /v1/settings`. The numbers need an exact reading: a 12 GB card never
  has 12 GB free while it drives a display, and computers report less memory than they are sold with (the owner's
  32 GB computer reports 31.2 GiB; a 12 GB laptop about 11.6 GiB). P2.2 tests the choice on real probes of every CI
  runner and the owner's computer.
- **Decision:**
  - **Probe** (`engine/src/system/Hardware`): after the compute backends load, ggml's device registry gives the
    processor's name and features (`ggml_backend_get_features` of the CPU backend) and every GPU and integrated GPU
    (accelerator and meta devices are skipped) with its backend, type and memory; the operating system gives physical
    memory and cores. A GPU's `id` is its PCI bus id when the backend knows it (stable across runs), else the backend's
    device name. Metal on arm64 is unified memory, counted as graphics memory (§8.7). `sideman-engine --probe` prints
    the snapshot (`hardware.json`); every CI job records it as the artifact `probe-<runner>`, and the snapshots
    committed in `engine/tests/data/probes/` are tested with each machine's expected choice.
  - **Rows** (`engine/src/system/Tiers`): GPU rows are classified by the card's total memory (Apple Silicon: what
    Metal may use) and also need free memory for their model sets: the 12 GB row needs 8 GiB free, the 6 GB row
    4.5 GiB (re-measured in P10.1). This replaces the literal "12 GB free", which would keep the large sets from every
    12 GB card. Row sizes are the sizes computers are sold with: physical memory counts down to 1/8 below the row's
    size (firmware and integrated graphics reserve part of it), graphics memory down to 1/16 below (reported almost
    exactly; an 11 GB card stays out of the 12 GB row). Among several cards the larger row wins, then the most free
    memory. Integrated GPUs other than Apple Silicon are used only when chosen in Settings; a chosen card below the rows
    runs the 6 GB row's sets at Draft; a chosen card that is missing gives the automatic choice and a `notice`. Songs
    are limited to 60 s only in the processor row below 12 GB. The sketch performer (no-song mode) is the turbo DiT in
    the performer's quantisation.
  - **Memory budget:** on the processor 75 % of physical memory, leaving at least 4 GiB to the system and the DAW,
    never below 2 GiB; on a GPU 90 % of its memory. A budget set in Settings is kept within 2 GiB and the device's
    memory. Model loading (P3.2) works within it.
  - **Settings** (`engine/src/system/Settings`, `settings.json` schema): `<app data>/settings.json` with `device`
    (auto, cpu or gpu with `gpu_id`), `memory_budget_gb`, `default_quality` and `timeouts.idle_shutdown_s` (60–86400,
    default 600; the `--idle-timeout` option overrides it). `PUT /v1/settings` replaces the whole object after
    validation (400 `invalid_request` with the failing place); files are written atomically (temporary file and rename,
    `plugins/common/AtomicFile`, shared with the discovery file). An invalid file is moved aside to
    `settings.json.invalid`, logged, and the defaults apply.
  - **Timings** (`engine/src/system/Timings`, `timings.json` schema): seconds per unit of work per device
    (`cpu:<name>` or `gpu:<id>`) and measure; each measurement moves the stored value a third of the way towards it,
    so estimates follow the computer without jumping on one slow run. An invalid file is moved aside. ETAs use it from
    P3.2 on.
  - **`GET /v1/system`** answers `{hardware, selection}`, or 503 `backends_loading` with `Retry-After: 1` until the
    compute backends have loaded (they load in the background after the engine reports ready, ADR-026).
  - JSON values compare numbers by value (`4` equals `4.0`), as JSON Schema's `const` and `enum` require; settings
    accept integral numbers in either notation.
- **Consequences:** P2.3 downloads the selection's model sets; P3.2 loads models within the budget and estimates times
  from the timings store; Settings → Performance (UX_SPEC §6.13) shows `GET /v1/system` and saves through
  `PUT /v1/settings`. P10.1 re-measures the rows and the free memory each set needs. When a CI runner image changes,
  its probe artifact replaces the committed snapshot. This ADR refines the reading of plan §8.7's table.

## ADR-041: Model manager and downloader

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P2.3
- **Context:** Plan §8.6 lists `GET /v1/models` (statuses missing, downloading, paused, verifying, ready, corrupt) and
  `POST /v1/models/download`; P2.3 asks for the embedded manifest, HTTPS through JUCE with range resume, `.part`
  files, SHA-256 verification, atomic rename, pause and resume, progress, a free-space check and the macOS backup
  exclusion, and `.claude/rules/engine.md` requires every model file to be verified by SHA-256 before use. Hashing the
  3–5 GB of a tier on every status request or engine start is too slow.
- **Decision:**
  - **Manifest:** `engine/models/manifest.json` is embedded at build time (like the API schemas) and checked when
    parsed: format 1, a 40-digit commit, unique set IDs, the display names of plan §5.8 only, and for every file a
    plain name, exactly the pinned URL `https://huggingface.co/<repository>/resolve/<commit>/<name>`, a positive size
    and a SHA-256. The engine does not start with an incomplete manifest.
  - **Verification records** (`engine/src/models/ModelManager`): the result of each check is kept in
    `<app data>/model-checks.json` with the file's path, size and modification time; a file is hashed again only when
    one of them changes. A file present with the manifest's size but no valid record is *verifying*: a background
    thread checks it (at start and whenever a status request finds one), so models copied in by `fetch_models.py` or
    by hand become *ready* without a download. A file of another size, or with another SHA-256, is *corrupt*. Loading
    a model (P3.2) asks the manager for the verified file and checks it first when needed. SHA-256 is Sideman's own
    implementation (FIPS 180-4, tested with the NIST vectors), fed incrementally, so a download is hashed while it
    arrives and a check can be cancelled between 1 MiB chunks.
  - **Downloads** (`models.download`, download worker, pausable): the job first checks what is present (phase
    `checking`, the name of UX_SPEC §9.2), turns a truncated file into the partial download it continues and removes
    a damaged one, refuses to start when the volume lacks the missing bytes plus 256 MiB (`insufficient_space`, sizes
    in the message), then
    downloads each missing file to `<name>.part` through `juce::WebInputStream` (HTTPS with certificate verification;
    up to 8 redirects to the storage servers) with `Range: bytes=<held>-`. A 200 answer to a range request, a 416, or a
    `Content-Range` that does not start at the held size empties the partial file and starts over. A pause closes the
    connection and resumes with a new range request; a watcher thread aborts a blocked read within 100 ms on pause or
    cancel. Network failures are retried with back-off 2, 4, 8, 16 s, resuming each time, and the job fails after five
    attempts in a row without a byte. The finished file's size and SHA-256 are checked before `.part` is renamed to
    the final name (an existing file is replaced atomically); a mismatch removes the partial file
    (`corrupt_download`). Progress is in bytes (step and total over the job's files), at most four reports a second,
    with the ETA from the rate measured since the job started or was resumed. Cancel keeps the partial file for the
    next download.
  - **Routes:** `GET /v1/models` (`models.json`): folder, free bytes, total on disk (a file shared by two sets counts
    once) and every set with display name, status, size, bytes on disk, licence, the job types that use it and the
    download job working on it. `POST /v1/models/download` (`models-download.json`) refuses unknown sets with 400
    `unknown_model_set` and answers 202 with the job id; progress, pause, resume and cancel use the job routes.
  - **Platform details:** on Linux the engine loads libcurl only when it downloads (plan §9.2) and reports
    `network_unavailable` with the package to install when it is missing (JUCE would otherwise dereference a null
    symbol table). On macOS the models folder is excluded from Time Machine (`NSURLIsExcludedFromBackupKey`).
  - **Tests:** T1 covers SHA-256, the manifest rules and every file condition and set status on real files; T2
    downloads the real `vae-BF16.gguf`, kills the engine in the middle, resumes in a new engine, pauses and resumes,
    checks that only the missing bytes travelled, truncates the file and checks the repair downloads only the missing
    half. The free-space test runs against a real 16 MiB RAM disk: CI mounts it with `sudo`, and locally
    `engine/tests/run_on_small_volume.sh` mounts it in a private user and mount namespace without administrator
    rights. `JobContext` gained `pauseRequested()` and `jobId()` for this.
- **Consequences:** P3.2 loads models through `ModelManager::readyFile`; P7.1 shows `GET /v1/models` on the first-run
  card and starts the tier's sets with `POST /v1/models/download`. The T2 download test needs the network on every
  Linux CI run (about 500 MB from the model repository). The weekly manifest check (§11) remains the guard against
  files that disappear from the pinned commit.

## ADR-042: Cache and file contract

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P2.4
- **Context:** Plan §8.6 requires every request path to be canonicalised and to stay inside `<cache>`,
  `<app data>/takes` or `<app data>/exports`, with outputs only in the cache or beside an input take; P2.4 adds a
  size-limited LRU cleanup that never touches kept takes or exports. The plan names neither the cache's layout in full
  nor its limit.
- **Decision:**
  - **Layout** (`engine/src/storage/CacheStore`): `<cache>/inputs/<uuid>/` (song captures and their notes, written by
    the plugin), `<cache>/results/<job id>/` (job outputs) and `<cache>/analysis/<id>/` (analysis data for later
    generations, P3.2). Ids become a single folder name; anything that could leave the folder is replaced.
  - **Limit:** `cache_limit_gb` in `settings.json`, default 8 GB (1–1024), as part of the settings object that
    `PUT /v1/settings` replaces. A song capture of four minutes is about 90 MB and each take as much again, so 8 GB
    holds many sessions.
  - **Cleanup:** when the engine starts (and after jobs that write to the cache, from P3.3), entries are removed least
    recently used first until the cache is within the limit. An entry's time of use is the newest modification time in
    it; jobs and routes that use an entry refresh it with an empty `.last-used` marker. Entries used in the last
    24 hours are kept even above the limit, so an open session never loses its song or its takes (takes a project
    keeps move to `<app data>/takes` on save, §8.9). Removal never follows symbolic links (`std::filesystem::remove_all`)
    and skips the kept-takes and exports folders even if the cache and the app data were pointed at the same folder;
    an entry that cannot be removed (a file still open on Windows) waits for the next cleanup.
  - **Path guard** (`engine/src/storage/PathGuard`): the roots are created and canonicalised when the guard is made (a
    root may lie below a link, as `/var` does on macOS). A request path must be absolute and free of NUL characters; it
    is canonicalised with every link resolved and must lie component by component inside a root (a sibling named
    `cache-other` is outside `cache`; case is ignored on Windows) and must not be a root itself. Paths outside give
    `path_outside_allowed`; paths inside a root that name nothing, or a folder, give `file_not_found`. Outputs need an
    existing folder inside the cache or the kept takes (never the exports, which belong to the plugin), and an existing
    output must be a regular file, not a link. Conversions between JUCE strings and `std::filesystem` paths keep
    non-ASCII names intact on every OS.
- **Consequences:** the jobs of P3.3, P4.3 and P8.6 resolve their paths through the guard and write into
  `results/<job id>/` or beside the input take; P3.2 keeps analysis data in `analysis/<id>/`. Symbolic-link escapes are
  tested on macOS and Linux; Windows restricts link creation and is covered by the canonicalisation tests.

## ADR-043: Compute device selection and no OpenMP

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P3.1
- **Context:** P3.1 asks for `acestep-core` and ggml on every OS per §9.4 with the backend libraries embedded (done in
  P0.4–P0.8, ADR-024, ADR-032) and for device selection; ADR-024 left open whether shipped engines use OpenMP (GCC and
  MSVC find it, Apple Clang does not) until it was measured. acestep.cpp selects its compute device by the name ggml
  gives it (`backend_set_device("Vulkan0")`, `"MTL0"`, `"CPU"`), otherwise it takes the "best" device itself.
- **Measurement** (owner's i7-8700, six threads as acestep.cpp uses one per physical core, CPU only, `dev-linux-release`
  built with and without `GGML_OPENMP`, same commit, idle machine):

  | Workload | With OpenMP | ggml's thread pool |
  | --- | --- | --- |
  | `ace-understand`, 0.6B Arranger, fixture songs blues_01, funk_01, jazz_01 (20 s each), two rounds | 162.1 s | 164.9 s (+1.7 %) |
  | `ace-synth`, base performer Q8_0, 10 s, 20 steps, two runs | 52.7 s, 49.4 s | 49.1 s, 48.5 s |
  | of which the 20 generation steps | 30.7 s, 33.9 s | 33.7 s, 33.6 s |

  The differences are within run-to-run variation.
- **Decision:**
  - Every engine build uses ggml's own thread pool: `GGML_OPENMP` is OFF in the base preset and
    `cmake/Dependencies.cmake` refuses it, like `GGML_NATIVE`. Shipped engines therefore need no OpenMP runtime
    (`libgomp.so.1` is not on every Linux system; `vcomp140.dll` would have to be installed on Windows), and every OS
    and the instrumented builds run the same threading code.
  - **Device selection** (`computeDeviceName` in `engine/src/system/Hardware`): the tier choice (ADR-040) names a
    device kind and, for a graphics card, its id (PCI bus id or ggml device name); the engine finds the ggml device with
    that id and passes its name to acestep.cpp when models load (P3.2); a card that has disappeared gives
    `device_missing`. The processor is the CPU device.
  - **Backends per build:** CPU everywhere; the Vulkan module is shipped beside the engine on Windows and Linux and
    registers wherever a Vulkan device is present; Metal (ggml's name `MTL`) is built into the macOS arm64 engine and
    always registered. The engine unit tests check this per build (`MTL` registered on Metal builds, the Vulkan module
    present on Vulkan builds) and that every graphics device the probe lists is found by its id.
  - `ace-synth` joins `ace-understand` as a developer tool (`SIDEMAN_BUILD_ACESTEP_TOOLS`) for such measurements.
- **Consequences:** CPU timings for P10.1 start from these numbers (10 s of the base performer at 20 steps: about 49 s on
  the owner's processor). acestep.cpp's `backend_init` calls `exit(1)` when no backend can be created; the engine selects
  only devices it has found, so that path is not reached (P3.2).

## ADR-044: The adapter runs acestep.cpp in the engine

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P3.2
- **Context:** P3.2 asks for an adapter that owns acestep.cpp's model store and mirrors `tools/ace-server.cpp` in the
  engine's process for lego, text2music, extract, understand and the arranger's text modes, with cancellation, phase
  progress (arranger tokens, performer steps, decoder tiles), measured timings, reuse of a song's encoding keyed by
  `analysis_id`, and the memory policy of §8.4 (reference counts, unload over the budget, full unload after five idle
  minutes). Reading acestep.cpp `dea01b4` established:
  - its pipelines (`pipeline-understand.h`, `pipeline-lm.h`, `pipeline-synth.h`) take a cancel callback that they call
    once before every arranger token, performer step and decoder tile;
  - its store has two policies: at most one module on the device (`EVICT_STRICT`, which aborts if two pipelines hold
    conflicting modules at once) or every module kept (`EVICT_NEVER`);
  - it selects the device by ggml name through the global `g_backend_device`, read when the first model loads;
  - `run_lego` conditions the performer on the song's latents only: audio codes from the arranger are not used for
    lego (they are for text2music), so a part over a song needs no arranger pass;
  - songs of up to 1024 latent frames (about 41 s) are decoded in one pass without per-tile cancel checks;
  - it writes its diagnostics to standard error, and plugins start the engine with standard error discarded.
- **Decision:**
  - `engine/src/ace/AceAdapter` links `acestep-core` into the engine (its headers as system headers) and runs **one
    model task at a time** (heavy and light workers queue behind each other for the models; the key phase of
    `audio.analyze`, P4.6, needs no models and is not held up). The store keeps every model (`EVICT_NEVER`) when the
    task's model files, plus 25 % for working buffers, fit the tier's memory budget (ADR-040), and otherwise holds one
    module at a time; a new device, a new budget or (with every model kept) new model files recreate it. A thread frees
    the store after five idle minutes; health reports the device while models are loaded.
  - Tasks: `understand` (song → caption, the arranger's tempo, key and metre, which jobs only log, and the song's
    latents), `polish` (format mode; P5.4 verifies it), `arrange` (audio codes per seed for no-song mode), `perform`
    (lego, text2music or extract; one take per seed in one batch of at most three; the song as latents or audio).
    Requests carry Sideman's fixed values (§6.7): `lyrics` "[Instrumental]", `vocal_language` "unknown",
    `use_cot_caption` false. Lego runs **without the arranger**; the *Variation* control of §6.7, which maps to the
    arranger's temperature, therefore has no effect on parts over a song, which the settings study (P5.6) takes into
    account.
  - Progress: the cancel callback counts steps and reports them with the phase names of UX_SPEC §9.2 (`preparing`
    until the first step, `reading` while the song is encoded, `writing`, `rendering`, `listening`, `polishing`); the
    adapter measures seconds per performer step and per decoder tile for the timings store.
  - `StandardErrorCapture` sends standard error into the engine log ("compute: " lines) while the engine runs, with
    the text after "caption:" replaced so that descriptions are never logged (§8.8).
  - `engine/src/audio/WavFile` reads WAV files with bounds checks (PCM 16/24/32, float 32/64, extensible, 1–8
    channels) and writes 32-bit float WAV atomically.
- **Consequences:** T3 tests (`ctest -L realmodel`, new target) run the adapter on the fixture songs on the processor:
  listening, a part over a song that is bit-identical whether the song comes as audio or as its analysis' encoding,
  two takes in one batch, cancellation between steps, no-song mode (arrange, sketch, pick out) and polish with idle
  unload. Plan Appendix A's arranger fields for lego are not sent.

## ADR-045: Analyze and generate jobs

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P3.3
- **Context:** P3.3 asks for `audio.analyze` (its listen phase) and `audio.generate` with request assembly exactly as
  §6.7, modes `lego` and `text_then_extract`, takes 1–3 with seeds `seed, seed+1, …`, and reuse of the analysis'
  encoding.
- **Decision:**
  - **Request assembly** (`engine/src/jobs/GenerationRequest`, `audio-generate.json`): the part is one of the ten
    tracks Sideman plays; the description is trimmed, white space collapsed, repeated phrases (ignoring case) removed,
    ", instrumental" appended when absent, and sent verbatim (at most 400 characters as written); the host tempo is
    rounded and doubled below 30 or halved above 300; metres map to the numerators of §6.7 ("4" with
    `metre_approximated` for any other); keys must read like "F# minor"; songs are 10–240 s and within the tier's
    limit (`song_too_long`); quality gives 20, 32 or 50 steps unless `steps` (8–64) is given; shift 1.0; guidance and
    the arranger's sampling keep acestep.cpp's defaults until P5.6. Without a seed the engine picks one and reports it.
    `target_lufs` of Appendix D joins the schema with the loudness step (P4.4–P4.5).
  - **Paths** are checked when the job is submitted (a new `JobType::check` hook): 400 `path_outside_allowed` or
    `file_not_found` (ADR-042). Songs at other rates are converted to 48 kHz (P4.1).
  - **`audio.analyze`** (light worker): reads the song, waits for the compute backends, and with the tier's files
    present listens (`listening`), logs what the arranger heard of tempo, key and metre, keeps the song's latents in
    `<cache>/analysis/<analysis_id>/` and returns `{analysis_id, duration_s, caption}`. Without the files it returns
    `caption: null` (§6.4). Listening uses a fixed seed, so a song always gets the same caption.
  - **`audio.generate`** (heavy worker): `lego` plays the part over the song with the tier's performer, from the
    analysis' latents when `analysis_id` names one in the cache (else from `song_path`); `text_then_extract` lets the
    arranger write the music, the sketch performer (turbo, 8 steps, shift 3) play it, and the base performer pick out
    the part (`pickingOut`) from each take. Takes are written to `<cache>/results/<job id>/take<n>.wav`; the result
    lists them with their seeds and the values sent (`caption_used`, `bpm`, numerator, key) and the seconds per phase.
    Missing model files fail the job with `model_missing` (the plugin offers the download). The ETA comes from the
    timings store (seconds per performer step per take-second, per decoder tile); each run updates it. The cache is
    cleaned up after each generation.
- **Consequences:** P4.5 adds alignment, tempo fit and loudness (`locking`) to `audio.generate`; P4.6 adds the key phase
  to `audio.analyze`; P5.3 adds tags. T2 checks validation and the behaviour without model files; T3 analyses a fixture
  song and plays a part over it through the real engine.

## ADR-046: Resampler

- **Date:** 2026-12-22 · **Status:** accepted · **Task:** P4.1
- **Context:** P4.1 asks for r8brain conversion between 44.1, 48, 88.2, 96 and 192 kHz with sine-sweep ripple and
  aliasing thresholds. Using r8brain's C++ classes directly compiles its templates into Sideman's translation units,
  where clang-tidy's path-sensitive analyzer reports two findings inside r8brain's own headers (a virtual call during
  construction in `CDSPBlockConvolver`, and a null dereference in the filter cache of `CDSPFIRFilter` that needs a cache
  of one entry at its 96-entry limit); clang-tidy keeps such findings because their paths start in Sideman's code.
- **Decision:**
  - `sideman-r8brain` compiles `r8bbase.cpp` and r8brain's own C interface, `DLL/r8bsrc.cpp`, as plain object files
    (`R8BSRC_DECL` empty, as the file documents). Sideman calls only that interface (`r8b_create`, `r8b_process`,
    `r8b_delete`), so r8brain's code is compiled and checked only in its own target, with no check turned off.
  - `engine/src/audio/Resampler` converts each channel with a 24-bit-quality resampler (`r8brr24`, 2 % transition band),
    which consumes its latency itself; silence after the input lets the filter finish, and the output has exactly
    round(frames × target ÷ source) frames, so a sound keeps its place in time. Rates from 8 to 384 kHz are accepted.
  - Songs at another rate are converted to 48 kHz when a job reads them.
  - Thresholds (T1): sines from 0.5 % to 90 % of the lower Nyquist frequency keep their level within ±0.05 dB for every
    conversion between 48 kHz and 44.1, 88.2, 96 and 192 kHz; a sweep entirely above the new Nyquist frequency comes
    out at least 110 dB lower (no aliases); a click keeps its time within one sample, and channels stay apart.
  - acestep.cpp, now linked into the engine, and r8brain join `THIRD_PARTY_NOTICES.md`.
- **Consequences:** the plugin's audition at the host rate (§8.5 step 5, Phase 7) uses the same library and interface.

## ADR-047: Post-processing: alignment, tempo, loudness

- **Date:** 2026-12-23 · **Status:** accepted · **Tasks:** P4.2, P4.3, P4.4, P4.5
- **Context:** Plan §8.5 step 4 locks each take to the song: onset-envelope alignment within ±250 ms, a tempo check
  with a Signalsmith stretch when the take is more than 0.5 % off the host tempo, trim or pad to the song's length,
  and −18 LUFS integrated with the true peak at most −1 dBTP; P4.3 adds `audio.fit_tempo`. Measuring the aligner on
  the fixture recordings showed:
  - the same recording moved in time is found again within 0.2 ms;
  - a stem against its whole mix is found 5–25 ms off (bass about 7 ms, guitar about 25 ms), because different
    instruments' onsets register at different times in a spectral-flux envelope;
  - music that repeats every beat fits almost equally well a beat away, so a single highest peak can be the wrong one;
  - over all 35 stems of the fixture songs against their own mixes (true offset 0), every measurement with a normalised
    correlation of at least 0.2 was within 21 ms (drums, guitars and keyboards within 6 ms; bass parts up to 20 ms
    late), while the six below 0.2 were off by up to 122 ms: a weak correlation is no measurement;
  - a generated drum part over a fixture song without its drums (144 BPM shuffle) correlated best 126 ms early
    (0.36), a swung eighth away, against 0.23 at +5 ms: with the full ±250 ms the take was moved off the beat. A part
    other than the song's own fits the song about as well a subdivision away, and takes are made in the song's time,
    so the search for a take is limited to half a sixteenth note (52 ms at 144 BPM, 75 ms at 100 BPM); the T1 tests
    of the aligner itself keep ±250 ms.
- **Decision:**
  - **Onset envelope** (`engine/src/audio/Onsets`): spectral flux of 2048-sample Hann frames every 128 samples
    (2.7 ms at 48 kHz) over the bins up to 8 kHz, on magnitudes compressed as log(1 + 1000·|X|), which keeps a start
    after digital silence an ordinary onset. FFT from signalsmith-linear (pinned with Signalsmith Stretch).
  - **Alignment** (P4.2): the envelopes are cross-correlated within ±250 ms; among the correlation peaks within 10 %
    of the highest the smallest offset is taken (takes are made in the song's time), refined below one envelope step
    by parabolic interpolation. A song's envelope is made once for all its takes.
  - **Tempo** (P4.3, `engine/src/audio/Tempo`): the beat period within ±8 % of the requested tempo whose multiples
    best line up in the take's envelope autocorrelation (mean over the multiples up to 12 s, 0.02 % steps, parabolic
    refinement). `changeTempo` uses Signalsmith Stretch's whole-buffer mode, so the take's start stays in place and
    its length is exactly the ratio. `audio.fit_tempo` (light worker, phase `fitting`) writes the fitted take beside a
    kept take, else into the job's results folder in the cache.
  - **Loudness** (P4.4, `engine/src/audio/Loudness`): BS.1770-4 K-weighting (coefficients from the analogue prototypes,
    exact at 48 kHz and valid at any rate), 400 ms blocks overlapping by 75 %, absolute gate −70 LUFS, relative gate
    −10 LU; true peak with the 48-tap interpolation filter of BS.1770-4 Annex 2 (4× below 88.2 kHz, 2× to 176.4 kHz).
    The gain reaches the target unless the true peak would pass the ceiling, which then sets it (no limiter: takes
    keep their dynamics).
  - **Wiring** (P4.5, `engine/src/audio/PostProcess`, phase `locking`): per take, the tempo is measured and corrected
    first (a stretch moves later onsets), then the offset is measured against the song (lego with a `song_path`) within
    half a sixteenth note at the requested tempo (at most the 250 ms of plan §8.5) and removed only when it is at
    least 20 ms (the spread of instruments' onsets) with a normalised correlation of at
    least 0.2; the take is then cut or padded to the song's length and brought to `target_lufs` (default −18) under
    −1 dBTP. The result reports, per take, the measured tempo and stretch ratio, the measured offset with the
    correlation it was measured with (`alignment_strength`) and the removed offset, the gain, and the loudness and
    true peak after it.
  - Tests (T1) use the fixture recordings: shifts up to half a beat found within 5 ms (further, a recording that
    repeats every beat fits a beat away and the smaller offset is taken); stems against their mixes within 30 ms;
    loops stretched by ±3 % measured and brought back within 0.2 %; EBU Tech 3341 cases 1–5 within ±0.1 LU and true
    peaks within +0.2/−0.4 dB; a take made 2 % slow and 60 ms late locked back within 15 ms and to −18 LUFS (or the
    ceiling). T2 runs `audio.fit_tempo`; T3 checks a generated take's lock: length, loudness, the offset removed
    exactly when it was measured clearly, and the residual offset < 20 ms, with a correlation of at least 0.2, for a
    drum part played over a fixture song without its drums (a bass part against a whole mix measured 0.13 in the
    first generated take, so its offset cannot be judged that way; two different drum parts do not mark each other's
    beat either: the generated part against the song's own drum stem showed peaks at −85, +29, +55 and +181 ms).
- **Consequences:** the 20 ms threshold, the window and the 10 % peak rule are revisited with real generated takes in P5.7 and
  P10.1. Notes (P8) are written from the locked take; *Fit to new tempo* writes them again (§8.5 step 7).
- **Owner decision (2026-12-23):** the search window stays at half a sixteenth note (at most 250 ms); the window, the
  20 ms threshold and the strength floor are revisited with real takes in P5.7 and P10.1 as planned.

## ADR-048: Key estimator

- **Date:** 2026-12-23 · **Status:** accepted (the gate on the owner's recordings is open) · **Task:** P4.6
- **Context:** Plan §8.11 specifies Sideman's own key estimator (audio chroma with harmonic–percussive separation,
  tuning, harmonic and bass pitch-class profiles, MIDI notes, published key profiles, a bass term, confidence, a key
  timeline) and asks P4.6 to choose the profile set, the bass weight `w` and the threshold `τ` on the synthetic signals
  and the fixture songs, then check them on the owner's labelled recordings.
- **Decision:**
  - **Library split:** the key-profile matcher (24 templates from the Krumhansl–Kessler, Temperley and
    Albrecht–Shanahan profiles, Pearson correlation, the bass term with a tonic-and-fifth template (fifth weighted
    0.5), confidence as the margin between the best two scores with 0.2 counting as full confidence, MIREX score, key
    names in the request form) is the first part of `sideman-notation` (`notation/src/KeyProfiles`), for P8.4 as well.
    The audio part is `engine/src/audio/KeyEstimator`.
  - **Audio chroma** exactly as §8.11 lists it (22 050 Hz, 8 192-sample Hann frames every 2 048, 17 × 17 median
    filtering with power-2 soft masks, tuning from the peaks between 100 and 2 000 Hz, harmonic sums with weight
    0.6^(h−1), ±2/3-semitone cos² spreading, a −40 dB frame gate, a bass profile from 50–250 Hz). Two measured
    additions keep 60 s within 250 ms on one core: peaks more than 60 dB below a frame's strongest are left out (they
    carry no weight), and the resampling to 22 050 Hz uses r8brain's 16-bit filters with a 30 % transition band
    (`ResampleQuality::analysis`: the band up to 7.7 kHz is kept; only up to 5 kHz is analysed). Medians run as sliding
    sorted windows.
  - **MIDI notes** (`notes.json`) are blended as §8.11 states; `source` is `audio+notes` when they cover any time.
  - **Timeline:** four-bar windows moved by one bar (8 s and 2 s without tempo and metre), a Viterbi path with a change
    cost of 0.5 score units, then each change is placed on the bar within two bars that best separates the two keys,
    scored on one-bar profiles. The main key is the key covering most of the song; `changes_key` below 80 %.
  - **Settings:** Albrecht–Shanahan profiles, `w` = 1.0 (best on the fixture songs: 16 of 24, MIREX 0.75; the sweep
    is in `docs/analysis/KEY_EVALUATION.md`). `τ` = 0.3 is provisional until the owner's recordings exist: on the
    fixture songs the errors are relative keys with high confidence, which no threshold separates.
  - **Results:** every synthetic target of §8.11 is met (24 of 24 keys for every variant, key changes on the bar,
    silence and noise without a key, the time budget). The fixture target (≥ 22 of 24, MIREX ≥ 0.90) is not: the
    fixtures label several songs by their first chord, and their own ground-truth notes name the relative major (the
    same three profile sets give 15, 14 and 15 of 24 from the notes alone). The fixture test holds the reached level
    (16 exact, at least 22 read as one key) so that regressions are noticed.
  - **Interfaces:** the key phase opens `audio.analyze` (phase `key`, no model files, partial result `{key}`), with
    optional `notes_path`, `bpm` and `time_signature`; `key-estimate.json` defines the key, and the analysis result
    carries a copy that a test keeps identical. `sideman-engine --estimate-key <wav> [--notes] [--bpm
    --time-signature]` prints it, with `--profiles`, `--bass-weight`, `--threshold` and `--change-penalty` for
    `tools/analysis/evaluate_keys.py`.
- **Consequences / for the owner:** (1) decide how the fixture target applies to songs labelled by their first chord:
  relabel them by their notes, count the relative key, or add progressions with cadences to the corpus; (2) provide
  the labelled recordings of §10.3 (at least 30) to set `τ` (≥ 90 % exact among reported) and run T3a; (3) listen to
  five songs reported as "Key ?" or with another key (P4.6 acceptance). P5.6 measures the request policy for unsure
  keys and key changes.
- **Owner decision (2026-12-23):** the fixture songs stay a regression check at the reached level (16 exact, at least
  22 read as one key); the acceptance gate is T3a on at least 30 labelled real recordings (at least 90 % exact among
  the keys reported). `τ` is chosen on those recordings by leave-one-out (each song is scored with the `τ` chosen on
  the other songs), so the reported numbers stay held-out. The owner provides the labels; the recordings are evaluated
  locally and are not committed. The plan's §8.11 targets and P4.6 say so since revision 8.

## ADR-049: Vocabulary

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P5.1
- **Context:** Plan §6.3, §6.8 and §6.9 read descriptions and captions through `engine/prompts/vocabulary.json`: every
  term tagged with its dimension and instruments, synonyms, relation phrases, opposite pairs, the chip vocabulary of
  Appendix J.2 and the `gm_programs` table of §8.10.4, tested on at least 100 recorded captions.
- **Decision:**
  - **Files:** `engine/prompts/vocabulary.json` with `engine/prompts/schema/vocabulary.schema.json`. The prompt
    library and its schemas are built into the engine (`cmake/EmbedText.cmake` writes them as string literals of at
    most 12 000 bytes, under MSVC's limit) and read once (`Vocabulary::embedded()`).
  - **Content:** 208 terms (sound, playing, feel, style, shape) with their instruments, synonyms and a tooltip for
    the unusual ones; the ten instruments' words; 35 genres in the 12 families; 15 moods; three energy levels; eight
    relation patterns ("locked to the {other}", "answering the {other}", …); 12 opposite pairs; vocal words; the chip
    menus and ghost text of each instrument (J.2); General MIDI programs by keyword with a default per pitched
    instrument.
  - **Reading** (`engine/src/prompts/Vocabulary`): whole words, case ignored, longest phrase first. Relation phrases
    are found first; their words are neither instrument mentions nor vocals. A term inside a longer term is that
    term's word. An instrument word inside a term of the part ("sweeps" in "filter sweeps" for a synth, "808" in
    "808 kit") or inside a genre ("drum and bass") is no mention of that instrument, unless the term names only it.
    Terms of other instruments do not count for a part. A genre covers the style dimension and a relation phrase the
    playing dimension (§6.8).
  - Words that name no instrument in particular are descriptions, not instrument words: "groove", "riff",
    "textures", "atmospheres", "noise". Two words change dimension with the part, as UX_SPEC §7.2 lists them:
    "punchy" horns are a feel, "airy" effects a feel.
  - **Menus:** each instrument's four menus start with the seed phrases of UX_SPEC §7.2 and continue with the
    vocabulary's terms of that dimension for the instrument (its own first), 12 phrases each (the spec asks 8–16).
    Every menu phrase reads as a term of its own dimension and names no other instrument; the ghost texts are those
    of §7.3. Tooltips are a phrase → text map: the 33 phrases of §7.2 word for word, and Sideman's own for phrases the
    menus and templates add ("rim clicks", "one drop", "tumbao", …), which the owner reviews with the UI copy.
  - **Corpus:** the recorded captions of the 24 fixture mixes (both arranger sizes) and of their 81 stems
    (`tools/fixtures/record_captions.py --stems`, the smaller arranger), 129 captions. At least 95 % of captions must
    give an instrument and a genre, mood or energy; at least 95 % of stem captions must name an instrument (80 of 81
    do), and the drum stems must be heard as drums (14 of 16). A stem's caption names its own instrument for only 31
    of the 81 stems: the model hears most of the fixtures' rendered melodic stems as a plucked synth, a chiptune
    lead or a digital piano, and the vocabulary reads what the caption says.
- **Consequences:** ranking (P5.3) and the description check (P5.5) use this reader; the templates are checked
  against it (P5.2). New template or guidance words are added here first.
- **Owner decision (2026-12-23):** Sideman's own tooltips (hi-hat rolls, rim clicks, one drop, train beat, tumbao,
  rasgueado, offbeat chops, montuno, ostinato) are kept and added to the UX_SPEC §7.2 tooltip table, so the spec stays
  their source.

## ADR-050: Template library

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P5.2
- **Context:** Plan §6.3 layer 1 and Appendix C: 250–350 templates, 10 instruments × about 12 families × 2–4 roles,
  in the model's comma-separated style, all four dimensions covered, no tempo, key, metre or vocal words, slots and
  3–6 chips with alternatives, each chip tagged with its dimension.
- **Decision:**
  - **Library:** 282 templates in `engine/prompts/templates.json` (schema `template.schema.json`). Every instrument
    has 20–35 templates in 11 or 12 families (no synth or effects templates for blues, no woodwinds or percussion for
    metal).
  - **Slots and chips:** a caption is comma-separated phrases; a `{slot}` stands for its chip's text. Slot names are
    their vocabulary categories, Appendix C's `variant`, `tone`, `feel`, `energy` and `genre` plus `playing` and
    `style`; a chip's id is its slot. An inactive chip leaves out the phrase holding its slot. A chip has a label, its
    dimension, its text, 1–8 alternatives and `default_active`. A style chip starts inactive when the template also
    has a genre chip and five chips: the genre covers the style, and fewer words leave the generator more freedom
    (§6.7).
  - **Roles** for ranking (P5.3): `foundation`, `accompaniment`, `lead`, `texture`, `fills`. `bpm_range` is given
    where a part depends on the tempo (half-time feels, house, drum and bass, ballads).
  - **Checks:** the engine refuses a library (`invalid_templates`) that fails the schema or has duplicate ids, a slot
    without its chip or a chip without its slot, a chip tagged with another dimension than its category's, repeated
    chip texts, or a malformed slot. Tests (T1) check that every chip text and alternative is a phrase of its
    category for the template's instrument (variant: the instrument's own sound words; genre: a genre of the
    template's families; style: an era or production word); that every caption a template can give (as it comes,
    with each alternative, with each chip left out, all chips on) is whole, at most 400 characters, and names only
    its own instrument and no vocals; that each template as it comes covers all four dimensions; and that no two
    templates give the same caption. Zero description-check hints on every template is tested with P5.5.
- **Consequences:** P5.7 rates the templates by listening (median ≥ 3.5) and rewrites or drops the ones that fail;
  the template words added to the vocabulary for this library (for example "one drop", "train beat", "montuno",
  "hand claps") stay with it.

## ADR-051: Ranking and filling

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P5.3
- **Context:** Plan §6.3 layer 2 ranks templates by family match, mood and energy compatibility, complementarity and
  tempo suitability from the analysis mapped through the vocabulary; §6.4 adds the tags to `audio.analyze` and
  `POST /v1/prompts/suggest` (≤ 50 ms, deterministic order).
- **Decision:**
  - **Tags** are read from the caption through the vocabulary: genres with their families, moods, energy and the
    instruments heard. They are part of the `audio.analyze` result and kept in the analysis folder
    (`analysis.json`), also for an analysis made without listening (no tags, no encoding; a generation that names it
    without a `song_path` gets `analysis_not_found` saying why).
  - **Route:** `POST /v1/prompts/suggest` (`prompts-suggest.json` → `prompts-suggest-result.json`) answers from the
    built-in vocabulary and templates, which the engine reads when it starts; the response is the plan's array of
    `{template_id, title, caption, chips}`, each chip with its `text`, `dimension`, `active` and the other texts as
    `alternatives`. `count` defaults to 6; an unknown `analysis_id` is `400 analysis_not_found`.
  - **Score** (`engine/src/prompts/Suggestions`): family match +3; one of the song's own genres among the genre chip's
    texts +0.5; energy +1 when equal, +0.25 one level apart, −1 when opposite; +0.5 per shared mood (at most two); +1
    per relation phrase to an instrument the song has ("locked to the kick" over drums), −0.5 to one it lacks
    ("doubling the guitar" without a guitar); a part the song lacks gains +0.5 for its foundation role, a part the
    song already has gains +0.5 for accompaniment, texture and fills and loses 0.5 for foundation and lead; −2 when
    the host tempo is outside the template's `bpm_range` (inside: no bonus, so a tempo-specific part is not preferred
    over parts for any tempo); −1 for a metre outside `metres`. Ties keep the library's order, which also orders the
    suggestions for an instrument alone.
  - **Filling:** the genre chip takes the first of its texts that names one of the song's genres, the feel chip the
    first that matches the song's energy or one of its moods.
- **Consequences:** the weights are first estimates; P5.7 checks them with the listening ratings. Suggestions take
  under a millisecond in release builds (budget 50 ms).

## ADR-052: Polish

- **Date:** 2026-12-23 · **Status:** accepted (whether *Polish* ships: owner, with P5.6/P5.7) · **Task:** P5.4
- **Context:** Plan §6.3 layer 3: *Polish* rewrites a description with the arranger's text-only `format` mode, which
  the model's documentation describes as expanding a short caption; *verify* that it returns the caption without
  audio codes; the result is shown as a change the user can accept or undo and re-checked (P5.5).
- **Verification** (acestep.cpp `dea01b4`, `src/pipeline-lm.cpp`):
  - The format mode never writes audio codes (`skip_codes`); a polish takes seconds on the CPU (T3 bound 60 s).
  - With the caption lock that keeps descriptions verbatim for generation (`use_cot_caption=false`, §6.7) the format
    pass skips the caption and returns it unchanged, so the first adapter's *Polish* echoed its input. *Polish*
    therefore unlocks the caption for its own pass only.
  - The rewritten text is prose about a whole song. "funky bass" became "An energetic and virtuosic funk-rock
    instrumental. The track is driven by a tight, groovy rhythm section featuring a punchy slap bass and a crisp
    acoustic drum kit. A clean-toned electric guitar takes center stage, …".
- **Decision:** the `prompt.polish` job (light worker, phase `polishing`; params `{caption, instrument,
  analysis_id?}` → `{caption}`) loads only the arranger, gives it the song's length when the analysis is named,
  uses a new seed each time, and returns the text as the editor takes it (one line, no closing full stop, at most
  400 characters cut after the last whole phrase); an empty rewrite fails with `polish_failed`. Without the
  arranger's files it fails with `model_missing`.
- **Consequences / for the owner:** as the model writes it, a polished description names other parts, which the
  description check (P5.5) reports as hints on the offered text. Choices for P5.6/P5.7: keep *Polish* with those
  hints, frame the input as a single part before the pass, or leave *Polish* out.
- **Owner decision (2026-12-23):** *Polish* stays and is filtered to the part: the input is framed as a single part
  of the chosen instrument, and the phrases of the rewrite that name other instruments (as the description check finds
  them) are dropped before the text is offered. Listening in P5.6/P5.7 confirms that the result helps.
- **Built (2026-12-25):** the input is "{Instrument} part only, no other instruments: {description}"; the rewrite is cut
  at sentence ends, commas, semicolons and "and", and phrases that name another instrument or vocals are dropped.
  First results with the 0.6B arranger still read as prose about a whole song ("An upbeat, groovy nu-disco track built
  on a foundation of a tight, …"), sometimes with dangling fragments; P5.7's listening decides whether *Polish* stays
  visible.

## ADR-053: Description check and guide content

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P5.5
- **Context:** Plan §6.8–§6.9 and §6.4: rules G1–G8 in `engine/prompts/guidance.json`, data-driven and
  deterministic, relation phrases first and exempt from G2–G3; `POST /v1/prompts/check` (≤ 20 ms) and
  `GET /v1/prompts/guide`; the *Polish* result re-checked; a labelled corpus of at least 200 descriptions; no hint on
  any shipped template. The copy is UX_SPEC §7.4–§7.5.
- **Decision:**
  - **guidance.json** (schema `guidance.schema.json`) holds the hints (copy id of UX_SPEC §7.4, rule, level,
    message, fix buttons), what the rules look for (G1 patterns as ECMAScript expressions, the slow and fast words of
    G5 with 140 and 80 BPM, the limits of G6 and G7, the words that describe a change over time, the negations of
    G8), each instrument's part name for messages ("a keys part", "one drum part"), and the guide (works well,
    avoid, two vague → specific examples per instrument). Opposite pairs and vocal words stay in vocabulary.json, so
    each list exists once.
  - **Rules** (`engine/src/prompts/Guidance`): G1 reports each match once (overlapping patterns give the longest);
    G2 vocal words outside relation phrases; G3 each other instrument named outside relation phrases, the part's own
    terms and genre names, or, when the description never names its own instrument or one of its sound words, one
    hint that it reads like the other instrument's part with *Switch to …*; G4 an opposite pair found as terms
    (with their synonyms) or words, unless the text describes a change ("starts", "gets", "then", … or a shape
    phrase); G5 a slow word at 140 BPM or more, a fast word at 80 BPM or less; G6 fewer than two dimensions, its fix
    opening the first uncovered dimension's menu; G7 more than 12 phrases or 40 words; G8 a negation with the word
    after it (on until P5.6 decides). An empty description has no hints (the ghost text shows).
  - **Responses:** coverage of the four dimensions and all hints, warnings first, then by rule and position (the
    plugin shows two). Spans count characters (Unicode code points), as the editor does. Each hint carries its copy
    id and `fixes`, a list of up to two buttons, where the plan names one `fix`: UX_SPEC §7.4 gives G4 *Keep “a”* and
    *Keep “b”*. The guide returns the ghost text, the four dimensions with three examples and their menus with
    tooltips, works well, avoid and the two examples.
  - **Polish** results carry the check of the rewritten text; `prompt.polish` takes an optional `host_bpm` for G5.
  - The reader no longer counts a genre word inside a longer term ("acoustic" in "acoustic kit" or
    "steel-string acoustic" is no folk tag).
- **Tests (T1, T2):** the corpus `engine/tests/data/prompts/check_corpus.json` (236 descriptions: 30 clean ones for
  all instruments, each with one known violation added, relation-phrase exemptions, opposites with and without a
  change, tempo words at both sides of the limits, thin, long and other-instrument descriptions, combinations), whose
  labels come from how each description was built; no hint on any caption a template can give (every alternative and
  chip state, at the template's tempo), on the guide's examples and on the ghost texts; the schemas; under 20 ms per
  check; the routes through the engine.
- **Consequences:** P5.6 decides whether G8 stays; P7.4 shows the hints and menus from these responses.

## ADR-054: Host position and tempo map

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P6.1
- **Context:** Plan §8.5 stamps captures with the host position (start PPQ and seconds, tempo and metre at the start,
  the tempo-change flag), plays takes locked to their start ("in REAPER recomputed through the tempo map"), and §8.10
  numbers bars from the project (`start_bar`, `start_beat_offset`). P6.1: unified host position, conversions, REAPER
  tempo map; tested on tempo maps recorded from fixture REAPER projects.
- **Measured** (REAPER 7.86, `tools/reaper/record_tempo_maps.py`): a gradual tempo change is linear in time
  (90→150 BPM over 16 s reaches 5.97781 quarter notes at 3.7 s, as ∫ of a tempo linear in time gives); REAPER moves a
  time-signature marker to the next bar start (a 5/4 asked for at 14.0 s sits at 14.0625 s); bar positions count
  beats in the time signature's note value.
- **Decision** (`plugins/common`, part of `sideman-common`, no GUI types):
  - `TempoMap`: markers as REAPER reports them (time, tempo, optional time signature, gradual), segments with
    closed-form conversions (the inverse of a gradual segment in the form that stays exact as the slope approaches 0),
    bars counted from 1 with each time signature starting a bar, the first tempo continued before the project start,
    and `changesWithin` for the tempo-change flag. `TempoMap::constant` serves hosts without a tempo map.
  - `HostPosition`: the fields of `juce::AudioPlayHead::PositionInfo` that the host gives, made by a header-only
    `hostPositionFrom` so that the library needs no JUCE audio module.
  - `HostContext`: the processor publishes the position every block into a triple buffer (one writer, one reader,
    exchanged through one atomic: no lock, no allocation, also while rendering offline); the message thread reads the
    latest. Conversions and bars use REAPER's project tempo map when ReaperBridge sets it (P6.2), else the host's bar
    fields, else the current tempo and time signature from the project start. `sectionStart` gives a capture's
    metadata.
- **Tests (T1):** `fixtures/reaper/tempo_maps/` holds five projects (constant; a tempo step into 3/4; a gradual change;
  6/8, 7/8, 5/4 and 12/8; steps and gradual changes mixed) and REAPER's conversions on a grid (quarter notes ↔
  seconds, tempo, time signature, bar and beat). The tempo map reproduces all of them within 1 µs and 1e-6 quarter
  notes. Also: JUCE's PositionInfo, the bar sources, the refused maps, and 200 000 positions published while the
  reader reads (whole and in order; also under ThreadSanitizer).
- **Consequences:** ReaperBridge (P6.2) reads the project's markers with `CountTempoTimeSigMarkers` /
  `GetTempoTimeSigMarker` and passes them to `TempoMap::fromMarkers`. `record_tempo_maps.py` runs REAPER with a
  temporary resource folder, so the user's configuration is not touched.

## ADR-055: ReaperBridge

- **Date:** 2026-12-23 · **Status:** accepted for VST3; CLAP and AU need the owner · **Task:** P6.2
- **Context:** Plan P6.2 and Appendix B: REAPER's extension API through `IReaperHostApplication`
  (`VST3ClientExtensions::setIHostApplication`), functions resolved by name with soft failure, the plugin's track and
  project, message thread only, undo blocks, audio-accessor reading, the MIDI notes of the grabbed tracks within the
  section through the tempo map (for the key estimator), the project's media folder; T8 scripts for the bridge.
- **Decision:**
  - `sideman-reaper` (`plugins/reaper/ReaperBridge`), linked by the plugin and the T8 probe. It holds the host object as
    an opaque pointer and calls only virtual functions of the VST3 interfaces (`queryInterface` with REAPER's interface
    id, `getReaperApi`, `getReaperParent`), so the CLAP and standalone builds, which carry no VST3 code, link it too.
  - Every Appendix B function used so far is resolved by name at attach; features (project, grab, notes, tempo map,
    undo, place, place notes, transport) are on only when all their functions exist; every call checks that it runs
    in REAPER, on the message thread, with its functions and a project (`not_in_reaper`, `not_message_thread`,
    `reaper_function_missing`, `reaper_failed`).
  - Grab: the time selection, else the loop range, else the project from its start, at most the requested length;
    tracks mixed to stereo through audio accessors at the requested rate. Notes: unmuted notes of unmuted MIDI items,
    channel 10 left out as drums, positioned by `MIDI_GetProjTimeFromPPQPos` (the project's tempo map), cut to their
    item and to the section, in seconds from the section start. The tempo map comes from the markers (with the
    project's tempo and time signature before the first). Edits run inside `Undo_BeginBlock2` / `Undo_EndBlock2`.
  - The processor attaches the bridge in `setIHostApplication`; outside REAPER it stays detached.
- **Tests (T8):** `tools/reaper/run_acceptance.sh` (`acceptance.py`, standard library) starts REAPER with a temporary
  resource folder on an empty project file, builds a project from the fixture songs with Lua (a tempo change into 3/4,
  drums and bass audio, a MIDI item with eight notes, a drum note and a muted note, a muted guitar track, a 2–12 s
  time selection), loads the test-only VST3 probe (`plugins/tests/reaperprobe`, never shipped), and compares the
  probe's report with REAPER's own answers: all features, the tracks with muted and own, the section, 10 s of stereo
  audio at 48 kHz, the five notes in the section (within 1 µs), the tempo map, the media folder, one named undo block,
  and the refusal off the message thread. It passes on REAPER 7.86 (Linux) in about 2 s.
- **For the owner:** (1) CLAP: clap-juce-extensions `cacbc07` still does not expose the plugin's `clap_host`; submit
  the accessor upstream or fork the repository, then the pin names that commit and the CLAP route is added (until
  then the CLAP version in REAPER works like other hosts). (2) AU in REAPER on macOS: verify the API access and
  record the features (the T8 probe has a VST3 build only so far). (3) Run T8 on the owner's machine from Phase 7 on.
- **Owner decisions (2026-12-23):** (1) CLAP: fork clap-juce-extensions under the owner's GitHub account with the
  `clap_host` accessor, pin the submodule to the fork and open a pull request upstream; return to upstream once it is
  merged (publishing the fork and the pull request waits for the owner's go-ahead). (2) AU: an AU stage is added to
  `tools/reaper/run_acceptance.sh`, and the owner runs it once on a Mac with REAPER.
- **Fork (2026-12-23):** `vladimirpesic/clap-juce-extensions`, branch `clap-host-accessor`, commit `c1e6aa1` (upstream
  `86d8ada` plus `clap_juce_audio_processor_capabilities::getClapHost()`: initialised from `clapHostStatic` while
  `clap_create_plugin` constructs the processor, and set again where the wrapper attaches it). The submodule, its
  `.gitmodules` URL, `verify_pins.py`, the notices and plan §7 name the fork; the plugin builds, clap-validator finds
  no problems and the host-load tests pass. The pull request is `free-audio/clap-juce-extensions#208`; once it is
  merged, the pin returns to upstream.
- **CLAP route (2026-12-23):** `ReaperBridge::attachClapHost(extension, host)` takes REAPER's host extension
  `cockos.reaper_extension` (`reaper_plugin_info_t`, of which `GetFunc` is used; its layout from reaper-sdk
  `reaper_plugin.h` at `ec0c1dc`) and the plugin's `clap_host`; functions come from `GetFunc`, and the plugin's track
  and project from `clap_get_reaper_context(host, 1 | 3)`, itself found through `GetFunc`. The bridge reaches both
  routes through the same two lookups (a function by name, a parent by number). The processor (and the probe)
  attach in their constructor when they run as CLAP, where `getClapHost()` is already set. The probe is built as
  VST3 and CLAP, and T8 runs the bridge stage once per format (REAPER sees only that format's folder,
  `clap_path_linux-x86_64` for CLAP, and the probe is added as `VST3:` or `CLAP:`): both pass every check on
  REAPER 7.86 (Linux), and the probe confirms the format it runs as.

## ADR-056: Engine client hardening

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P6.3
- **Context:** Plan §8.3: plugins relaunch the engine on demand; a health failure during a job marks it *failed (engine
  stopped)*, relaunches once and offers *Retry*; jobs continue while the window is closed, the processor's worker
  polling and keeping results. P6.3: back-off, relaunch, protocol negotiation, typed results, polling that survives
  editor close.
- **Decision:**
  - `EngineClient` gains the job calls (submit, status with long-poll `wait_ms` and `since`, cancel, pause, resume)
    with a typed `JobStatus` (state, version, phase, step and total, ETA, partial result, result, error), and `get`/
    `post` for the synchronous routes. The long-poll's read timeout grows with its wait.
  - `JobTracker` (`sideman-common`) keeps an instance's jobs under its own ids. The worker's `poll` connects when
    needed, submits waiting jobs, long-polls the first running job and asks the others at once, and sends cancels. An
    unreachable engine fails every job it had with `engine_stopped`, then the engine is started again once
    (`EngineLauncher::connect`); a job the engine no longer knows (another plugin restarted it) fails the same way.
    `retry` submits an ended job anew under the same id. A failed connection waits 0.5 s, doubling up to 8 s, before
    the next attempt; a refused submission (invalid params, a path outside the folders) fails the job with the
    engine's error.
  - `SidemanCore` owns the tracker; its worker follows jobs whenever there are any, whether or not the editor is
    open, keeps the engine status up to date when the tracker connects, and announces job changes on the message
    thread.
  - Protocol negotiation stays as built in P0.5: one discovery file per protocol (`engine-p<N>.json`), and the
    launcher accepts an engine only when its health reports the plugin's protocol and the discovery file's process;
    plugins of another protocol start their own engine.
- **Tests:** T1 (back-off, status parsing, jobs waiting while the engine cannot be started with no retry inside the
  back-off, cancel before submission, retry and forget). T2 against the real engine: a three-minute take is fitted to
  a new tempo, the engine is killed while the job runs, the job fails with `engine_stopped`, the tracker starts a new
  engine (another process) once, and the retried job succeeds.

## ADR-057: Take store and state codec

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P6.4
- **Context:** Plan P6.4 and §8.9: take metadata (UUID, file, SHA-256, start, length, instrument, caption used, seed,
  quality, BPM at generation), kept takes (moved from the cache to `<app data>/takes/<project-uuid>/` with their notes
  on project save), the exports folder (never cleaned up), *Embed takes in project* (FLAC in the state, warning above
  50 MB), a versioned state with migrations (version 2 in P8.7) and recovery from corrupt state.
- **Decision:**
  - SHA-256 moves from the engine to `sideman-common` (`common/Sha256`), one implementation for both.
  - `TakeStore` (`sideman-common`): takes with their metadata (plus time signature and key) and the hash of their
    file; `keepTakes` moves every take still in the cache into the project's kept-takes folder with its
    `.notes.json` (copying across volumes); `exportTake` copies into the exports folder under a safe, free name;
    `fileState` reports a take present, missing (a project opened elsewhere) or changed (hash differs).
  - `StateCodec` (`sideman-common`): the session part of the plugin state as JSON, `state_version` 1: the project id,
    the song's metadata as written, the takes, the active take, the embedding switch and the embedded takes. Decoding
    migrates step by step through a table (empty until P8.7); a newer version is `state_too_new`, and the processor
    then keeps its current state; an unreadable session is `state_corrupt`, the processor keeps a copy in
    `<app data>/recovered-states/` and goes on with what `recover` saved (the project id and every complete take).
  - The processor stores the session as a property of its state tree, guarded by a mutex (hosts may save from any
    thread but the audio thread); a state without a session (earlier builds) starts a new project.
  - Embedding (`plugins/sideman/TakeEmbedding`, with `juce_audio_formats` added to the plugin): 24-bit FLAC in
    base64, restored as 32-bit float WAV; the 50 MB warning threshold is shared with Settings (P7.7).
  - Moving takes at project save and restoring embedded takes are wired with the takes UI (P7.6, P7.8).
- **Tests (T1):** takes added, hashed, kept with their notes, exported twice under free names, found changed and
  missing; the session round-trips, a newer version and a missing version are refused, an unreadable session gives
  back its one complete take of two and is kept as text; an embedded take is shorter than its WAV and comes back with
  the same format and length, every sample within one 24-bit step.

## ADR-058: UI kit — motion and theme

- **Date:** 2026-12-23 · **Status:** accepted (the rest of the UI kit follows in P6.5) · **Task:** P6.5
- **Context:** UX_SPEC §12 fixes every transition's duration, easing and reduced form; plan P6.5 asks for `Motion.h`
  (token durations, reduce motion), OS reduce-motion detection on all three OSes, and animation clock-stepping in
  tests.
- **Decision** (`plugins/sideman/ui/Motion`):
  - `motionFor(transition, reduced)` returns each transition of §12 (hover and press, chip morph, tooltip, popover,
    balance dot, state change, toast, panel enter and move, list reveal, card lift, drag release) with duration,
    easing, fade, start scale, slide, stagger, spring and lift, all from the tokens; the reduced forms are those of
    §12 (instant, an 80 ms fade, no stagger, elevation only).
  - `ease` implements easeOutCubic and easeInOutCubic; `TransitionClock` gives a transition's eased progress on a
    millisecond clock that the editor's vertical blank drives and tests step; `Spring` is the critically damped spring
    of drag release in closed form (ω = 2π / response).
  - *Reduce motion & effects* (Match system, On, Off) resolves against `systemPrefersReducedMotion()`: macOS
    Accessibility (`accessibilityDisplayShouldReduceMotion`), Windows client-area animations
    (`SPI_GETCLIENTAREAANIMATION`), Linux KDE (`AnimationDurationFactor=0`) or GNOME
    (`enable-animations`); false when the system does not say.
- **Tests (T1):** every transition's values and reduced form, the 400 ms and 80 ms ceilings, the easing curves,
  clock-stepped progress, the spring settling without overshoot from rest and when thrown, the setting's resolution.
- **Theme** (`plugins/sideman/ui/Theme`): the design's font and icons are embedded as `SidemanAssets`
  (`juce_add_binary_data`: Inter variable and every SVG of `design/icons`); `paletteOf` turns a token theme into JUCE
  colours and `themeFor` resolves Dark, Light and Match system; `Typography`, held through
  `juce::SharedResourcePointer` by what draws text (so its typefaces are released before JUCE shuts down), gives each
  text style Inter at its size, weight and optical size through instances of the variable font made once per pair
  (`Typeface::cloneWithVariableSettings`), with tracking and tabular figures; `icon` draws an embedded icon in a tint
  (the icons draw in `currentColor`). Tests: the palettes, the theme choice, Inter with each style's axes (bold text
  measures wider), every icon of the tokens embedded and drawn in its tint.
- **Look:** `SidemanLookAndFeel` carries the palette, the typography and *Reduce motion & effects*; the editor sets it
  and every Sideman component reads it through `lookOf` (each component keeps a shared fallback, so no look or
  typeface outlives the UI).
- **Balance dots** (`ui/BalanceDots`, UX_SPEC §4, §7.1): four labelled dots, empty (outline) or lit (accent fill in
  200 ms on the transition clock, at once with reduced motion; emptying is immediate); an empty dot with its label is
  one target that asks for its dimension's menu; the tooltip is the catalogue text with "Covered: … Could add: …" when
  some but not all are lit; the accessible description and the announcement (at most every 2 s) say what is covered.
  Tests (T1, without a display): the fill on a stepped clock and with reduced motion, the tooltip and accessible text,
  the targets, and the accent drawn at a lit dot's centre.
- **Buttons** (`ui/Buttons`, UX_SPEC §4): primary (accent fill; busy shows a spinner, still with reduced motion, and
  disables the button), secondary (surface 2, hairline), text (accent label, underline on hover) and icon (28 × 28,
  16 px icon, toggled, tooltip and accessible name from its label); hover in 120 ms on the transition clock (at once
  with reduced motion), a 2 px accent focus ring outside the shape, 40 % opacity when disabled. Tests (T1): hover on a
  stepped clock and with reduced motion, busy, the icon button's target, tooltip and name, sizes from the label.
- **Check line** (`ui/CheckLine`, UX_SPEC §4, §7.4): the first two hints of the check share one reserved line (the
  editor and *Generate* never move), each a row with its icon (amber warning, neutral tip), its text truncated with
  the full text as tooltip, up to two fix buttons (text buttons with the catalogue tooltip) and × ("Dismiss this tip");
  the buttons report the hint and the fix; new hints cross-fade in (200 ms, an 80 ms fade with reduced motion), an
  unchanged set does not; new warnings are announced once ("Tip about your description: …"). Applying fixes and
  remembering dismissals belong to the editor (P7.4). Tests (T1, with JUCE's message manager, without a display): the
  rows and their parts, the reports, the fade.
- **Description chip** (`ui/DescriptionChip`, UX_SPEC §4, §6.7): a pill with its phrase and ×, on (surface 2) or off
  (outline, dimmed, struck through) with a 120 ms morph (at once with reduced motion) and the accent outline while its
  menu is open; click or Space/Enter toggles, × or Delete removes, right-click or Shift+F10 asks for alternatives; the
  tooltip is "Remove “…”" over × and the catalogue text elsewhere; screen readers see a toggle button. Tests (T1): the
  morph, the keys, the × target and the tooltips.
- **Segmented control** (`ui/SegmentedControl`, UX_SPEC §4): two or three segments (26 px, or 22 px for the *More
  options* choices) in a surface-2 track with a hairline; the selection pill (24 % accent over surface 2, as in the
  prototype) slides to the chosen segment in 200 ms (state change, easeInOutCubic) and, with reduced motion, fades in
  there in 80 ms; labels in caption strong brighten on hover in 120 ms; click, Left/Right and Home/End choose; a
  disabled control is drawn at 40 % and ignores input. Each segment is a child component: a radio button for screen
  readers (checked when chosen, pressing chooses), with its own tooltip or the control's. Tests (T1): the slide and
  the reduced fade on a stepped clock, clicks and keys with their reports, quiet and outside selections, disabled
  input, the hover, tooltips and accessible descriptions, every label fitting.
- **Toggle** (`ui/Toggle`, UX_SPEC §4, the prototype's switch): the label at the left, a 34 × 20 track at the right
  with a 16 px thumb; off: surface 2 with a hairline and the thumb in secondary text; on: the accent fill and the
  thumb in the on-accent colour; the thumb slides in 120 ms (at once with reduced motion); click, Space or Enter
  switches it. Tests (T1): the slide, the input and reports, disabled input, the accent fill drawn when on, the label
  and switch fitting.
- **Progress ring** (`ui/ProgressRing`, UX_SPEC §4, §12): 40 px (3 px stroke) or 16 px (2 px) with a track of 12 %
  primary text and an accent arc from 12 o'clock with round caps; determinate, the arc eases to each new fraction in
  200 ms (easeInOutCubic, as in the prototype) with the percentage inside large rings (caption strong at 10 px with
  tabular figures, the prototype's size); indeterminate, a 30 % arc turns once per 1.2 s (the shimmer period); done,
  the full ring with a tick; cancelled, the arc keeps the last progress in secondary text. With reduced motion the
  fill jumps and the arc stands still (§12: "static ring with percentage"). Esc while it has focus asks to cancel
  (D19); screen readers see a read-only progress bar. Tests (T1): the eased fill and the jump, the percentage, the
  sweep, done and cancelled, Esc, the arc drawn in the accent.
- **Phase list** (`ui/PhaseList`, UX_SPEC §4, §9.2): three 16 px lines (the phase before the current one, the current
  one and what follows); finished phases ticked in the success colour, the current one in caption strong with its
  ellipsis counting up every 300 ms (a quarter of the shimmer period; it stands still with reduced motion),
  upcoming ones bulleted in secondary text; the current phase is the accessible title and each new one is announced
  (at most every 2 s, §9.5). The §9.2 phase copy is in `Strings.h`. Tests (T1): the window of lines, the states, the
  ellipsis on a stepped clock and with reduced motion, the title.
- **Slider** (`ui/ValueSlider`, UX_SPEC §4; the prototype uses the browser's range input in the accent colour): a
  4 px track (surface 2, hairline) filled in the accent fill up to a 14 px accent thumb, with the value read out at
  the right in numeric text through the caller's formatter ("−3.5 dB", "12 GB"); clicking or dragging on the track
  sets it in steps (fine steps with Shift), arrow keys step, Shift+arrow steps finer, Home and End go to the ends;
  a 24 px accent halo shows hover (120 ms, at once with reduced motion) and grows while dragging; the focus ring
  circles the thumb; screen readers see a slider that reads its value as the readout. JUCE's own slider ignores keys
  with modifiers, so it could not step finer with Shift. Tests (T1): clamping and rounding, the keys, clicks and
  drags with and without Shift, disabled input, the halo, the readout width.
- **Instrument tiles** (`ui/InstrumentTiles`, UX_SPEC §4, §6.6, §11): one row of tiles sharing its width (at least
  76 px each, 4 px apart), each a 20 px icon and the short label of the UX_SPEC instrument table in caption strong,
  centred together and allowed into the tile's padding before the label is truncated (as the prototype's content
  overflows its padding), on a 32 px surface-2 tile with a hairline (28 px in short windows); the selected tile has
  the accent fill and on-accent content; hover brightens a tile (8 % primary text, 120 ms). Click selects; arrow
  keys, Home and End move the focus (drawn as the ring around the focused tile) and Enter or Space selects, as in the
  prototype; the row is the radio group "Instrument" and each tile a radio button with the catalogue tooltip
  (`tip.describe.instrument`). Below the row's ideal width the editor scrolls it with fading edges (P7.4). Tests
  (T1): selection and its reports, the keys, the widths and heights, the hover, tooltips and names.
- **Suggestion card** (`ui/SuggestionCard`, UX_SPEC §4, §6.6): the title in body strong over its description in
  secondary caption text (2 px apart, each one line with an ellipsis) on a 48 px surface-2 card with a hairline, radius
  medium and 12 px padding; in short windows 32 px with the two side by side and the title at most half the width
  (§3.4). Hover brightens it (8 % primary text, 120 ms); the card whose description is in the editor has a 1.5 px
  accent outline inside its edge; a different suggestion cross-fades in over 200 ms (80 ms with reduced motion), the
  first one appears at once; while suggestions load it is a skeleton. Click, Space or Enter loads it; screen readers
  see a list item with the catalogue tooltip (`tip.describe.suggestion`). Tests (T1): the cross-fade, loading, the
  two layouts, the hover and tooltip.
- **Skeletons** (`ui/Skeleton`): the shimmer of song chips and suggestion cards (surface 2 with a 10 % primary-text
  highlight crossing it every 1.2 s, still with reduced motion) is shared.
- **Song chip** (`ui/SongChip`, UX_SPEC §4, §6.5): an optional 14 px icon in secondary text, the value in caption
  size with the numeric weight and tabular figures, and an amber warning icon when the value needs a warning, on a
  26 px surface-2 pill with a hairline (8 px padding, 6 px gaps, at most 260 px, the value truncated), as in the
  prototype; while Sideman listens it is a 72 px (132 px for the style) skeleton with a highlight of 10 % primary text
  crossing it every 1.2 s (a still surface 2 with reduced motion). Only the key and style chips are interactive: they
  brighten on hover (8 % primary text, 120 ms), open on click, Space or Enter, and are buttons for screen readers; the
  others are focusable static text so keyboard users can read their tooltips. Tests (T1): the widths and the
  maximum, the skeletons and the shimmer, opening, the hover.
- **Banner** (`ui/Banner`, UX_SPEC §3.3, §4): the level's icon (error in the danger colour, warning in the warning
  colour), the copy in caption text wrapping over as many lines as it needs, up to two small secondary fix buttons and
  a small × ("Close", `tip.panel.close`), with the prototype's padding (6 px, 12 px before the icon) on an opaque
  surface 1 with a border of the level's colour half over the hairline and the level-2 shadow (`juce::DropShadower`,
  made for the theme once the banner has a parent); it fades in over 200 ms (80 ms with reduced motion) when it
  appears and screen readers hear its copy (a11y.error). Placing it in its region's reserved space belongs to the
  editor (P7). Tests (T1): the fixes and × with their reports, the wrapping and height, the order of the parts, the
  fade.
- **Adaptive quality** (`ui/AdaptiveQuality`, plan §5.2, UX_SPEC §12): the editor reports each frame's drawing time;
  after 30 frames in a row over 12 ms the monitor reduces the effects once, and only reopening the window restores
  them. The look's `reducedEffects()` is true with *Reduce motion & effects* or when the monitor degraded the effects
  (`setEffectsDegraded`); raised surfaces then use the level-1 shadow (`raisedShadow()`, used by the banner), and
  glass becomes opaque surface 1 once the glass panel exists. Measuring the frames belongs to the editor (P7). Tests
  (T1): the run of slow frames, the reset, the look's reduced effects and shadow.
- **Accessibility:** controls that are on or off (toggle, description chip, segment) use
  `CheckableAccessibilityHandler` (`ui/Accessible.h`), so screen readers hear whether they are checked; the tooltips
  of the segmented control and the toggle are also their accessible descriptions. JUCE creates accessibility handlers
  only for components on a window, so T1 tests the handler itself and T7 (under Xvfb) checks the accessibility tree.
- **Sizes:** buttons, chips and balance dots report the width their content needs (`idealWidth`); a button's includes
  the focus ring's inset, so a text button's label is never cut off at its own width. Buttons are as tall as in the
  prototype (`idealHeight`): primary and secondary 32 px, or 28 px small (caption strong, 12 px padding, as in
  banners), text 24 px, each with the focus ring's 2 px margin outside; an icon button's hover square fills its
  28 px target and its focus ring is drawn inside it.
- **Gallery** (`plugins/gallery`, target `sideman-gallery`, a development tool that is never installed or shipped):
  every finished component in its states, the dark and the light theme side by side, with the *Reduce motion &
  effects* switch; `--render DIR` writes both themes at 100 % and 200 % (`gallery-dark.png`, `gallery-dark@2x.png`,
  …) once the entry transitions have run. It opens a window for that, because the components advance their
  transitions on the display's refresh; CI renders under Xvfb, as T7 does. The owner approves the gallery and its
  renders become the T7 baselines (plan P6.5).
- **Tests:** the UI tests run in one JUCE GUI session (`plugins/tests/support/GuiTestSession.cpp`, a Catch2 listener),
  as in the plugin: components repaint on a real message thread, and JUCE's shared GUI objects are released before the
  program ends, so no JUCE leak or singleton assertion fires, with or without a display.
- **CI:** clang-tidy needs the generated `SidemanAssets.h`, so its jobs build that target after configuring. Since
  2026-12-26 clang-tidy runs in two jobs of half the sources each (alternate files of the sorted list): the whole
  tree in one job had come close to the runner's 75 minutes. Every file is still checked.
- **Owner decision (2026-12-23):** the owner reviews the gallery of the finished components now against the prototype
  and sends notes; after the fixes, their T7 baselines are made, and later components follow the same way.

## ADR-059: Sanitizer findings outside Sideman's code

- **Date:** 2026-12-23 · **Status:** accepted · **Tasks:** P6.4, P6.5
- **Context:** The asan preset (AddressSanitizer, LeakSanitizer, UndefinedBehaviorSanitizer, every report fatal) found
  two reports in third-party code once take embedding (FLAC) and the UI kit's fonts were tested:
  - JUCE 9.0.7 passes its FLAC callbacks (for example `juce::FlacWriter::encodeTellCallback`) to the libFLAC copy it
    bundles with parameter types of its own namespace, so libFLAC's encoder calls them through pointers of another
    function type (`-fsanitize=function`); the layouts are the same.
  - fontconfig loads its configuration once per process (`FcInitLoadConfigAndFonts`, reached from JUCE's FreeType font
    list) and keeps it; JUCE never calls `FcFini`, so LeakSanitizer reports it at exit.
  With `-fno-sanitize-recover=all`, UndefinedBehaviorSanitizer does not consult suppressions for function-type
  reports (measured: even `function:*` did not apply).
- **Decision:** as with ThreadSanitizer (`tools/ci/tsan_suppressions.txt`), each exclusion names a report outside
  Sideman's code and the reason:
  - `tools/ci/lsan_suppressions.txt` (`leak:FcInitLoadConfigAndFonts`), loaded by the asan test preset through
    `LSAN_OPTIONS`;
  - `sideman_juce_flac_without_function_check()` (`cmake/Instrumentation.cmake`) compiles JUCE's audio-formats module
    (one source file, holding that libFLAC) without the function-type check, only in sanitizer builds, in the
    directories whose targets link it (the plugin and the plugin-side tests). Every other check stays on for it, and
    every check stays on for all other code.
- **Consequences:** a JUCE update that fixes its FLAC callback types removes the CMake exclusion; never add entries for
  Sideman's own code.

## ADR-060: Generation settings study

- **Date:** 2026-12-23 · **Status:** in progress (the runner and the measurements follow) · **Task:** P5.6
- **Context:** Plan §6.11 measures, through the real engine, the settings that §6.7 leaves open (`guidance_scale`,
  `lm_temperature`, `use_cot_caption`, the ", instrumental" suffix, `lm_negative_prompt`, the key policies, phrasing
  and length, the metre mapping) and which user options ship; the plan notes that the study-only request settings come
  with the study run. The owner decided (2026-12-23) that it runs on the owner's machine over two nights and that the
  owner rates a sampled 120 takes in a blind A/B page while the measurements cover all takes.
- **Engine support:**
  - `sideman-engine --study` accepts a `study` object in `audio.generate` (schema `audio-generate.json`):
    `guidance_scale` (1–15, the performer's guidance; default 1), `lm_temperature` and `lm_negative_prompt` (the
    arranger, without a song), `use_cot_caption` (the arranger may rewrite the description, without a song),
    `instrumental_suffix` (false leaves out the appended ", instrumental") and `dominance_steps` (8–64). An engine
    started without `--study` (as the plugin always starts it) refuses the object when the job is submitted (400
    `invalid_params`), so none of these settings can reach users' generations.
  - With `dominance_steps`, each take is passed through the base performer's `extract` task for its instrument, and
    its dominance is the share of the take's energy that the picked-out part accounts for (plan §6.6), reported with
    the phase `measuring`. The extract pass decodes the part at its own level (the first smoke run gave raw energy
    ratios of 1 or more for most takes), so the share is measured independently of levels (`audio/Dominance`): both
    signals' energies in 4096-sample frames and 32 log-spaced bands from 40 Hz to 16 kHz are scaled to sum to 1, and
    the share is their overlap Σ min(p, q) (1 for the same spread of energy, the part's share of a mixture, near 0
    for a part where the take has no energy).
  - The result carries a `study` object (schema `audio-generate-result.json`): the settings used, the captions the
    arranger used for each take (its rewrite when `use_cot_caption`), and each take's dominance (null without
    `dominance_steps`).
  - The arranger request gained `negativePrompt` and `useCotCaption`, and `AceAdapter::arrange` returns the captions
    beside the audio codes.
- **Runner** (`tools/prompts/evaluate.py --study settings plan|run|status`, standard library;
  `tools/prompts/studies/settings.json`):
  - 10 fixture songs in 4/4 from 76 to 160 BPM, two of them swung (blues_01, funk_01, funk_02, pop_01, rock_01,
    electronic_01, hiphop_01, indie_01, jazz_01, latin_01) × bass, drums, keys and guitar; each part is played over
    the song without the part's own stem (its other stems mixed, as the plugin captures a song), with the song's
    tempo, metre and labelled key; the conditions without a song run on 5 of the songs to fit the time budget.
  - The baseline description of a song and part is the shipped template for the song's family with its default chips
    (4 or 5 phrases), filled up to 6 with neutral phrases that no rule reads as an opposite ("even dynamics",
    "studio recording", …); the 3-phrase version keeps one phrase each of sound, playing and style, the 12-phrase
    version adds more neutral phrases. All lego conditions of a song and part share a seed, so two takes differ only
    in the setting; without a song two consecutive seeds are made.
  - Conditions, each one change from the baseline (priority in brackets): guidance 3, 5 and 7 (1); a key a semitone
    or a fifth above the song's and no key, pitched parts only (1); no ", instrumental" (1); 3 and 12 phrases (2); a
    negation and its positive phrasing (2); a shape phrase (2); the baseline's seed in Draft and in Best (3); without
    a song, the arranger's temperature 0.7, 0.85 and 1.0 (4), its negative prompt naming other parts, and no key with
    and without the description rewrite (5). 690 runs, 770 takes; dominance is measured for the baseline, guidance,
    suffix and length conditions.
  - The engine is started with `--study` in storage folders below the study's folder (its cache holds the songs and
    their analyses, which the lego runs reuse), with the developer's model files. Runs go in priority order;
    finished runs are appended to `runs.jsonl` (request, result, time, and the description check's verdict) and their
    takes copied to `takes/`, so a stopped study (`--until`, `--max-runs`, an interrupt, a failure) continues where it
    stopped; an engine that stops is started again and the run retried once.
  - Measured on the owner's machine (CPU): a 14 s take at Good quality takes about 96 s, the dominance pass adds
    about 55 s, guidance above 1 doubles the performer's time (about 230 s with dominance), and a run without a song
    makes its two takes in about 300 s. The whole study takes about 32 hours: priority 1 about 14 h, priority 2 about
    7 h, priority 3 about 2.5 h, without a song (priorities 4 and 5) about 8.5 h.
- **Tests:** T1 (the study object accepted only with study mode, its values and the schema's bounds, the suffix left
  out; the energy share of a part at any level, in a mixture and elsewhere; the runner's runs, descriptions, keys,
  seeds, songs without the part, deadline and records), T2 (the plugin's engine refuses the study object when
  submitted), T3 (an engine started with `--study` applies guidance 3 and no suffix to a drum part over a song and
  measures its dominance in 0–1).

## ADR-061: acestep.cpp's float reader on Apple

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P3.2 (found by CI on macos-26)
- **Context:** acestep.cpp `dea01b4` reads floats in `src/pipeline-synth-ops.cpp` with `std::from_chars` when libc++
  is version 20 or later, and with its own locale-independent parser otherwise. Xcode 26 ships libc++ 20, whose
  floating-point `from_chars` lives in the system library and is marked available from macOS 26; Sideman's deployment
  target is macOS 11 (`CMAKE_OSX_DEPLOYMENT_TARGET`), so the file does not compile (and the call would not exist on
  older systems). The file entered the macOS build with the engine's model code (P3.2).
- **Decision:** on Apple, `acestep-core` compiles a copy of the file made at configure time from the pinned one
  (`sideman_acestep_portable_float_parser`, `cmake/Dependencies.cmake`) in which the guard reads
  `#if defined(_LIBCPP_VERSION)`, so acestep.cpp's own parser is used with every libc++. The submodule stays
  untouched; configuring fails when a new pin no longer contains the guard or the source, so the patch is reviewed
  with every update. Other platforms compile the pinned file as it is.
- **Consequences:** when acestep.cpp checks availability instead of the library version (a change that could be
  offered upstream, with the owner's approval), the patch goes away.

## ADR-062: The notation library's writers and quantiser settings

- **Date:** 2026-12-23 · **Status:** accepted (owner, 2026-12-25, on the MuseScore Studio evidence below) · **Tasks:**
  P8.4, P8.5
- **Context:** plan §8.10.2 names `juce::MidiFile` and `juce::XmlElement` for the writers, and §8.10.5 leaves the
  triplet penalty to P8.4 and asks to verify how the octave clefs of bass and guitar render.
- **Decision:**
  - The MIDI and MusicXML writers write their bytes and text themselves: both formats are small, the output is then
    byte-for-byte deterministic (no locale, no clock, no JUCE audio or XML module in `sideman-notation`), and the tests
    still re-read every MIDI file with `juce::MidiFile`. `tools/ci/validate_musicxml.py` and `check_smf.py` (standard
    library) check every file the tests write (`<build>/test-output/notation`, ctest `notation.files`,
    `notation.midi_files`).
  - Triplets are chosen for a beat only when they fit its onsets better than straight 16ths by more than 0.5 divisions
    (1/24 of a quarter note) per onset; swing is written when at least 70 % of at least four off-beat 8ths sit at the
    triplet position. Both are first values, to be tuned on generated takes with the transcriber (P8.3).
  - Bass and guitar use the octave clefs (`clef-octave-change` −1) with pitches written as they sound; voices are
    numbered 1–2 on the upper staff and 5–6 on the lower; a triplet group of one written value carries a bracket that
    starts and stops on it.
- **Consequences:** if MuseScore Studio shows the octave clefs an octave off, the writer adds a `<transpose>` or writes
  the octave the clef expects; the owner's check decides (P8.8).
- **Update (2026-12-24):** MuseScore Studio 4.7.8 opens all ten test scores (`tools/ci/musescore_smoke.sh`, nightly).
  A bass score shows the bass clef with the 8 below and each note an octave above its sounding pitch, as intended. The
  owner's own check stays open.

## ADR-063: The transcriber's reference, weights and port

- **Date:** 2026-12-23 · **Status:** accepted · **Tasks:** P8.1, P8.2
- **Context:** plan §8.10.3 ports Basic Pitch to C++; P8.1 pins the commit, checks every constant and default and
  commits the weights and reference data with the producing run linked; P8.2 sets parity tolerances to confirm or
  tighten after the first measurement.
- **Decision:**
  - Pinned: basic-pitch v0.4.0, commit `9991303bba609a3b93089d13ec80d1d495083596`, `nmp.onnx` with SHA-256
    `2c3c1d144bfa61ad236e92e169c13535c880469a12a047d4e73451f2c059a0ec`. `transcribe-reference.yml` run
    [51423445144](https://github.com/vladimirpesic/sideman/actions/runs/51423445144) (commit 9650805) produced
    `engine/transcribe/basic_pitch.weights` (SHA-256 `ca2d1bd3…5c1e`, checked when the build is configured, embedded
    with `juce_add_binary_data`) and `engine/tests/data/basic_pitch/`: the note events of the 63 pitched fixture stems
    and the stage vectors of 8 (one per pitched instrument, then the next in song order). Basic Pitch's licence and
    NOTICE sit beside the weights and in the third-party notices.
  - Checked against that commit: 22 050 Hz; hop 256; windows of 43 844 samples every 36 164; 3 840 leading zeros;
    15 frames dropped per side; 86 frames per second (`22050 // 256`), the length trimmed to ⌊samples · (86 / 22 050)⌋
    in double precision; a CQT from 27.5 Hz with 36 bins per octave over 9 octaves (256-tap kernels on the
    reflect-padded signal, halved by a 256-tap filter per octave, the lowest 309 bins kept and scaled); a log floor
    of 1e-10; harmonics 0.5–7; note creation 0.5 / 0.3 / 127.70 ms (11 frames) / energy tolerance 11 / inferred onsets
    / melodia trick / bends within 25 bins; velocity round(127 × amplitude).
  - Where the plan's wording differs from the graph, the port follows the graph. The onset branch takes the note map
    after its sigmoid (basic-pitch's `x_notes_pre` means before flattening). The export already folds the batch norms
    into the convolutions; only the front end's scale and offset remain. The CQT is a direct convolution, so no FFT
    is used.
  - Parity is checked stage by stage, each stage fed the reference's previous one: the transform from the window's
    samples (octave signals, complex bins, magnitude); the normalised log from the reference magnitude; the batch norm
    from the reference log; the stack from the reference batch norm; the maps from both the samples and the reference
    stack; and a whole stem's joined maps from its samples. Chained, the log stage cannot meet 1e-4: near the 1e-10
    floor the reference's own float32 rounding of the magnitude (about 1.8e-6) moves its normalised log by up to
    2.9e-3 against float64. Worst cases measured: 1.9e-6 for the front-end stages (tolerance tightened to 2e-5);
    4.0e-4 for the maps (onset, woodwinds; 1e-3 confirmed); 9.0e-5 for the joined maps.
  - Speed: direct convolutions, four taps summed per pass into fixed-width rows, vectorise at `-O2` on every
    compiler. One window takes about 52 ms on one core of an i7-8700, about 30× real time against a budget of 10×.
- **Consequences:** a new Basic Pitch pin re-runs the workflow and this check. Note-event parity and the instrument
  profiles follow in P8.3.

## ADR-064: Note events, instrument profiles and the audio.transcribe job

- **Date:** 2026-12-23 · **Status:** accepted (instrument ratings follow in P8.8) · **Tasks:** P8.3, P8.6
- **Context:** plan §8.10.4 asks for instrument profiles tuned on the fixtures, with the values and per-instrument F1
  recorded; P8.6 adds `audio.transcribe` (Appendix D).
- **Decision:**
  - Parity: on the stem whose audio the reference keeps (blues_01 bass), all 155 reference note events are found with
    the same pitch and onset and end within one frame, and no others.
  - Profiles (`engine/transcribe/instrument_profiles.json`, embedded): the plan's pitch ranges and single-line flag
    (bass). Onset and frame thresholds were searched over 0.40–0.60 × 0.20–0.40 in steps of 0.05 on the 63 pitched
    fixture stems, through the shipped pipeline (r8brain resampling, profile, single-line cleanup), scored with the
    note-level metric (pitch exact, onset ±50 ms). The values taken lie at most one step from basic-pitch's
    0.5 / 0.3, with every stem at least the reference's F1 − 0.01 (T3a). Larger gains at the grid's edge were not
    taken: three stems are too few to tune brass and woodwinds further.

    | Instrument (stems) | Onset / frame | Mean F1 (defaults) |
    | --- | --- | --- |
    | bass (21) | 0.55 / 0.35 | 0.758 (0.728) |
    | guitar (13) | 0.50 / 0.30 | 0.707 (0.707) |
    | keyboard (12) | 0.55 / 0.30 | 0.801 (0.792) |
    | strings (6) | 0.55 / 0.25 | 0.250 (0.206) |
    | synth (5) | 0.55 / 0.25 | 0.341 (0.322) |
    | brass (3) | 0.55 / 0.35 | 0.885 (0.860) |
    | woodwinds (3) | 0.55 / 0.35 | 0.855 (0.792) |

  - With basic-pitch's defaults, one stem (ambient_02 brass) scores 0.015 below the reference. The reason is r8brain
    instead of librosa's resampler (plan §8.10.3); the tuned brass profile scores above the reference.
  - The General MIDI program comes from the prompt vocabulary: a caption keyword, else its `gm_defaults`. Those
    defaults (synth 89, woodwinds 66) win over the plan's table (81, 73), so there is one source. The profiles file
    names the part for each program.
  - Single-line takes keep one bend per note: the median of its bends, in cents. Without a key in the request, the key
    comes from the notes (as the estimator reads MIDI notes, confidence ≥ 0.3); otherwise none is written.
  - `audio.transcribe` takes the Appendix D params except `take_number`, which only the plugin's MIDI and MusicXML
    writers use. It writes `<take>.notes.json` beside the take and transcribes on half the cores.
- **Consequences:** strings and synth score low on the fixtures: long sustained and pad notes are where the model is
  weakest. The owner's ratings in P8.8 decide whether they ship with notes. New fixtures or a resampler change re-run
  `ctest -L accuracy`.

## ADR-065: Notes in the plugin

- **Date:** 2026-12-23 · **Status:** accepted · **Task:** P8.7
- **Context:** plan P8.7 brings a take's notes into the window: the ♪ chip, its preview and MIDI drag, the notes
  exports, Settings → Notes, automatic notes after generating and fitting, *Place notes on new track* and state
  version 2.
- **Decision:**
  - State version 2 adds one field per take, `notes`: "" (not written out), "ready" or "failed". The notes file is
    always the take's file with `.notes.json`. The take store already moves it when it keeps takes, so the state does
    not record its path. The step from version 1 adds `"notes": ""` to every take. It is tested on a state written
    by the version-1 encoder (`plugins/tests/data/state-v1.json`).
  - New and fitted pitched takes are written out when *Write out notes automatically* is on. A project that opens
    with takes lacking notes (a version-1 project, or a notes file gone missing) has them written out. A take left
    without notes shows the hollow chip, which writes them out when clicked.
  - MIDI and score files are written when needed (drag, export, placement), from the notes JSON with the current
    *MIDI timing* and *Include pitch bends*. *Place notes on new track* inserts the played notes with REAPER's MIDI
    functions at their project times, so the item follows REAPER's tempo map.
  - The notes settings are user preferences (`preferences.json`), like the other Takes settings.
- **Consequences:** a version-1 project saved again is version 2, and older Sideman versions refuse it
  (`state_too_new`) instead of dropping its notes. *Place notes* passes the T8 REAPER check for VST3 and CLAP;
  the T7 renders of the chip states remain.

## ADR-066: Fuzz targets and the nightly workflow

- **Date:** 2026-12-23 · **Status:** accepted · **Tasks:** P10.3, P8.3
- **Context:** plan §10.2 T10 fuzzes the GGUF header parser, the WAV reader, the HTTP JSON parsing, the state codec and
  the notes JSON codec nightly, ten minutes each; T3a runs nightly. There was no nightly workflow yet.
- **Decision:**
  - `fuzz/` holds the libFuzzer targets, built by the fuzz preset only: the state codec (a decoded state must encode
    and read back the same), the notes codec (a valid document is written again and as MIDI and MusicXML), the WAV
    reader (a readable file has whole frames), request bodies against every embedded schema, and the transcriber's
    weights reader. Seeds are in `fuzz/corpus/`. Fuzzers link the static sanitizer runtime: the instrumentation's
    shared runtime, needed by the plugin, cannot come first in an executable's library list.
  - Sideman has no GGUF parser of its own. ggml reads model files only after their SHA-256 has matched the manifest
    (plan §8.9), so untrusted GGUF never reaches a parser; fuzzing ggml's reader is left to ggml.
  - `nightly.yml` (02:17 UTC and by hand) runs the transcription accuracy test (T3a) and each fuzz target for ten
    minutes, uploading crash inputs on failure. T2 on all OSes, T3 with cached models, T6 and the MuseScore smoke test
    join it with their tasks.
- **Consequences:** a crash found at night fails the workflow with its input attached; the fix adds that input to the
  target's seeds.

## ADR-067: Deleting a sound engine component

- **Date:** 2026-12-23 · **Status:** accepted (owner, 2026-12-25: the message as written, now `err.deleteWhileWriting` in
  UX_SPEC §9.4) · **Task:** P7.7
- **Context:** UX_SPEC §6.13 offers *Delete* for a ready component with a confirmation and the toast "{component}
  deleted: {size} freed." Model files can be shared between sets, and loaded models hold their files.
- **Decision:** `POST /v1/models/delete {set}` is refused while any job is queued or running (409 `jobs_running`).
  Otherwise it unloads the models, then deletes the set's files and partial downloads, keeping any file another ready
  set uses, and returns `freed_bytes`. The plugin confirms first, then shows the toast. While a part is being written
  it says "Sideman can delete {component} once it has finished writing the part. Try again then." That message is not
  in UX_SPEC; the owner checks it.
- **Consequences:** deleting never breaks another component; the next take that needs the set downloads it again.

## ADR-068: Chips from the description check; Grab's tracks with the song

- **Date:** 2026-12-24 · **Status:** accepted · **Tasks:** P7.4, P7.2
- **Context:** UX_SPEC §6.7 shows a description's phrases as chips, with their dimension, also for a description that
  did not come from a suggestion (typed, restored, from the guide). UX_SPEC §6.2 keeps the tracks ticked for Grab
  with the project.
- **Decision:** `POST /v1/prompts/check` also returns `chips`: each comma-separated phrase of at most five words whose
  dimension the vocabulary recognises (the instrument's menu phrases first), with its span. Suggestions keep their
  own chips and alternatives; chips found by the check take their alternatives from the guide's menus. The ticked
  tracks are kept as REAPER track GUIDs in the project's song JSON (`grab_tracks`), like the description and the
  settings, so the plugin state stays at version 2; without the field Grab reads every unmuted track as before.
- **Consequences:** the plugin and the balance dots read phrases with the same vocabulary, and no vocabulary ships
  in the plugin. Older projects open unchanged.

## ADR-069: Owner decisions of 2026-12-25

- **Date:** 2026-12-25 · **Status:** accepted · **Tasks:** P7.6, P7.4, P6.5, P5.6, P7.10
- **Context:** questions left open after the night of 2026-12-23/24.
- **Decision:**
  - *Compare* is the toggle button of design/reference/59 and the prototype ("⇆ Compare", filled while on), not a
    switch.
  - The track-name keywords of UX_SPEC §6.6 live in `engine/prompts/vocabulary.json` (`track_keywords` per
    instrument, schema-checked) and the plugin embeds that table at build time, so a new instance chooses its
    instrument before the engine is ready; a name with no keyword, or keywords of two instruments, selects nothing.
  - Popovers stay separate windows and close when the plugin window closes or the plugin is removed.
  - The settings study (P5.6) runs on from 2026-12-25 to its end.
  - The T7 baselines are recorded after *Compare* and *Polish* (ADR-052) are built and the owner has seen the renders
    of every state.
- **Consequences:** P7.10 closes with the baselines.
- **Built (2026-12-25):** words of a track's name are runs of letters, so "Gtr 2", "Bass_DI" and "Keys1" name an
  instrument and "Bassline" does not. A name chooses the instrument only while none is chosen: a restored project
  keeps its own, and a renamed track changes nothing once an instrument is chosen. The configuration stops if a
  keyword belongs to two instruments. With the starting set, "Lead Guitar" names two instruments (synth's "lead") and
  chooses nothing, and "Lead Vocal" chooses Synth.
