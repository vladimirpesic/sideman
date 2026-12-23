# Sideman: Development Plan to Production (v1.0)

> **Revision 8 (2026-12-23).** The key estimator's fixture-song target becomes a regression check at the level reached
> in P4.6, because several fixtures are labelled by their first chord while their own notes name the relative key; the
> gate is the owner's labelled real recordings (at least 30), and `τ` is chosen on them by leave-one-out so the
> reported numbers stay held-out (owner decision, ADR-048; §8.11, P4.6).
>
> Revision 7 (2026-12-22) added Sideman's own key estimator (F-19; §2.3, §4, §6.4, §6.7, §8.1, §8.5, §8.11, §10, §15, tasks P2.1, P3.3, P4.6, P6.2, P7.2, P7.3, P8.4, Appendices B, D, G and H). The model's listening, recorded on the fixture songs in P1.3, named the right key for only 3 of 24 songs (4 with the 1.7B Arranger) and the right tempo for 9–10 (ADR-036); the owner decided that the key comes from a dedicated estimator (ADR-037). Tempo and metre already come from the host. The estimator also reports a key timeline, so songs that change key are recognised and handled (§8.11), and the generation settings study compares a correct, a wrong and an omitted key (§6.11).
>
> Revision 6 (2026-12-21) added the CLAP plugin format alongside VST3 and AU (F-18; §2.3, §7, §8.2–§8.4, §9, §10, §11, task P0.9, Appendices B, E, F, G and I), after a build of the plugin as CLAP with the pinned JUCE and clap-validator runs (ADR-029). Also adopts the owner decisions recorded in ADR-019 (checkout location) and ADR-023 (all work on `main`).
>
> Revision 5 (2026-12-18), the final pre-development revision, added prompt guidance (request format verified against the model's documentation, description coach, tips, tooltips and tour; §6.7–§6.11, Appendix J), the Sideman-only UI language rule (§5.8) and notes and score export (§8.10, Phase 8), with a full consistency audit.
>
> **Product:** **Sideman** by **bass1st**, an AI "session player" plugin for audio tracks (VST3 and CLAP on Windows, macOS and Linux; AU on macOS). It hears the song (or reads it directly in REAPER), suggests fitting prompts, and generates a new instrument part as audio (drums, bass, guitar, keys, strings…) with **ACE-Step 1.5** via `acestep.cpp`, locked to the project's tempo, metre and key. Takes play in sync and go onto the timeline with one click (REAPER) or a drag. Pitched takes also come with their **notes**: a MIDI file for the DAW and a score (MusicXML) for notation software. A background **engine** process runs the models on the CPU or GPU and is shared by all plugin instances.
>
> **Priorities, in order:** (1) a streamlined, polished user experience; (2) musically usable results on the first try; (3) reliability across hosts and operating systems.

---

## Project card (quick reference for every session)

| Item | Value |
| --- | --- |
| Product / plugin name | `Sideman` |
| Vendor (company) name | `bass1st` |
| Bundle ID (macOS VST3/AU/CLAP) | `com.bass1st.sideman` |
| JUCE manufacturer code | `B1st` (AU rule: at least one upper-case letter; GarageBand: first upper-case, the rest lower-case) |
| JUCE plugin code | `Sdmn` (AU rule: exactly one upper-case letter) |
| AU type / subtype / manufacturer | `aufx` / `Sdmn` / `B1st` (validate with `auval -v aufx Sdmn B1st`) |
| VST3 category | `Fx` |
| CLAP ID / features | `com.bass1st.sideman` / `audio-effect`, `stereo`, `mono` |
| Engine executable | `sideman-engine` (protocol version `1`) |
| Repository | GitHub `sideman` (public during development; proprietary licence) |
| Local checkout | `~/source/github.com/vladimirpesic/sideman` on Ubuntu 26.04.1 LTS x64 (ADR-019) |
| Licence | Proprietary, all rights reserved; JUCE under the JUCE 9 licence, Starter tier |
| Main build commands | `cmake --preset dev-linux` · `cmake --build --preset dev-linux` · `ctest --preset dev-linux -L unit` |
| Dev plugin install path (Linux) | `~/.vst3/Sideman.vst3` and `~/.clap/Sideman/` (copied automatically after each dev build) |
| Models folder | Linux `~/.local/share/sideman/models` · macOS `~/Library/Application Support/Sideman/Models` · Windows `%LOCALAPPDATA%\Sideman\Models` |
| Model source | Hugging Face `Serveurperso/ACE-Step-1.5-GGUF` at a pinned commit (manifest in `engine/models/manifest.json`); the note transcriber's weights (Basic Pitch, < 100 KB) are built into the engine |
| Files per take | `<take>.wav` (audio) · `<take>.notes.json` (pitched instruments; §8.10). MIDI (`.mid`) and score (`.musicxml`) files are written from the notes JSON when the user drags or exports |
| Status of work | `docs/PROGRESS.md` (task IDs from §12) |
| Decisions | `docs/DECISIONS.md` (ADRs) |

## Document map

§0 How to use this plan · §1 Development machine setup (Ubuntu 26.04) · §2 Product definition · §3 Decisions · §4 ACE-Step facts · §5 UX and visual design · §6 Prompt suggestions and guidance · §7 Dependencies · §8 Architecture · §9 Repository and build configuration · §10 Testing · §11 CI/CD · §12 Phases and tasks · §13 Versioning · §14 Documentation · §15 Risks · §16 Definition of Done · §17 Moving to closed source · Appendices A–J.

---

## 0. How to use this plan

### 0.1 Owner steps (once)

1. Complete §1 (machine setup) and run the checks in §1.6.
2. Create the GitHub repository and the local checkout (§1.5).
3. Put this file at `docs/DEVELOPMENT_PLAN.md` in the checkout (`~/source/github.com/vladimirpesic/sideman`, ADR-019), commit it, open the checkout in VS Code, open the Claude Code panel and send this first message:
   > Read docs/DEVELOPMENT_PLAN.md completely. Then start Phase 0, task P0.1. Follow §0.2 strictly. Create CLAUDE.md, .claude/rules/ and docs/PROGRESS.md from Appendices F and G as part of P0.1.
4. In later sessions, start with: *"Read CLAUDE.md and docs/PROGRESS.md, then continue with the next open task."* (CLAUDE.md is loaded automatically; it points to the plan sections needed for the current task.)
5. Review Phase 1 design deliverables, run the REAPER checks per phase, and test macOS/Windows builds from CI artifacts when you have access to those machines.

### 0.2 Binding rules for the AI coding agent

1. **Read §0–§12 before the first line of code.** In later sessions, read `CLAUDE.md`, `docs/PROGRESS.md`, and the plan sections the current task references.
2. **Order:** Phase 0 → 1 → 2 → 3 → 4 → 5 → 6 → 7 → 8 → 9 → 10 → 11. The owner's review of Phase 1 may continue while the agent works on Phases 2–5; Phase 6 UI work starts only after Phase 1 is approved. If approval is still pending when Phase 5 is done, the agent continues with the engine-only tasks P8.1–P8.6 and returns to Phase 6 once approval arrives. A task starts only when its prerequisites are accepted and CI is green on all three operating systems.
3. **Production code only.** No placeholders, stubs, mocks, fakes, `TODO`/`FIXME`/`XXX`, "not implemented" branches, dummy UI, lorem ipsum or hard-coded results. Anything that cannot be finished in the current task is not added in the current task. Enforced by the gate in §10.6.
4. **Real tests only** (§10): real code, real data, real files, real processes, real models.
5. **Living files:** update `docs/PROGRESS.md` (status per task ID, commit links), `docs/DECISIONS.md` (one ADR per non-trivial choice or *verify* result) and `CHANGELOG.md` with every task.
6. **Ask the owner** when an account, credential, recording or approval is needed, when the approved UX spec does not cover a UI decision, or when this plan is ambiguous. Never invent identifiers.
7. **Verify before relying on it.** Every *verify* item is checked against the current upstream source and recorded as an ADR.
8. **Commits:** small, Conventional Commits (`feat(engine): …`, `test(ui): …`), committed directly to `main`; no working, feature or phase branches (owner decision, ADR-023). CI runs on every push to `main`; a red `main` is fixed before new work.
9. **Never weaken a gate** (warnings-as-errors, sanitizers, placeholder scan, pluginval strictness, visual thresholds, performance budgets). Fix the cause or ask the owner.
10. **This plan is owner-controlled.** Propose changes as ADRs; edit `DEVELOPMENT_PLAN.md` only after the owner approves.

---

## 1. Development machine setup (Ubuntu 26.04.1 LTS x64)

The owner's machine: Intel Core i7-8700 (6 cores/12 threads, AVX2), 32 GB RAM, Intel UHD Graphics 630, NVIDIA GeForce GTX 1050 (2 GB), REAPER x64 installed with audio configured. **Nothing ACE-Step-specific needs to be installed separately:** `acestep.cpp` is a git submodule compiled by this project, and model files are downloaded by the project's own tools and engine. Python ACE-Step, PyTorch, CUDA and a Hugging Face account are **not** needed.

### 1.1 System packages

All names verified against the Ubuntu 26.04 (resolute) archive on 2026-12-18 (CMake there is 4.2.3, Clang/LLVM 21, Python 3.14).

```bash
sudo apt update
sudo apt install -y \
  build-essential cmake ninja-build git git-lfs pkg-config ccache gdb \
  clang clang-format clang-tidy lld llvm \
  python3 python3-venv curl wget unzip zip xz-utils jq file shellcheck \
  libasound2-dev libcurl4-openssl-dev libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
  libxrandr-dev libxrender-dev libxi-dev \
  libvulkan-dev glslc spirv-headers vulkan-tools mesa-vulkan-drivers \
  xvfb xauth libxml2-utils \
  fluidsynth fluid-soundfont-gm sox \
  gh
```

| Group | Why |
| --- | --- |
| `build-essential cmake ninja-build git git-lfs pkg-config ccache gdb` | Compiler, build system, Git (LFS for large fixture audio if needed), faster rebuilds, debugger |
| `clang clang-format clang-tidy lld llvm` | Formatting and lint gates, sanitizer/coverage builds (`llvm-cov`, `llvm-profdata`), fuzzing (libFuzzer) |
| `python3 python3-venv curl wget unzip zip xz-utils jq file shellcheck` | Project tools (standard library only; the one exception runs only in CI, F-14), downloads, script checks |
| `libasound2-dev … libxi-dev` | JUCE's Linux build dependencies for the modules this project uses (from JUCE's `docs/Linux Dependencies.md`; WebView, OpenGL and JACK are disabled, so their packages are not needed) |
| `libvulkan-dev glslc spirv-headers` | ggml's Vulkan backend (it requires `glslc` and the SPIRV-Headers CMake config) |
| `vulkan-tools mesa-vulkan-drivers` | `vulkaninfo` diagnostics; Vulkan driver for the Intel UHD 630 |
| `xvfb xauth` | Headless UI tests (visual regression) when needed |
| `libxml2-utils` | `xmllint`, used to validate exported scores against the MusicXML 4.0 schema |
| `fluidsynth fluid-soundfont-gm sox` | Rendering the test-fixture songs (FluidR3_GM SoundFont, MIT licence); quick audio inspection |
| `gh` | GitHub CLI (repository creation, releases, CI logs) |

### 1.2 VS Code and Claude Code

```bash
sudo snap install code --classic          # VS Code (the Claude Code extension needs VS Code 1.94.0 or later)
curl -fsSL https://claude.ai/install.sh | bash   # Claude Code CLI (native installer; auto-updates)
claude --version                          # open a new terminal first; prints "<version> (Claude Code)"
```

In VS Code, install the **Claude Code** extension (publisher Anthropic, ID `anthropic.claude-code`) from the Extensions view. The extension carries its own copy of Claude Code; the CLI is still useful in the terminal. Sign in with a paid Claude plan or a Claude Console account. Recommended extra VS Code extensions: CMake Tools (`ms-vscode.cmake-tools`), C/C++ (`ms-vscode.cpptools`) or clangd (`llvm-vs-code-extensions.vscode-clangd`), Markdown Preview Mermaid Support.

### 1.3 pluginval and clap-validator (local plugin validation)

```bash
mkdir -p ~/.local/bin
curl -L -o /tmp/pluginval.zip https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_Linux.zip
unzip -o /tmp/pluginval.zip -d ~/.local/bin && chmod +x ~/.local/bin/pluginval
curl -L -o /tmp/clap-validator.zip https://github.com/free-audio/clap-validator/releases/download/0.4.1/clap-validator-0.4.1-127-g152b982-ubuntu-22.04.zip
rm -rf /tmp/clap-validator && unzip -o /tmp/clap-validator.zip -d /tmp/clap-validator
tar -xzf /tmp/clap-validator/clap-validator-*-ubuntu-22.04.tar.gz -C ~/.local/bin && chmod +x ~/.local/bin/clap-validator
```

pluginval validates VST3 and AU; clap-validator (free-audio, MIT) validates CLAP. Both are tools only and never shipped.

### 1.4 REAPER preparation

- Options → Preferences → Plug-ins → VST: make sure the VST plug-in paths include `~/.vst3` (development builds are copied there), then *Re-scan*.
- Options → Preferences → Plug-ins → CLAP: make sure REAPER scans `~/.clap` (development builds are copied to `~/.clap/Sideman/`), then *Re-scan*.
- Note the REAPER executable path (commonly `~/opt/REAPER/reaper` or `/opt/REAPER/reaper`); the REAPER acceptance scripts read it from the environment variable `SIDEMAN_REAPER_BIN`. Add to `~/.profile`: `export SIDEMAN_REAPER_BIN=<path to reaper>`.

### 1.5 Git and GitHub

```bash
git config --global user.name "<your name>"
git config --global user.email "<your email>"
gh auth login                              # GitHub.com → HTTPS → login with a web browser
cd ~ && gh repo create sideman --public --clone && cd ~/sideman
```

### 1.6 Checks

```bash
cmake --version          # 4.2.x
clang --version          # 21.x
glslc --version          # shaderc 2026.x
vulkaninfo --summary     # lists Intel UHD 630 (Mesa) and the GTX 1050 if the NVIDIA driver is installed
python3 --version        # 3.14.x
pluginval --help | head -1
clap-validator --version # clap-validator 0.4.1
gh auth status
df -h ~                  # at least 40 GB free (build trees ~15 GB, models 5–12 GB, caches)
```

Phase 0 adds `tools/dev/check_prereqs.sh`, which runs these checks automatically and prints what is missing.

### 1.7 Hardware notes for this machine

The GTX 1050 (2 GB) is below every model set's VRAM requirement and is skipped automatically. The Intel UHD 630 is an integrated GPU; integrated GPUs are not auto-selected in 1.0 (§8.7). Development generation therefore runs on the CPU (Q8_0 DiT + 0.6B LM tier); expect minutes per take. Note transcription is light (seconds per take on this CPU). Real-model tests run nightly in CI; locally they are optional (`ctest -L realmodel`).

### 1.8 Optional: score viewer (needed from P8.8)

MuseScore Studio (free) to open and print the exported scores: download the Linux AppImage from musescore.org, make it executable and run it. REAPER shows the MIDI notes as notation in its own MIDI editor (View → Mode: Musical notation), so no extra software is needed for that.

---

## 2. Product definition

### 2.1 The user and the job

A producer or musician has a song in progress and wants a **new part** that fits what is already there, without leaving the DAW and without learning prompt engineering. The result is audio on an audio track. For pitched instruments, Sideman also writes out the part's notes (MIDI and a MusicXML score) so it can be edited, re-voiced with the user's own instruments, or printed for a player. In 1.0, drum and percussion takes have no notes; users can convert them with their DAW's audio-to-MIDI feature where one exists.

### 2.2 The core flow (three steps on one screen)

1. **Listen.** *Grab from project* (REAPER, one click), *Listen while playing* (any DAW, song routed to the sidechain), or drop a bounce.
2. **Describe.** Sideman shows what it heard (tempo, metre, key, style) and suggests prompts for the chosen instrument; the user picks one, tweaks chips or text, or writes their own.
3. **Generate and place.** Takes render in the background; the user auditions them in sync and places the best one on the track. Each pitched take's notes are written out automatically, ready to drag as MIDI or export as a score.

### 2.3 Scope of 1.0

| Area | In scope |
| --- | --- |
| Formats | VST3 and CLAP (Windows x64, macOS universal arm64+x86_64, Linux x86_64); AU v2 (macOS universal). |
| Hosts | REAPER (all OSes, deep integration in VST3 and CLAP); Appendix E matrix: Bitwig Studio, Ableton Live, Cubase, Studio One, FL Studio, Logic Pro (AU). Each host is tested in every format it loads. |
| Generation | ACE-Step 1.5 *lego* over the song; *text2music + extract* when there is no song; *understand* for analysis; LM prompt polishing; tempo re-fit of existing takes. |
| Prompt intelligence | Curated templates ranked and filled from the analysis (§6). |
| Project awareness | Tempo, metre, transport, loop range from the host; key from Sideman's key estimator (§8.11; in REAPER also from the MIDI notes of the grabbed tracks); style from analysis; tempo map and direct track audio in REAPER. |
| Output | Playback locked to host position (also during offline render); one-click placement in REAPER; drag-out in every host; export. |
| Notes and score | Automatic transcription of pitched takes (bass, guitar, keyboard, strings, synth, brass, woodwinds) with a native C++ port of Basic Pitch; MIDI file (as played or quantised) and MusicXML 4.0 score (quantised, concert pitch, project bar numbers); piano-roll preview; MIDI drag-out and export in every host; *Place notes on new track* in REAPER (§8.10). |
| Acceleration | CPU (runtime instruction-set dispatch on x86-64); Vulkan (Windows, Linux, discrete GPUs); Metal (Apple Silicon). |
| UI | Native JUCE UI with the design system, effects, motion and drag-and-drop of §5. |
| Distribution | GitHub Releases: Windows installer + zip; macOS .pkg + zip (ad-hoc signed, not notarized); Linux tar.gz + install script; SHA256SUMS. |

### 2.4 Non-goals for 1.0

Generating MIDI directly (notes come only from transcribing audio takes); notes for drums, percussion and FX takes; chord symbols, dynamics and articulations in scores; PDF output (scores are printed from notation software); regenerating audio from edited notes (§8.10.1); AAX; notarization and Windows code signing; CUDA builds; real-time generation; cloud inference; vocals/lyrics; training/LoRA UI; localisation; choosing the models folder in the UI (environment override only, §8.9).

---

## 3. Decisions

### 3.1 Fixed decisions

| ID | Decision | Rationale |
| --- | --- | --- |
| F-01 | Identifiers as in the Project card. All names come from `cmake/Product.cmake`. | Single source of truth; codes never change after release. |
| F-02 | C++20, **JUCE 9.0.7**, CMake ≥ 3.22 (4.2 on the dev machine), VST3 SDK 3.8.0 (bundled with JUCE, MIT). Formats VST3 + AU + CLAP (F-18). | One codebase for all formats; AU for Logic Pro; CLAP for hosts that prefer it. |
| F-03 | Proprietary licence from day one while the repo is public; JUCE under the JUCE 9 licence, Starter tier (owner accepts the EULA in P0.1). No outside contributions. | Closing the source later is only a visibility change (§17). |
| F-04 | **ACE-Step 1.5 via `acestep.cpp`** (MIT) linked as `acestep-core`. No Python at runtime. | Native, portable, cancellable, supports every task needed. |
| F-05 | **One shared engine process** spawned on demand; **HTTP/1.1 + JSON on 127.0.0.1** with a per-session bearer token (`cpp-httplib` vendored by `acestep.cpp`). | Models load once; an engine crash cannot crash the DAW. |
| F-06 | Plugin is an **audio effect**: main bus stereo (mono accepted) in/out, sidechain bus "Song" stereo (mono accepted). | Parts live on audio tracks; the sidechain carries the song. |
| F-07 | **Render-then-play**; reported latency 0. | Generation is slower than real time. |
| F-08 | **Native JUCE UI** (juce_gui_basics, juce_animation, melatonin_blur); no WebView, no OpenGL. | OS drag-and-drop to/from the DAW on all OSes; no WebKitGTK; lower memory; one stack (§5.2). |
| F-09 | Time-stretch **Signalsmith Stretch 1.4.0**; resampling **r8brain-free-src 6.5**. | MIT licences. |
| F-10 | Tests: **Catch2 v3.16.1**; **pluginval v1.0.4** and **clap-validator 0.4.1** (tools only). | Mature, cross-platform. |
| F-11 | CI on GitHub-hosted runners: `ubuntu-24.04` (Linux release builds, glibc 2.39 baseline), `ubuntu-26.04`, `macos-26` (arm64; universal build), `macos-15-intel`, `windows-2025`. | No permanent macOS/Windows machines. |
| F-12 | Models downloaded on first use to fixed per-OS folders (§8.9); manifest with sizes and SHA-256 from a pinned Hugging Face commit. | Small installers; verifiable downloads; no location prompt. |
| F-13 | No telemetry; network only for user-started model downloads. | Privacy; offline after setup. |
| F-14 | Project Python tools use only the Python standard library. One exception: `tools/transcribe/make_reference.py` uses pinned packages and runs only in its own CI workflow (P8.1); its outputs are committed. | No virtual-environment friction on dev or CI machines; the reference generator needs the original Basic Pitch package. |
| F-15 | **Notes come from transcribing takes** with **Basic Pitch** (Spotify, ICASSP 2022 model; code and weights Apache-2.0) ported to C++ inside the engine; weights embedded in the engine (no download); no ONNX Runtime. Pitched instruments only in 1.0. | ACE-Step 1.5 has no symbolic output (§8.10.1). Basic Pitch is permissively licensed, tiny (< 17 k parameters, seconds per take on a CPU), polyphonic and instrument-agnostic, and works best on one instrument at a time, which is exactly what a take is. MuScriptor (better multi-instrument transcription) is excluded because its weights are CC BY-NC 4.0 (non-commercial); ONNX Runtime is excluded because it has no macOS x86_64 packages after 1.23.2. |
| F-16 | Notes are delivered as **MIDI** (Standard MIDI File type 1, via `juce::MidiFile`) and **MusicXML 4.0** (partwise, uncompressed `.musicxml`). No PDF or engraving inside the plugin. | Every DAW imports MIDI; notation software and the score editors of Logic Pro, Cubase and Studio One import MusicXML. Engraving libraries are GPL/LGPL or large; users print from MuseScore Studio (free). |
| F-17 | **Sideman-only UI language:** the plugin's UI, copy, downloads and user documents never name the models, libraries or techniques behind it (§5.8); credits live only in the shipped licence notices. Enforced by `check_ui_terms.py`. | Owner requirement: a clean, focused product that is about Sideman, not its components. |
| F-18 | **CLAP** through **clap-juce-extensions** (free-audio, MIT; with the CLAP SDK 1.2.10 and clap-helpers, MIT), pinned in §7: `clap_juce_extensions_plugin(TARGET Sideman CLAP_ID com.bass1st.sideman CLAP_FEATURES audio-effect stereo mono)` adds the `Sideman_CLAP` target to the same JUCE plugin, so one processor and editor serve VST3, AU and CLAP. Validated with clap-validator (T4). | JUCE 9.0.7 has no CLAP target (its plugin formats are Standalone, Unity, VST3, AU, AUv3, AAX, VST and LV2). clap-juce-extensions supports JUCE 9 and built Sideman as CLAP without changes; clap-validator: 44 tests, 0 failed (2026-12-21, ADR-029). CLAP reaches more hosts with the same code. The wrapper is not supported by the JUCE team, so it is pinned and gated like every dependency (§15). |
| F-19 | **The key comes from Sideman's own key estimator** (§8.11): harmonic chroma from the song's audio, matched against 24 major and minor key profiles, with a confidence; in REAPER, the MIDI notes of the grabbed tracks join the audio. Written in this project (C++, engine and `sideman-notation`) on the pinned FFT and resampler; no models, no new dependency. The model's `understand` result is used for the caption only. | The model's listening named the right key for 3–4 of the 24 fixture songs (P1.3, ADR-036): far below what users expect. A key estimator is deterministic, fast (well under a second), works before the engine files are downloaded, and can say when it is unsure. |

### 3.2 Identifier notes

The owner proposed `B1ST`/`BSST` and `SDMN`. JUCE's documentation requires, for AU compatibility, at least one upper-case letter in the manufacturer code and **exactly one** in the plugin code, and GarageBand requires the first letter upper-case and the rest lower-case. Hence `B1st` and `Sdmn` (same abbreviations, compliant casing). The CLAP ID is the bundle ID, `com.bass1st.sideman`; like the codes, it never changes after release. A trademark check of "Sideman" is deferred by the owner (risk noted in §15).

---

## 4. ACE-Step integration facts (`acestep.cpp` commit `dea01b4`, 2026-12-14; ggml fork `ServeurpersoCom/ggml` at `9b044a1`)

- Library `acestep-core`: `ace_lm_generate`, `ace_synth_job_*`, `ace_understand_generate`, `ModelStore`, `AceRequest` JSON. Cancellation callbacks are polled between DiT steps and LM tokens. Reference orchestration: `tools/ace-server.cpp`.
- **lego** generates a named track over a source track (whole source in context, so the new part harmonises; optional region `repainting_start`/`repainting_end`). Requires the **base** DiT (`acestep-v15-base`); uses the LM. Base preset: `inference_steps=50, guidance_scale=1.0, shift=1.0`.
- **extract** isolates a named track (base DiT; LM skipped). **text2music** with the turbo DiT uses 8 steps. The library also offers **cover**, **repaint** and **complete** (not used in 1.0; cover is the basis of the post-1.0 "re-perform from edited notes" study, §8.10.1).
- **No symbolic output:** no task returns notes, MIDI, ABC or a score. Sideman's notes come from transcribing the finished take (§8.10).
- Track names: `vocals, backing_vocals, drums, bass, guitar, keyboard, percussion, strings, synth, fx, brass, woodwinds`. Sideman 1.0 offers the ten non-vocal tracks. The generator's instruction for lego names the track itself ("Generate the {TRACK_NAME} track based on the audio context:" in the reference implementation), so the caption describes the part's sound and style.
- **Value constraints** (reference `constants.py`): `bpm` 30–300; `duration` 10–600 s; `keyscale` = note `A`–`G` + optional accidental (`#`, `b`, `♯`, `♭`) + `major`/`minor` (e.g. "F# minor"); time signatures **2, 3, 4, 6** only, sent to acestep.cpp as the numerator string (`"4"` for 4/4, `"6"` for 6/8); `vocal_language` "unknown" = explicitly no language.
- **When all metadata is supplied** (bpm, keyscale, timesignature, duration), the LM skips its chain-of-thought step and generates codes directly; the caption is then used verbatim. With missing metadata, CoT fills it and, if `use_cot_caption` is true, rewrites the caption. User-provided metadata is never overwritten.
- **Defaults that differ between implementations:** acestep.cpp resolves `guidance_scale` 0 → 1.0 for the base DiT, while the Python tutorial lists 7.0 and says guidance is only effective on base models; LM sampling defaults are `lm_temperature` 0.85, `lm_cfg_scale` 2.0, `lm_top_p` 0.9, `lm_top_k` 0, `lm_negative_prompt` "" (acestep.cpp). Sideman's values come from the generation settings study (P5.6, §6.11).
- **understand**: 48 kHz stereo audio → VAE latents → FSQ codes → LM → `AceRequest` with caption, `bpm`, `keyscale`, `timesignature`, `duration`, language. Needs LM + a DiT GGUF (FSQ codebook) + VAE. Returns the input's latents, which can be passed later as `src_latents` to skip the VAE encode. **Measured on the fixture songs (P1.3, `fixtures/captions/`):** the right key for 3 of 24 songs with the 0.6B LM and 4 with the 1.7B (2 more each as the relative key), the tempo within 3 % for 10 and 9, and many captions describe the General MIDI renders as video-game music. Sideman therefore uses only the caption: tempo and metre come from the host, the key from its own estimator (F-19, §8.11).
- **LM modes:** `generate` (metadata + lyrics + codes), `inspire` (short query → metadata + lyrics), `format` (caption + lyrics → metadata + lyrics); `use_cot_caption` enriches the caption. User-provided metadata is never overwritten.
- Request fields used: `task_type`, `track`, `caption`, `lyrics` (`[Instrumental]`), `vocal_language` (`unknown`), `bpm`, `keyscale`, `timesignature`, `duration`, `seed`, `inference_steps`, `guidance_scale`, `shift`, `lm_temperature`, `lm_cfg_scale`, `lm_top_p`, `lm_negative_prompt`, `src_audio`/`src_latents`, `repainting_start`, `repainting_end`, `lm_mode`, `use_cot_caption`, `synth_model`, `lm_model`, `output_format` (`wav32`). Mapping from the UI: §6.7.
- GGUF files (repository licence MIT; text encoder Qwen3-Embedding-0.6B). Exact sizes and SHA-256 come from the Hugging Face API (`/api/models/Serveurperso/ACE-Step-1.5-GGUF/tree/<commit>` exposes `size` and `lfs.oid` = SHA-256). Examples: `vae-BF16.gguf` 337,420,928 bytes; `Qwen3-Embedding-0.6B-Q8_0.gguf` 784,144,960 bytes; Q8_0 DiT ≈ 2.55 GB; Q4_K_M DiT ≈ 1.45 GB; LM 1.7B Q8_0 ≈ 1.98 GB.

---

## 5. User experience and visual design

### 5.1 Principles

1. **Three steps, one screen**; advanced settings out of the way.
2. **Never a blank page**: every state shows the next action; the prompt is pre-filled when an instrument is chosen.
3. **Honest progress**: plain-language phase, measured ETA, cancel; closing the window never cancels work.
4. **Direct manipulation**: takes are objects you audition, compare, drag and place.
5. **Calm, premium look**: dark by default, restrained colour, depth through blur and soft shadow, motion that explains state.
6. **Respect the host**: shortcuts only with plugin focus; never steal transport keys (Space).

### 5.2 UI technology

- JUCE 9 components; Direct2D (Windows), CoreGraphics (macOS), software renderer (Linux).
- Motion: `juce_animation` (`ValueAnimatorBuilder`, `AnimatorSetBuilder`, `Easings`, `VBlankAnimatorUpdater`, synced to display refresh).
- Depth: `melatonin_blur` (cached drop/inner shadows, fast blur) and `Image::applyGaussianBlurEffect` for static layers. Glass panels blur **cached** layers, re-blurred only when the content beneath changes.
- Type and icons: Inter variable font (SIL OFL 1.1) and a Lucide icon subset (ISC) embedded via BinaryData; JUCE 9 supports variable fonts and has a new SVG parser.
- Adaptive quality: *Reduce motion & effects* (default follows the OS: macOS "Reduce motion", Windows "Show animations", GNOME `org.gnome.desktop.interface enable-animations`), plus automatic degradation when frame time exceeds 12 ms for 30 consecutive frames.

### 5.3 Layout (single window; default 960×640; resizable 760×520–1600×1100; scale 75–200 %)

```text
┌───────────────────────────────────────────────────────────────────────────┐
│ ◉ Sideman                       [● Engine ready · CPU]   [⚙ Settings]     │  Header
├───────────────────────────────────────────────────────────────────────────┤
│ 1 LISTEN   [Grab from project]  [● Listen while playing]  or drop audio   │
│  ▁▂▅▇▅▃▂▁▂▅▇█▇▅▃▂▁▂▃▅▇▅▃  0:00–0:32   ♩ 96  · 4/4 · D minor · "funk, …"   │  Song card
├───────────────────────────────────────────────────────────────────────────┤
│ 2 DESCRIBE                                                                │
│  [Drums][Bass●][Guitar][Keys][Strings][Synth][Brass][Winds][Perc][FX]     │  Instrument tiles
│  Suggestions: ‹ Tight funk bass · Slap groove · Sub-heavy · Walking › ↻   │  Suggestion carousel
│  ┌───────────────────────────────────────────────────────────────────┐    │
│  │ fingerstyle electric bass, funk, tight with the kick, warm tone   │    │  Prompt editor
│  │ [funk ✕] [warm ✕] [tight ✕] [+ feel] [+ tone]          [Polish]   │    │
│  └───────────────────────────────────────────────────────────────────┘    │
├───────────────────────────────────────────────────────────────────────────┤
│ 3 GENERATE   Quality [Draft|Good|Best]  Takes [1|2|3]   [ Generate ⏎ ]    │  Primary action
│  Takes: ┌take 1 ▁▃▅▇▅┐ ┌take 2 ▂▅▇▅▃┐ ┌take 3 …┐   [Place on track]       │  Takes tray
└───────────────────────────────────────────────────────────────────────────┘
```

**Take cards** show a mini waveform; when a pitched take's notes are ready, a **♪ chip** appears on the card: dragging it drags the MIDI file, and clicking it swaps the waveform for a piano-roll preview (200 ms cross-fade; the playhead runs through both views). The card menu (⋯) holds *Export audio…*, *Export MIDI…*, *Export score (MusicXML)…*, *Show in folder*, *Write out notes again* and, in REAPER, *Place notes on new track*.

Settings is a slide-over panel: **Sound engine** (folder path; components *Core*, *Arranger*, *Performer*, *Sketch performer* with size, status and total; *Show in folder*, *Delete*), **Performance** (device, quality default, memory budget), **Notes** (*Write out notes automatically*, default on; *MIDI timing*: As played (default) / Quantised; *Include pitch bends* for single-line instruments, default off), **Appearance** (theme, reduce motion), **Help** (*Show tips and hints*, default on; *How to describe a part*; *Show the tour again*; *User guide*), **About** (Sideman version, *Open-source licences*, *Copy diagnostics*).

The **Describe** section also carries the prompt guidance of §6.8: description-balance dots under the editor, dimension chip menus, the description check line, the ⓘ guide, and a collapsed *More options* row under *Generate*.

### 5.4 States

| State | What the user sees | Primary action |
| --- | --- | --- |
| First run, engine files missing | Welcome card: what Sideman does, "Sideman needs a one-time download to start playing", total size and destination folder (both from the manifest/paths), free-space check | *Download* (button shows the size) |
| Downloading | Progress, speed, ETA; the rest of the UI usable (choose instrument, write a prompt) | Pause / Resume |
| No song yet | Three entry points with a short animated hint; *Grab from project* primary in REAPER | Grab / Listen / Drop |
| Listening | Live waveform, elapsed time, loop-range indicator | Stop |
| Analysing | Skeleton shimmer on chips; generic suggestions already visible | (automatic) |
| Ready | Chips filled; ranked suggestions; prompt pre-filled | Generate |
| Generating | Button morphs to a progress ring and phase list ("Reading the song… Writing the bass part… Rendering audio… Locking to the grid…"), ETA | Cancel |
| Takes ready | Tray slides up; first take auto-auditions (setting) | Place on track / drag |
| Writing out notes | ♪ chip with a small progress ring, tooltip "Writing out the notes…"; the audio take is already usable | (automatic) |
| Notes ready | ♪ chip settles in with a 200 ms scale-in; Notes preview and exports enabled | Drag ♪ (MIDI) / menu exports |
| Notes not available | Drums, percussion and FX takes show no ♪ chip; their notes menu items are disabled with the tooltip "Notes are written out for pitched instruments." A failed transcription shows the chip in the warning colour with *Write out notes again* | Retry (failures only) |
| Tempo changed since a take | Badge on the take card | *Fit to new tempo* |
| Error | Inline banner: what happened, why, fix button (e.g. "Not enough disk space: 2.1 GB free, 4.6 GB needed. [Open folder]") | Fix action |

### 5.5 Visual system (`design/tokens.json` → generated `plugins/sideman/ui/DesignTokens.h`)

- **Colour (dark):** background `#0E0F12`; surface-1 `#16181D` at 85 % over the blurred backdrop; surface-2 `#1E2128`; hairline `#FFFFFF14`; text-primary `#F2F3F5`; text-secondary `#A3A8B3`; accent `#7C5CFF` (hover `#8F74FF`, pressed `#6A4AF0`); success `#3DD68C`; warning `#FFB547`; danger `#FF5C6C`. Light theme mirrors these at WCAG AA (text ≥ 4.5:1). Final values approved in Phase 1.
- **Elevation:** level 1 (cards) y 2, blur 8, 25 % black; level 2 (dragged, popovers) y 12, blur 32, 40 % black; glass: 24 px backdrop blur + 3 % noise + 1 px top inner highlight at 8 % white.
- **Shape:** radii 8/12/16; spacing 4/8/12/16/24/32.
- **Type (Inter):** 12/16, 13/18, 15/20, 20/26; tabular numerals for time and BPM.
- **Motion:** 120 ms (hover/press), 200 ms (state), 320 ms (panels, tray); `easeOutCubic` entering, `easeInOutCubic` moving, critically damped spring on drag release; 30 ms stagger for list reveals; nothing longer than 400 ms; *Reduce motion* disables or shortens all of it.

### 5.6 Drag-and-drop

- **Take → DAW timeline:** 6 px threshold; the card lifts (scale 1.03, elevation 2) and a translucent snapshot follows the pointer; leaving the plugin window starts the OS file drag with a WAV at the **host** sample rate, 24-bit, named `Sideman <Instrument> <BPM>bpm <Key> take<N>.wav`, written to the persistent exports folder (§8.9). `DragAndDropContainer` inside the window, then `performExternalDragDropOfFiles` from the same mouse-drag callback (JUCE 9 implements it on Windows, macOS and Linux).
- **Audio file → Song card:** WAV, AIFF, FLAC, MP3, OGG; drag-over glow (accent border in 120 ms) and "Drop to use as the song"; invalid files show a red outline with the reason; a small overlay asks "Start at playhead / Start at bar 1".
- **Takes tray:** reorder with spring animation; drag to the trash zone to delete (10 s undo toast).
- **REAPER *Place on track*:** the take's WAV is copied into the project's media folder, inserted as a media item on Sideman's track at the take's start (undo block), and the card animates toward the track header with "Placed ✓".
- **Notes → DAW:** dragging the ♪ chip lifts it like a card and starts an OS file drag of `Sideman <Instrument> <BPM>bpm <Key> take<N>.mid` written to the exports folder (timing per the *MIDI timing* setting; file time 0 = the take's start, so dropping it where the take starts lines it up). Scores are exported from the menu, because most DAWs do not accept MusicXML drops.
- **REAPER *Place notes on new track*:** inserts a track directly below Sideman's track named "{Instrument} notes (Sideman)", creates a MIDI item at the take's start containing the notes (timing per the *MIDI timing* setting; positions converted through the project tempo map; one undo block) and confirms with "Notes placed. Add an instrument to the new track to hear them."

### 5.7 Keyboard and accessibility

`Ctrl/Cmd+Enter` Generate · `Esc` Cancel/close panel · `←/→` switch takes · `Ctrl/Cmd+D` duplicate prompt as a variation · `N` show/hide the selected take's notes · `Tab` follows the visual flow. Accessible titles/descriptions on every control; visible focus rings; screen-reader announcements for analysis done and takes ready; minimum hit target 28×28 px at 100 %.

### 5.8 Copy rules and Sideman-only language

- Plain language ("Writing the bass part", never "DiT step 12/50"); locale-formatted numbers; every error says what, why and what to do. UI copy lives in `plugins/sideman/ui/Strings.h`; content-library text served by the engine (templates, chips, guidance) lives in `engine/prompts/*.json`.
- **The UI is about Sideman only.** No control, tooltip, tip, message, download card, error, file name chosen by Sideman or user-facing document names the models, libraries or techniques behind it (for example the music model, the note transcriber, model file names, "LM", "DiT", "diffusion", "tokens", "lego", "GGUF", the model host, GPU API names). Things are named by what they do: *Sideman*, *sound engine*, *listening*, *writing the part*, *writing out the notes*. Engine components appear as *Core*, *Arranger*, *Performer* and *Sketch performer* (manifest `display_name`).
- Engine error texts are never shown verbatim: the plugin maps error codes to Strings.h copy; details go only to the log and *Copy diagnostics* (support use).
- Legally required credits live in `THIRD_PARTY_NOTICES.md`, shipped in every package and opened from Settings → About → *Open-source licences* in the system's text viewer, not rendered inside the plugin. JUCE 8 and later need no splash screen on the Starter tier.
- Enforced by `tools/ci/check_ui_terms.py` (§10.6) over Strings.h, `engine/prompts/*.json` user-visible fields, manifest display names, installer texts and the user documents (§14).

### 5.9 UX targets (measured in Phase 10)

New user reaches *Generate* within 60 s of opening the plugin (models present) for ≥ 4 of 5 test participants; ≤ 2 clicks from an analysed song to *Generate* using a suggestion; after reading the tips, ≥ 4 of 5 participants write their own description covering at least three of the four dimensions (§6.8) and none rates the tips as intrusive (median helpfulness ≥ 4/5); SUS ≥ 80; 60 fps animations on macOS/Windows machines, ≥ 30 fps on Linux with adaptive quality.

---

## 6. Prompt suggestions and guidance

### 6.1 Assessment

Feasible and high-value. `understand` provides caption, tempo, key and metre from the song; the LM's text-only modes can rewrite a prompt in the model's preferred phrasing. Complexity medium–large (≈ two weeks, a third of it template curation and listening). It removes the blank-prompt problem and raises first-try success, which matters because each generation costs minutes on a CPU.

### 6.2 Constraints and mitigations

| Constraint | Mitigation |
| --- | --- |
| A plugin hears only its sidechain | REAPER: *Grab from project* reads other tracks via the AudioAccessor API without playback. Other hosts: one playback pass or a dropped bounce. |
| Analysis is slow on CPU | Instrument-only suggestions immediately; refinement when analysis finishes; analysis latents reused for generation. |
| Captions can be vague on sparse songs | Editable chips; genre-neutral fallback templates; generation never waits for analysis. |
| Template quality is subjective | Listening-based evaluation with acceptance criteria (§6.6). |

### 6.3 Three layers

1. **Template library** `engine/prompts/templates.json`: 10 instruments × ≈ 12 genre families (pop, rock, indie/alt, funk/soul/R&B, hip-hop/trap, electronic/house/techno, ambient/cinematic, jazz, blues, latin, folk/acoustic, metal) × 2–4 roles; captions in the model's comma-separated descriptive style, following the description rules of §6.7 (all four dimensions of §6.8 covered, no tempo/key/metre/vocal words, no conflicting terms), with slots (`{genre}`, `{feel}`, `{tone}`, `{energy}`, `{variant}`) and 3–6 chips with alternatives, each chip tagged with its dimension. Target 250–350 templates. Every shipped template passes the description check (§6.9) with no hint at all.
2. **Ranking and filling** from the analysis, mapped through `engine/prompts/vocabulary.json` (genres → families, moods, energy, instruments heard, descriptors, synonyms, phrases). Score = family match + mood/energy compatibility + complementarity (roles for instruments not already prominent rank higher) + tempo suitability. BPM, metre and key go into request metadata, not caption text.
3. **Polish** (on demand): a text-only LM pass using the `format` mode, which the model's documentation describes as expanding a short hand-written caption (*verify* that it returns the caption without audio codes; ADR). Shown as a diff the user can accept or undo; the result is re-checked (§6.9) before it is offered. The description actually used for each take is stored and shown in the take's details; Sideman sends it verbatim (§6.7), so it is exactly what the user saw.

### 6.4 Engine additions

- `audio.analyze` job, two phases: **key** (the key estimator of §8.11, well under a second, needs no models) and **listen** (`understand`: caption and tags). Result `{analysis_id, key:{keyscale|null, confidence, alternatives:[{keyscale, score}], tuning_cents, source, changes_key, segments:[{start_s, end_s, keyscale, confidence}]}, caption, tags:{genres, families, moods, energy, instruments_heard}}`; the key is available as a partial result as soon as its phase ends, so the key chip fills first; without engine files the job ends after the key phase with `caption: null`; latents cached under the `analysis_id`. The `bpm`, `keyscale` and `timesignature` that `understand` reports are logged, not used.
- `POST /v1/prompts/suggest` (synchronous, ≤ 50 ms) `{instrument, analysis_id?, host_bpm, time_signature, count}` → `[{template_id, title, caption, chips:[{id, label, active, alternatives}]}]`.
- `prompt.polish` job `{caption, instrument, analysis_id?}` → `{caption}`.
- `POST /v1/prompts/check` (synchronous, ≤ 20 ms) `{instrument, caption, host_bpm, time_signature}` → `{coverage:{sound, playing, feel, style}, hints:[{rule, severity, message, span:[start,end], fix?:{kind, text, replacement?, instrument?}}]}` (§6.9).
- `GET /v1/prompts/guide?instrument=<track>` → the per-instrument guide content of §6.8 (`ghost_text`, dimensions with examples, works-well and avoid lists, example pairs) from `engine/prompts/guidance.json`.

### 6.5 UX details

Carousel of cards (title + one line); the top suggestion pre-fills the editor on instrument selection; ↻ shows the next set; chips toggle with a 120 ms morph; free typing never loses chips (they become text). Re-ranked cards cross-fade in place without moving the focused card. Guidance elements (§6.8) sit directly under the editor and never move the editor or the *Generate* button when hints appear (reserved space, cross-fade).

### 6.6 Evaluation

- `tools/prompts/evaluate.py` runs templates on the fixture songs through the real engine (owner's machine overnight or a rented GPU machine), saves takes and a listening sheet.
- Automated per take: non-silence, alignment error, loudness, requested instrument dominant (energy ratio of the `extract`ed track vs the rest).
- Human rating 1–5 for "fits the song" and "sounds like the requested instrument"; a template ships only with median ≥ 3.5; results in `docs/prompts/EVALUATION.md`.
- Runs use the generation settings chosen in the settings study (§6.11), which comes first.

### 6.7 How Sideman builds a request (prompt format)

Sources: the model's official tutorial, Gradio guide, songwriting guide and `constants.py`, plus acestep.cpp's request reference (Appendix I). What they establish, and what Sideman therefore does:

- **The description (caption) is the most important input.** It accepts plain style words, comma-separated tags or natural sentences. Specific beats vague ("sad piano ballad with female breathy vocal" over "a sad song"); combining several dimensions anchors the result better than one; texture words (warm, crisp, airy, punchy) shape timbre and mix; less detail leaves more freedom, more detail gives more control.
- **Conflicting words confuse the model**; the fixes are choosing one or describing a change over time ("starts sparse, gets busier").
- **Tempo, key and metre belong in their own fields, never in the description**; a caption that contradicts them (e.g. "slow ballad" at 160 BPM) gives confused results.
- **Reliable ranges:** 4/4 most reliable, 3/4 and 6/8 usually fine, odd metres vary; common keys are stable, rare keys may drift; BPM 60–180 is safe, extremes are unstable; very short or very long durations are less stable.
- **Iterate with a fixed seed** so that a change in the description is heard in isolation.

| Sideman input | Request field | Rule |
| --- | --- | --- |
| Instrument tile | `track` | The generator's own instruction names the part. The description should still name the instrument variant ("fingerstyle electric bass"); templates always do. |
| Description (chips + free text) | `caption` | Sent **verbatim** (`use_cot_caption=false`; rewriting happens only through *Polish*, which the user sees). Normalised: trimmed, spaces collapsed, duplicate phrases removed; editor limit 400 characters (counter from 300). ", instrumental" appended when absent (*verify* in P5.6). |
| Tempo (host) | `bpm` | Host tempo at the song start, rounded to an integer. Below 30 → doubled, above 300 → halved; the result is aligned to the project tempo by post-processing (§8.5). |
| Key (key estimator, §8.11, or the key chip) | `keyscale` | Note A–G, optional `#` or `b`, then `major` or `minor` (e.g. "Bb major", "F# minor"). One key per request. A key the user chose is always sent. A confident estimate is sent. When the estimate is unsure, or the section changes key (§8.11), the policy measured in P5.6 applies: send the estimator's (main) key, or omit the field, in which case the Arranger chooses the key itself (with the accuracy measured in P1.3) while the generator also hears the song; the key the take was made in is then shown on the take. Until P5.6 decides, the estimator's best key is sent. |
| Metre (host) | `timesignature` | Numerator string: 2/4, 2/2 → "2"; 3/4, 3/8, 9/8 → "3"; 4/4, 4/2, 12/8 → "4"; 6/8, 6/4 → "6"; any other metre → "4" with the metre-chip warning. Mapping checked in P5.6 (ADR). |
| Song length | `duration` | Capture length, 10–240 s; shorter captures cannot be generated (*Generate* disabled with the reason). |
| (fixed) | `lyrics="[Instrumental]"`, `vocal_language="unknown"` | Sideman parts are always instrumental. |
| Quality | `inference_steps` (Draft 20 · Good 32 · Best 50), `shift` 1.0 | Fixed per quality. |
| *Follow description* (Loose / Balanced / Strict) | `guidance_scale` | Values from P5.6; the control is removed if it has no reliable audible effect. |
| *Variation* (Steady / Balanced / Adventurous) | `lm_temperature` (with `lm_top_p` 0.9, `lm_cfg_scale` 2.0) | Values from P5.6; same removal rule. |
| *Avoid* (optional text) | `lm_negative_prompt` | Shipped only if P5.6 shows a reliable effect. |
| *Performance*: New each time / Keep | `seed` | Random per take by default; *Keep* and *Refine this take* reuse a seed. |

### 6.8 Guidance in the UI

Principles: guidance appears where the user is typing; at most two hints at a time; it never blocks *Generate*; it uses Sideman-only language (§5.8); everything can be dismissed; *Show tips and hints* (Settings → Help, default on) controls the optional layer.

1. **Description balance dots.** A description for one part has four dimensions: **Sound** (instrument variant, tone and texture), **Playing** (technique and role, including relations such as "locked to the kick"), **Feel** (rhythm, groove, energy) and **Style** (genre, era, production). Four small labelled dots under the editor light up (200 ms fill) as each dimension is covered, detected through `vocabulary.json` by `/v1/prompts/check`. Clicking an empty dot opens that dimension's chip menu; the tooltip names what is covered and what could be added.
2. **Dimension chip menus** "+ Sound", "+ Playing", "+ Feel", "+ Style" (and "+ Shape" for how the part develops, e.g. "sparse at first, fuller later", if P5.6 shows it works). Each menu lists 8–16 instrument-specific options with a search field; unusual terms have a one-line tooltip ("Ghost notes: quiet in-between hits that add groove"). Seed vocabulary per instrument: Appendix J.2.
3. **Ghost text** in the empty editor, per instrument (Appendix J.2), e.g. "Describe the bass: sound, playing, feel and style, e.g. warm fingerstyle electric bass, locked to the kick, laid-back, 70s soul".
4. **Description check line** under the editor: rules G1–G8 (§6.9), recomputed 300 ms after typing stops; warnings (amber) before tips (neutral); each hint offers a one-click fix where possible (*Remove*, *Replace*, *Switch to Guitar*, *Add…*) and × to dismiss (dismissed per rule and description until the text changes).
5. **"How to describe a part" guide**: ⓘ beside the Describe heading (also in Settings → Help) opens a slide-over for the selected instrument: the four dimensions with examples; *Works well* (be specific; combine dimensions; use texture words; describe a change over time instead of mixing opposites); *Avoid* (tempo, key or metre in the text; vocal words; several other instruments; opposite words together); two "vague → specific" pairs; and "Tempo, key and time signature come from your project."
6. **Song chips**: tooltips explain that tempo and metre come from the project and the key from listening (the key estimator, §8.11). The key popover offers only major and minor keys (the model's supported set), with a tip for modal songs; the metre chip shows a warning icon for metres other than 2/4, 3/4, 4/4 and 6/8 (mapping in §6.7); a tempo outside 30–300 BPM shows how it will be generated.
7. **More options** (collapsed row under *Generate*, state remembered per project): *Follow description*, *Variation*, *Performance* (New each time / Keep, with the seed number) and, if shipped, *Avoid*; *Reset to defaults*. Each has a tooltip and a tip (Appendix J.1).
8. **Takes**: details popover shows the description used, quality, options and seed; take menu adds *Refine this take* (loads its description, keeps its performance so only the words change; also the way to re-render a Draft idea in Best) and *Copy description*.
9. **First-session tour**: three coach marks (Listen → Describe → Generate and takes), one sentence each, *Next* / *Skip*; shown once after the engine is ready, again only via *Show the tour again*. Respects *Reduce motion*.
10. **Rich tooltips on every interactive control** (catalogue in Appendix J.1; final copy in `design/UX_SPEC.md`, stored in Strings.h as `tip.<area>.<control>`): glass panel at elevation 2, max width 280 px, title + body + optional **Tip** line in the accent colour + shortcut on the right; 600 ms delay, 100 ms when moving between controls within 1.5 s; also shown on keyboard focus; hidden while typing; Esc closes; positioned to avoid covering the focused field. With *Show tips and hints* off, Tip lines, tip-level hints and the tour are hidden; titles, bodies and warnings remain. Tooltip text is also each control's accessible description.

### 6.9 Description check rules (`engine/prompts/guidance.json`)

Relation phrases ("locked to the kick", "following the piano", "answering the vocal", "under the guitar") are recognised first and exempt from G2–G3. Matching uses `vocabulary.json` synonyms; rules are deterministic and data-driven.

| Rule | Detects | Hint (draft copy) | Fix | Level |
| --- | --- | --- | --- | --- |
| G1 | Tempo, key or metre in the text ("120 bpm", "in D minor", "3/4") | "Tempo, key and time signature come from your project, so you can leave out '{match}'." | Remove | warning |
| G2 | Vocal or lyric words ("vocals", "singing", "rap", "lyrics") | "Sideman plays instrumental parts, so '{match}' won't help." | Remove | warning |
| G3 | Another instrument as the subject ("drums and piano" in a bass description) | "This mentions {other}. Sideman plays one {instrument} part; to play along with it, try 'locked to the {other}'." If the text is mostly about the other instrument: "This reads like a {other} part. Switch to {Other}?" | Replace / Switch instrument | warning |
| G4 | Opposite words together (pairs in `guidance.json`: sparse/busy, dark/bright, soft/aggressive, clean/distorted, dry/washed-out, …) | "'{a}' and '{b}' pull in opposite directions. Keep one, or describe a change: 'starts {a}, gets {b}'." | Remove one | warning |
| G5 | Feel word that contradicts the project tempo ("slow" at ≥ 140 BPM, "fast" at ≤ 80 BPM) | "Your project runs at {bpm} BPM. For a relaxed feel try 'half-time feel' instead of 'slow'." | Replace | tip |
| G6 | Fewer than two dimensions covered | "Add how it should sound or be played, e.g. '{example}'." | Add… (opens the chip menu) | tip |
| G7 | More than 12 phrases or 40 words | "Long descriptions can pull the part in different directions. Keep the 4–8 ideas that matter most." | none | tip |
| G8 | Negations ("no reverb", "without distortion"); kept only if P5.6 confirms negations misfire | "Describe what you want instead, e.g. 'dry' rather than 'no reverb'." | none | tip |

### 6.10 Language of guidance content

Guide texts, chip labels, hints and tooltips are written in Sideman's voice: short, concrete, second person, musical vocabulary a session player would use, no model or technical terms (§5.8). Product guideline (not a model claim): examples describe eras and genres, never specific artists.

### 6.11 Generation settings study (P5.6)

Run before template evaluation, on 10 fixture songs × 4 instruments (bass, drums, keys, guitar) with fixed seeds, through the real engine (owner's machine overnight or a rented GPU machine). Measured per setting: instrument dominance, alignment error, grid fit, listening ratings (fits the song; follows the description), and time per take.

- `guidance_scale` 1 / 3 / 5 / 7 on the base model for lego, and its time cost → *Follow description* values or removal.
- `lm_temperature` 0.7 / 0.85 / 1.0 → *Variation* values or removal; seed-to-seed difference measured with onset-pattern and spectral distances.
- **Key** (F-19, §8.11): lego takes of the pitched instruments with the correct key, a wrong key (a semitone and a fifth away) and no key; measured by the key estimator run on each take's stem against the song's key, by note-level agreement with the song's chords for fixture songs, and by listening. → the policy of §6.7 for an unsure estimate (send the best key or omit it). For songs that change key (composed fixtures with a modulation added for this study): the main key, no key, and generation segment by segment with lego regions, each with its own key → the policy for `changes_key` (ADR).
- `use_cot_caption` true vs false when the key is unknown (default false keeps the user's words; switch only for a clear, measured gain, and then the take details show the rewritten description); ", instrumental" suffix on vs off; negations vs positive phrasing (G8); `lm_negative_prompt` effect (*Avoid*); "Shape" phrases (+ Shape menu); description length (3 / 6 / 12 phrases); whether a Draft take re-rendered in Best with the same seed stays recognisably the same performance (supports the *Refine this take* and *Quality* tips; dropped from the copy if not); metre mapping for 12/8, 9/8, 5/4, 7/8 (bar-grid fit); tempo doubling and halving.
- Result: an ADR with the numbers; every user-facing option and rule either has measured support or is removed before Phase 7. Nothing ships as a control that does nothing audible.

---

## 7. Dependencies (pinned) and licences

| Dependency | Pin | Licence | Included as | Used by |
| --- | --- | --- | --- | --- |
| JUCE | 9.0.7 | JUCE 9 licence, Starter (F-03) | submodule `external/JUCE` | plugin; engine and `sideman-notation` (`juce_core`, `juce_audio_basics` for `MidiFile`); test host |
| VST3 SDK | 3.8.0 (inside JUCE) | MIT | via JUCE | plugin |
| acestep.cpp | `dea01b4` | MIT | submodule `external/acestep.cpp` (recursive; ggml `9b044a1`) | engine; dev tool `ace-understand` |
| cpp-httplib, yyjson | as vendored in acestep.cpp | MIT | via `external/acestep.cpp/vendor` | engine server; plugin client |
| melatonin_blur | `4147dba` (2026-12-10) | MIT | submodule (JUCE module), built without Intel IPP | plugin UI |
| Signalsmith Stretch | 1.4.0 | MIT | submodule | engine |
| Signalsmith Linear | 0.6.4 (the version Stretch 1.4.0 requests) | MIT | submodule; target defined before adding Stretch so its FetchContent is skipped (no network at configure time) | engine |
| r8brain-free-src | version-6.5 | MIT | submodule; compile `r8bbase.cpp` with its default FFT | engine, plugin |
| Inter (variable) | latest release at P1.2 | SIL OFL 1.1 | `design/fonts/` | plugin UI |
| Lucide icons (subset) | latest release at P1.2 | ISC | `design/icons/` | plugin UI |
| Catch2 | v3.16.1 | BSL-1.0 | submodule | tests |
| clap-juce-extensions | `c1e6aa1` (2026-12-23: the owner's fork, upstream `86d8ada` with the `clap_host` accessor, until the upstream pull request is merged; ADR-055) | MIT | submodule `external/clap-juce-extensions` (recursive: CLAP SDK 1.2.10 at `195b42a` and clap-helpers at `a380c97`, both MIT) | plugin (CLAP format, F-18); `sideman-testhost` (CLAP headers) |
| ACE-Step 1.5 GGUF weights | HF `Serveurperso/ACE-Step-1.5-GGUF` @ pinned commit (P0.7) | MIT (repo); Qwen3-Embedding Apache-2.0 (confirm in P11.3) | downloaded at runtime | engine |
| Basic Pitch (`spotify/basic-pitch`) | v0.4.0 (latest release; ICASSP 2022 model, unchanged since 2022); exact commit recorded in P8.1 | Apache-2.0 (code and weights) | algorithm ported to C++ in `engine/src/transcribe/`; weights exported from `saved_models/icassp_2022/nmp.onnx` to `engine/transcribe/basic_pitch.weights` and embedded | engine (`sideman-notation`) |
| Basic Pitch reference packages | `basic-pitch[onnx]==0.4.0`, `onnx`, `onnxruntime`, `numpy` pinned in `tools/transcribe/requirements.lock` (Python 3.11) | Apache-2.0 / MIT / BSD | installed only by the `transcribe-reference.yml` workflow | reference vectors (P8.1) |
| MusicXML 4.0 XSD (`w3c/musicxml`) | commit and SHA-256 pinned in `tools/ci/validate_musicxml.py` (P8.5) | W3C Music Notation Community Group licence (recorded in P8.5) | downloaded by the CI tool; not committed, not shipped | score validation only |
| MuseScore Studio (Linux AppImage) | 4.x release pinned in `tools/ci/musescore_smoke.sh` (P8.5) | GPL-3.0 | downloaded in nightly CI | score import smoke test only |
| FluidR3_GM SoundFont | Ubuntu `fluid-soundfont-gm` | MIT | dev tool input only | fixture rendering |
| pluginval | v1.0.4 | GPL-3.0 | downloaded (dev machine, CI) | validation only |
| clap-validator | 0.4.1 | MIT | downloaded (dev machine, CI) | CLAP validation only |

`docs/THIRD_PARTY_NOTICES.md` is generated from `tools/licenses/notices.yaml`, shipped in every package and opened from Settings → About → *Open-source licences* (§5.8). All licences are compatible with closed-source distribution when notices are shipped (Apache-2.0 for the Basic Pitch port and weights: licence text plus a statement that the code was ported to C++). Never add GPL/AGPL code to shipped targets; GPL tools (pluginval, MuseScore Studio) are only run by CI.

---

## 8. Architecture

### 8.1 Components

```mermaid
flowchart LR
  subgraph DAW["DAW process"]
    P["Sideman plugin (VST3/AU/CLAP)<br/>SidemanProcessor · SidemanEditor · SidemanCore"]
    C["sideman-common<br/>EngineClient · EngineLauncher · HostContext<br/>ReaperBridge · TakeStore · StateCodec"]
    P --- C
  end
  subgraph ENG["sideman-engine process"]
    H["HTTP API<br/>auth · jobs · models · prompts"]
    J["Scheduler<br/>heavy + light workers"]
    MM["Model manager<br/>manifest · download · verify · LRU"]
    ACE["AceAdapter<br/>LM · DiT · VAE · understand"]
    PR["Prompt service"]
    POST["Audio analysis and post<br/>key estimator · align · stretch · SRC · loudness"]
    TR["Notes<br/>Basic Pitch transcriber · note events<br/>quantiser (sideman-notation)"]
    H --> J --> ACE
    J --> POST
    J --> TR
    J --> MM
    H --> PR
  end
  C -- "HTTP/JSON 127.0.0.1 + token" --> H
  C -- "shared cache files" --- J
  MM -- "HTTPS (user-started)" --> HF["Hugging Face (pinned commit)"]
```

### 8.2 Plugin structure

- `SidemanProcessor` (JUCE `AudioProcessor`): buses, parameters, `processBlock`, state; owns a `SidemanCore`.
- `SidemanCore` (no UI, no JUCE GUI types): capture, take playback, job orchestration through `EngineClient`, persistence model. Used by the shipped processor and by the T6 tests.
- `SidemanEditor`: the UI (§5), observing `SidemanCore` state on the message thread.
- **Formats:** VST3, AU and CLAP are built from the one `Sideman` JUCE plugin target (F-18). `SidemanProcessor` also derives from `clap_juce_extensions::clap_properties` (`is_clap` marks the CLAP instance) and `clap_juce_extensions::clap_juce_audio_processor_capabilities` (`getExtension()` reaches CLAP host extensions such as REAPER's, Appendix B); both are inert in VST3 and AU. The wrapper derives CLAP parameter IDs from the JUCE parameter IDs; they are frozen at the first release like the codes.
- **Automatable parameters** (`AudioProcessorValueTreeState`): `takeGain` (−60…+12 dB, default 0), `songMonitor` (bool, default on: the main input passes through), `playbackEnabled` (bool, default on). Everything else is state, not parameters.
- **Bus layouts accepted:** main in/out mono or stereo (same on both sides); sidechain disabled, mono or stereo.
- **Offline rendering:** playback is driven by host position, so offline bounces produce output identical to real-time playback (tested in T5); *Listen while playing* also works during an offline render.

### 8.3 Engine lifecycle

1. A plugin instance reads `<app data>/engine/engine-p<PROTOCOL>.json` (`{pid, port, token, version, protocol, started_at}`) and calls `GET /v1/health` with the token.
2. On failure it launches the engine from **its own bundle** (`<bundle>/Contents/Resources/engine/<platform>/sideman-engine[.exe]`; VST3 on all OSes, AU, CLAP on macOS). A CLAP on Windows and Linux is a single file, installed in its own folder (`<CLAP folder>/Sideman/Sideman.clap`) with the engine in `<CLAP folder>/Sideman/Resources/engine/<platform>/`. Rule: if the plugin binary's grandparent folder is `Contents`, the engine is under `Contents/Resources`; otherwise it is under `Resources` beside the binary. It then polls for the discovery file (100 ms interval, 20 s timeout).
3. The engine takes an exclusive file lock (`engine-p<PROTOCOL>.lock`); a second engine of the same protocol exits with code 3.
4. It binds 127.0.0.1 on an ephemeral port, generates a 256-bit token and writes the discovery file atomically (temp + rename; mode 0600 on POSIX).
5. Idle shutdown after 10 minutes without requests or jobs. Plugins relaunch on demand.
6. Crash recovery: health failure during a job → plugin marks it *failed (engine stopped)*, relaunches once, offers *Retry*. The engine logs a crash marker on the next start.
7. Jobs continue while the plugin window is closed; the processor's background worker keeps polling and stores results.

### 8.4 Threading

**Plugin:** the audio thread never locks, allocates, logs, throws or does I/O, and processes with flush-to-zero/denormals-are-zero, in every format (in CLAP including the wrapper's work around `processBlock`, checked by clap-validator's denormal test); it reads the active take via an atomically swapped `std::shared_ptr<const TakeBuffer>` (old buffers released on the message thread) and pushes captured audio into a lock-free SPSC FIFO. Message thread: UI, REAPER API, state. One background worker per instance: HTTP, file I/O, resampling, waveform thumbnails.
**Engine:** HTTP pool (4 threads); **heavy** worker (generation); **light** worker (analysis, polish, post-processing, downloads, tempo fit, transcription; transcription spreads its windows over a pool of up to cores − 1 threads, lowest priority); analysis runs when the heavy worker is idle or memory allows; model manager with reference counts, LRU unload over the memory budget, full unload after 5 idle minutes.

### 8.5 Data flow

1. **Listen**
   - *Grab from project (REAPER):* list tracks except Sideman's own and muted ones (user-toggleable), read the time selection (else loop range, else up to 4 minutes from the project start) with `CreateTrackAudioAccessor`/`GetAudioAccessorSamples`, mix down, resample to 48 kHz. *Verify* pre-/post-FX behaviour; if pre-FX, the UI notes "uses your tracks' recordings; use Listen while playing to include effects".
   - *Listen while playing:* record the sidechain from the next transport start, stamped with host position; stop at transport stop, loop end or 4 minutes.
   - *Drop:* a dropped file, positioned at the playhead or bar 1.
   - Output: `<cache>/inputs/<uuid>/song.wav` (48 kHz float) + metadata (start PPQ and seconds, host BPM and metre at start, tempo-change flag); after *Grab from project* also `notes.json`, the MIDI notes of the grabbed MIDI items in the section (pitch, start and end in seconds from the section start, velocity; drum tracks left out), for the key estimator.
2. **Analyse** (automatic): the key estimator (§8.11) fills the key chip within a second; `understand` then gives the caption → style chip + re-ranked suggestions.
3. **Generate:** `audio.generate`, mode `lego` (song present) or `text_then_extract` (no song); instrument; caption; BPM/metre from the host; key from the key estimator (editable; omitted when unknown or uncertain, §6.7); duration = song length; quality → steps (Draft 20, Good 32, Best 50); seed; takes 1–3; `analysis_id` for latent reuse.
4. **Post-process:** onset-envelope cross-correlation alignment (±250 ms); tempo check and Signalsmith stretch if the stem deviates > 0.5 % from host BPM; trim/pad; loudness −18 LUFS integrated, true peak ≤ −1 dBTP → 48 kHz float WAV + metadata (offset, stretch ratio, loudness, caption used, seed, timings).
5. **Audition:** resample the active take to the host rate (r8brain) on the worker; play locked to its start (`timeInSeconds`; in REAPER recomputed through the tempo map); output = input × `songMonitor` + take × `takeGain`; 5 ms edge fades.
6. **Place / export:** REAPER *Place on track* (§5.6); drag-out and *Export audio…* in every host.
7. **Fit to new tempo:** `audio.fit_tempo` re-stretches an existing take when the project tempo changed; its notes are then written out again.
8. **Notes:** for each new pitched take (setting on by default), the plugin submits `audio.transcribe` with the take's BPM, metre, key and project bar position → `<take>.notes.json` beside the take (§8.10). The plugin writes `.mid` and `.musicxml` files from it on drag, export or placement, so the Notes settings apply immediately. A failure never affects the audio take.

### 8.6 Engine HTTP API (v1)

All requests carry `Authorization: Bearer <token>`. Errors: `{"error":{"code","message","details"}}` with matching HTTP status. File paths must resolve, after canonicalisation (symlinks resolved), inside one of the **allowed roots**: `<cache>`, `<app data>/takes` (kept takes) or `<app data>/exports`; otherwise 400 `path_outside_allowed`. Jobs write their outputs only inside `<cache>` or beside an input take in `<app data>/takes`.

| Method & path | Purpose |
| --- | --- |
| `GET /v1/health` | `{version, protocol, pid, uptime_s, backends, active_device}` |
| `GET /v1/system` | CPU model/features, RAM, GPUs (type discrete/integrated, VRAM), selected device, memory budget |
| `GET /v1/models` | Sets with status (missing / downloading / paused / verifying / ready / corrupt), sizes, folder path, total on disk, licence |
| `POST /v1/models/download` | `{sets}` → download job (pausable/resumable) |
| `POST /v1/jobs` | `{type, params}`; types: `audio.analyze`, `audio.generate`, `audio.fit_tempo`, `audio.transcribe`, `prompt.polish`, `models.download` → `{job_id}` |
| `GET /v1/jobs/{id}?wait_ms=N` | Long-poll ≤ 30 s → `{state, progress:{phase, step, total}, eta_s, result, error}`; `state` is one of queued, running, paused, succeeded, failed, cancelled |
| `POST /v1/jobs/{id}/pause`, `/resume` | Downloads only |
| `DELETE /v1/jobs/{id}` | Cooperative cancel |
| `POST /v1/prompts/suggest`, `POST /v1/prompts/check`, `GET /v1/prompts/guide` | §6.4 |
| `GET/PUT /v1/settings` | Device, memory budget, timeouts, quality default |
| `POST /v1/shutdown` | Graceful stop |

JSON Schemas live in `engine/src/http/schemas/` and are validated in tests (Appendix D).

### 8.7 Hardware tiers (defaults; re-measured in Phase 10)

| Detected | Device | DiT quant | LM | Default quality |
| --- | --- | --- | --- | --- |
| Discrete GPU, ≥ 12 GB free VRAM | GPU | Q8_0 | 1.7B | Best |
| Discrete GPU, 6–12 GB | GPU | Q4_K_M | 0.6B | Good |
| No usable GPU, RAM ≥ 24 GB | CPU | Q8_0 | 0.6B | Good (the owner's machine) |
| No usable GPU, RAM 12–24 GB | CPU | Q4_K_M | 0.6B | Draft |
| RAM < 12 GB | CPU | Q4_K_M | 0.6B | Draft; songs ≤ 60 s; warning |

Apple Silicon counts its unified memory as VRAM for Metal. Discrete GPUs below the set's VRAM need are skipped; **integrated GPUs (other than Apple Silicon) are not auto-selected** but can be chosen in Settings. First-run downloads fetch only the detected tier's set; the turbo DiT for *no-song* mode downloads on first use of that mode (size shown first). ETAs use measured per-step timings stored per device in `<app data>/timings.json`.

### 8.8 Security and privacy

Loopback only; token auth; path canonicalisation; HTTPS with certificate verification; bounds-checked GGUF/WAV parsing (fuzzed); no telemetry; prompts not logged unless *Verbose logging* is on.

### 8.9 Storage locations (fixed; shown to the user, never asked)

| OS | Models | App data (settings, logs, discovery, timings, kept takes, exports) | Cache (song captures, results) |
| --- | --- | --- | --- |
| macOS | `~/Library/Application Support/Sideman/Models` (excluded from Time Machine via `NSURLIsExcludedFromBackupKey`) | `~/Library/Application Support/Sideman` | `~/Library/Caches/Sideman` |
| Windows | `%LOCALAPPDATA%\Sideman\Models` | `%LOCALAPPDATA%\Sideman` | `%LOCALAPPDATA%\Sideman\Cache` |
| Linux | `$XDG_DATA_HOME/sideman/models` (default `~/.local/share/sideman/models`) | `$XDG_DATA_HOME/sideman` | `$XDG_CACHE_HOME/sideman` (default `~/.cache/sideman`) |

- Per-user locations: no administrator rights needed; models never in cache folders (OS cleaners may delete them).
- The first-run card, Settings → Sound engine and the download-complete toast show the full path, the size of each component (*Core*, *Arranger*, *Performer*, *Sketch performer*; never file names) and the total on disk, with *Show in Finder/Explorer/Files*. Free space is checked before downloading.
- `SIDEMAN_MODELS_DIR` overrides the models folder (power users, CI); documented in `TROUBLESHOOTING.md`, not in the UI.
- Kept takes: on project save, takes referenced by the project move from the cache to `<app data>/takes/<project-uuid>/`, together with their `.notes.json`. Exports and drag-out files (audio and MIDI) go to `<app data>/exports/` and are never deleted automatically. *Embed takes in project* (off by default) stores FLAC-compressed takes in the plugin state (warning above 50 MB); after restoring embedded takes, their notes are written out again (seconds per take).

### 8.10 Notes and score (transcription of takes)

#### 8.10.1 Assessment and scope

- **Why acemusic.ai offers a score:** that site runs ACE Music V1 Flash, a different model (open weights since December 2026 under its own community licence) that writes a score in ABC notation (melody, chords, structure) *before* rendering audio. The score is a by-product of how it generates, which is also why editing it can re-render the song.
- **ACE-Step 1.5 has no symbolic stage** (§4): it goes from text and audio context straight to audio. Sideman therefore writes out notes by **transcribing each finished take**. A take is a single instrument on its own (a stem), which is the case transcription handles best.
- **Verdict:** feasible and worthwhile for pitched instruments. Medium effort (≈ 3–4 weeks of agent work, Phase 8). Low risk: offline, deterministic, isolated from real-time code and from generation, and measurable against ground-truth notes (§10.3).
- **Model:** Basic Pitch (F-15). Expected quality: good on single-line parts (bass, lead and horn lines), usable on chordal parts (keys, guitar, strings) with some missing or extra chord tones. Measured in P8.3 (fixtures with known notes) and P8.8 (owner rating of real takes); an instrument that misses the bar in P8.8 ships without notes in 1.0 (ADR) rather than with unusable notes.
- **Not in 1.0:** drums and percussion (Basic Pitch transcribes pitched notes only; drums need a different model or method), FX, chord symbols, dynamics, articulations, PDF.
- **Editing notes and regenerating audio:** not possible with ACE-Step 1.5, which cannot be conditioned on notes. In 1.0 the edited MIDI is played with the user's own instruments (the normal DAW workflow). Post-1.0 study (§16): render the edited MIDI with a simple instrument, use it as the source for acestep.cpp's `cover` task, and measure how closely the result follows the edit by transcribing it and comparing with the edited MIDI. Expect rhythm and contour to be followed loosely, not note for note. Exact score-to-audio needs a score-first model (ACE Music V1 Flash, YuE2); those generate whole songs rather than one part over the user's song, so they are a separate evaluation.

#### 8.10.2 Outputs

| Output | Produced by | Content | Used for |
| --- | --- | --- | --- |
| `<take>.notes.json` | engine (`audio.transcribe`), stored beside the take | Played notes, quantised notation, key, metre, bar position, statistics; schema `engine/src/http/schemas/notes.schema.json` | Preview, REAPER placement, MIDI and MusicXML writing |
| MIDI (`.mid`) | plugin, from the JSON with `sideman-notation`, on drag, export or placement | Standard MIDI File type 1, 960 PPQ. Conductor track: tempo, time signature, key signature, marker "Sideman take N". One track named after the instrument, General MIDI program on channel 1, notes with velocities, timing *As played* or *Quantised* (setting). With *Include pitch bends* on, single-line takes get pitch bends (±2 semitones, range set by RPN 0) | ♪ drag, *Export MIDI…*, *Place notes on new track* |
| Score (`.musicxml`) | plugin, from the JSON with `sideman-notation`, on export | MusicXML 4.0 `score-partwise`, UTF-8, uncompressed, quantised notation (§8.10.5), concert pitch | *Export score (MusicXML)…*: MuseScore Studio, Dorico, Sibelius, Logic Pro, Cubase, Studio One. REAPER can show the MIDI as notation in its MIDI editor |

#### 8.10.3 Transcriber (C++ port of the Basic Pitch ICASSP 2022 model; `engine/src/transcribe/`)

Every constant and default below is checked against the pinned basic-pitch commit in P8.1 (ADR).

- **Input:** take → mono mix → 22 050 Hz (r8brain).
- **Windowing (as `basic_pitch/inference.py`):** windows of 43 844 samples (2 s minus one 256-sample hop), stepped by 36 164 samples (30 overlapping frames); `overlap/2` = 3 840 zeros prepended; last window zero-padded; 15 frames dropped from each side of every window's output; output trimmed to the input length. Frame-to-time conversion as the reference `note_creation` module.
- **Front end:** constant-Q transform equivalent to the reference nnAudio CQT layer (fmin 27.5 Hz, 3 bins per semitone, hop 256, number of bins from the reference `get_cqt` formula); normalised log; batch normalisation; harmonic stacking with harmonics 0.5, 1, 2, 3, 4, 5, 6, 7 → 8 channels × 264 bins.
- **Network (< 17 k parameters, all convolutions "same"-padded):** contour branch Conv2D 8 × (3×39) + batch norm + ReLU → Conv2D 1 × (5×5) sigmoid = **contour** (264 bins). Note branch Conv2D 32 × (7×7, stride 1×3) + ReLU → Conv2D 1 × (7×3) sigmoid = **note** (88 pitches, A0–C8). Onset branch Conv2D 32 × (5×5, stride 1×3) on the stacked input + batch norm + ReLU, concatenated with the pre-sigmoid note map → Conv2D 1 × (3×3) sigmoid = **onset** (88).
- **Weights:** exported once from the pinned `saved_models/icassp_2022/nmp.onnx` (P8.1) to `engine/transcribe/basic_pitch.weights` (little-endian float32 tensors with a JSON index, SHA-256 recorded) and embedded with `juce_add_binary_data`. Batch norms are folded into the preceding convolutions at load time.
- **Implementation:** plain C++20 direct convolutions written for auto-vectorisation; FFT from Signalsmith Linear (already a dependency; *verify* class names, ADR); windows processed in parallel; cancellation checked between windows; no ONNX Runtime, no ggml graph. Budget: ≥ 10× real time on one core of the CI Linux runner (§10.4).

#### 8.10.4 Note events

- **Reference algorithm:** port of `basic_pitch/note_creation.py` (`model_output_to_notes`, `output_to_notes_polyphonic`): onset threshold 0.5, frame threshold 0.3, minimum note length 127.7 ms (11 frames), inferred onsets on, "melodia trick" on, energy tolerance 11, velocity = round(127 × mean note activation), pitch bends from the contour map.
- **Instrument profiles** (`engine/transcribe/instrument_profiles.json`; thresholds, pitch range, single-line flag, default GM program; initial values below, tuned on the fixtures in P8.3 and recorded in an ADR):

| Track | Pitch range (MIDI) | Single-line | Default GM program (0-based) |
| --- | --- | --- | --- |
| bass | 23–72 | yes | 33 Electric Bass (finger) |
| guitar | 40–88 | no | 27 Electric Guitar (clean) |
| keyboard | 21–108 | no | 0 Acoustic Grand Piano |
| strings | 28–103 | no | 48 String Ensemble 1 |
| synth | 21–108 | no | 81 Lead 2 (sawtooth) |
| brass | 34–84 | no | 61 Brass Section |
| woodwinds | 46–96 | no | 73 Flute |
| drums, percussion, fx | not transcribed in 1.0 | | |

- **Program and part name from the caption:** keywords in the caption actually used select a better GM program and part name through a `gm_programs` table in `vocabulary.json` (e.g. "synth bass" 38, "upright"/"double bass" 32, "acoustic guitar" 25, "nylon" 24, "distorted"/"overdrive" 30, "electric piano"/"rhodes" 4, "organ" 16, "pad" 89, "saxophone" 65, "clarinet" 71, "trumpet" 56, "cello" 42).
- **Single-line cleanup:** a take is single-line when its profile says so or when at most one note sounds during ≥ 95 % of its sounding time (recorded as `single_line`). In single-line takes, overlapping notes are cut at the next onset; a note 12, 19 or 24 semitones above a stronger note whose onset is within 60 ms is removed (overtone ghosts).
- **Key:** the take's `keyscale` (request or the key estimator, §8.11). If absent, estimated from note durations per pitch class with the key-profile matcher of §8.11 (P4.6); if its confidence is below the threshold, no key signature is written (`key_source` records which applied). Where the take's notes change key for at least 4 bars (the timeline of §8.11 applied to the notes), the score and the MIDI file change key signature at that bar, and spelling follows the new key.

#### 8.10.5 Score rules (quantiser and notation model, `sideman-notation`)

- **Time base:** the take's BPM and metre (constant within a take). Measure numbers continue the project's bar numbering from the take's start (`start_bar`, `start_beat_offset` from the host position at capture; REAPER via the tempo map). A take starting mid-bar is preceded by rests.
- **Grid:** per beat, straight 16ths or 8th-note triplets, whichever has the lower total onset error (triplets carry a penalty tuned in P8.4); compound metres (6/8, 9/8, 12/8) use 16ths only. MusicXML `divisions` = 12 per quarter note.
- **Swing:** in simple metres, if ≥ 70 % of off-beat 8th onsets sit at the triplet position, 8ths are written straight and a "Swing" direction is placed at the first measure. *Quantised* MIDI keeps the swung (triplet) positions; *As played* MIDI keeps the original timing.
- **Durations:** snapped to the grid (minimum one grid step). Notes crossing a bar line are split and tied. Inside a bar, durations use standard values (whole, half, quarter, 8th, 16th, their dotted forms, triplet groups) and show the beat: a note starting on a beat may span whole beats; in 4/4 a half note starts on beat 1 or 3; anything else is split at beat boundaries and tied.
- **Rests:** fill every gap; an empty measure gets a whole-measure rest.
- **Voices:** single-line parts use one voice. Chordal parts group notes with the same quantised onset into chords; a note that sustains at least one beat past the next onset moves to voice 2 when voice 2 is free, otherwise it is cut at that onset. At most two voices per staff.
- **Staves and clefs:** bass in bass clef 8vb and guitar in treble clef 8vb (`clef-octave-change` −1; the conventional notation for both; *verify* the rendering in MuseScore Studio, ADR); keyboard on a grand staff split at middle C (a chord stays on one staff unless it spans more than an octave across the split); other instruments on one staff (treble or bass by median pitch) when ≥ 90 % of notes fit within three ledger lines, otherwise a grand staff. Concert pitch throughout; no transposing parts.
- **Spelling:** diatonic notes follow the key signature; chromatic notes are spelled as sharps in sharp keys and C major and as flats in flat keys; minor keys spell the raised 6th and 7th degrees with sharps or naturals (D minor: B♮, C♯). Accidentals hold to the end of the measure and are cancelled by naturals; no courtesy accidentals.
- **Header:** work title "{Instrument} (Sideman take N)"; part name from the instrument or caption keyword; `<midi-instrument>` with the GM program; tempo as metronome mark and `<sound tempo>`; encoding software "Sideman {version}" and encoding date (passed in by the caller, so the library itself never reads a clock).

#### 8.10.6 Notes JSON (`notes.schema.json`)

`{version, take_id, instrument, part_name, gm_program, bpm, time_signature, keyscale, key_source, start_bar, start_beat_offset, single_line, played:[{start_s, end_s, pitch, velocity, bend_cents?}], notation:{divisions, swing, staves, measures:[{number, grid_per_beat[], events:[{voice, staff, onset_div, duration_div, pitches[], rest, tie_start, tie_stop, tuplet}]}]}, stats:{note_count, pitch_min, pitch_max, polyphony_max, notes_per_second}}`. Times in seconds are relative to the take's start. The plugin parses it with the shared codec (fuzzed, T10).

### 8.11 Key estimation (F-19, task P4.6)

The song's key comes from Sideman's own estimator, not from the model's listening. It runs in the engine as the first
phase of `audio.analyze` and needs no model files, so it also works before the engine files are downloaded.

**Input.** The captured song (`song.wav`, 48 kHz, mixed to mono, at most 240 s) and, after *Grab from project* in
REAPER, the MIDI notes of the grabbed tracks in the section (`notes.json`, §8.5).

**Audio chroma.**

1. Resample to 22 050 Hz (r8brain, F-09).
2. Short-time spectrum with Signalsmith Linear (§7): Hann window of 8 192 samples (≈ 372 ms), hop 2 048 (≈ 93 ms).
3. Harmonic–percussive separation by median filtering (17 frames across time, 17 bins across frequency, soft masks with
   power 2); only the harmonic part goes on, so drums and percussion do not blur the pitch content.
4. Tuning: spectral peaks between 100 and 2 000 Hz (parabolic interpolation) give their deviation from equal temperament
   at A4 = 440 Hz; the magnitude-weighted circular mean of the deviations (within ±50 cents) sets the reference pitch.
5. Harmonic pitch-class profile per frame: every peak between 55 and 5 000 Hz adds to the pitch classes of its
   fundamental candidates f/h for h = 1…8 with weight 0.6^(h−1), spread over ±2/3 of a semitone with a cos² window;
   each frame is normalised to its maximum. Frames whose harmonic energy is more than 40 dB below the loudest frame are
   skipped. A second, bass profile uses only peaks between 50 and 250 Hz without harmonic summation.
6. The song's profile is the mean of the frame profiles (the bass profile likewise), each normalised to unit length.

**MIDI notes.** Each note adds its duration × velocity to its pitch class (bass profile: notes below MIDI 52). The audio
and note profiles are combined as `(1 − a) · audio + a · notes` with `a = min(0.7, seconds covered by notes / section
length)`, so a project built from MIDI parts is read almost exactly, and audio-only songs are unaffected.

**Matching.** `sideman-notation` holds the key-profile matcher (also used by P8.4 for a take's notes): 24 templates,
major and minor rotated to every tonic, from published profile sets. P4.6 evaluates Krumhansl–Kessler (1982), Temperley
(2007) and Albrecht–Shanahan (2013) and keeps the best on the development data (ADR). The score of a key is the
Pearson correlation of the song's profile with its template, plus `w ·` the correlation of the bass profile with a
tonic-and-fifth template (`w` chosen on the development data). Modal music maps to the closest major or minor key,
which is the set the generator supports (§4).

**Output.** `{keyscale, confidence, alternatives, tuning_cents, source}`: the best key in the request form of §6.7
("F# minor"), the next two keys with their scores, the tuning offset, and `source` "audio" or "audio+notes".
Confidence is the margin between the best and the second-best score, normalised to 0–1. Below a threshold `τ`, chosen
in P4.6 so that at least 90 % of the keys reported above it are exactly right on the evaluation data, `keyscale` is
null and the key chip shows "Key ?"; what the request then carries is the policy of §6.7, measured in P5.6. A key the
user chooses always wins.

**Key timeline and songs that change key.** The same frame profiles are scored in windows of 4 bars (from the host's
tempo and metre at the song's start; 8 s when they are unknown) moved by 1 bar. A Viterbi path over the 24 keys, with a
penalty for changing key chosen so that a change needs at least 4 bars of support, gives `segments` (start, end, key,
confidence). The global `keyscale` is the key that covers most of the section. When it covers less than 80 % of the
section, `changes_key` is true: the key chip shows the main key with the key-change mark and its tooltip lists the
segments and suggests generating each part in its own key by selecting it in the DAW (UX_SPEC §6.5). The generator
accepts one key per request (§4); whether a section that changes key is sent with its main key, without a key, or
generated segment by segment with lego regions (`repainting_start`/`repainting_end`), each with its own key, is decided
by measurement in P5.6 (ADR). Notes and scores write key-signature changes where a take's own notes change key
(§8.10, P8.4).

**Targets** (P4.6; integer and floating-point results are deterministic on one machine, tests compare keys, not floats):

| Data | Measure | Target |
| --- | --- | --- |
| Synthetic signals generated in the tests: progressions (I–IV–V–I; i–iv–V–i with the raised seventh) in all 24 keys, harmonic tones, tuning offsets up to ±40 cents, with and without drum hits and noise at 6 dB SNR | exact key | 24 of 24 for every variant |
| The 24 fixture songs (`fixtures/songs/`) | exact key; MIREX weighted score (1 exact, 0.5 fifth, 0.3 relative, 0.2 parallel) | regression check at the level reached in P4.6 (16 of 24 exact, MIREX 0.75; ADR-048): several fixtures are labelled by their first chord and their own notes name the relative key, so the real recordings below are the gate |
| Real recordings with keys labelled by the owner (at least 30, §10.3) | MIREX weighted score; exact among keys reported (confidence ≥ `τ`); share reported | ≥ 0.80; ≥ 90 %; ≥ 70 % |
| Synthetic signals that change key (8 bars in one key, then 8 bars in another, for pairs a semitone, a fifth and a third apart; with drums) | segments | both keys exact, boundary within 1 bar, no third segment |
| The 24 fixture songs (one key each) | spurious key changes | ≥ 22 of 24 reported as one segment, `changes_key` false |
| A 60 s song on one core of the CI Linux runner | time | ≤ 250 ms (≤ 1 s for 240 s) |

---

## 9. Repository and build configuration

### 9.1 Layout

```text
sideman/
├─ CMakeLists.txt · CMakePresets.json · .clang-format · .clang-tidy · .gitignore · .gitattributes
├─ cmake/ Product.cmake · Dependencies.cmake · CompilerWarnings.cmake · EmbedEngine.cmake · Packaging.cmake
├─ external/ JUCE · acestep.cpp · melatonin_blur · signalsmith-stretch · signalsmith-linear · r8brain-free-src · Catch2 · clap-juce-extensions
├─ design/ UX_SPEC.md · tokens.json · fonts/ · icons/ · prototype/ · reference/ · baselines/
├─ engine/
│  ├─ src/ app/ http/ (schemas/) jobs/ models/ ace/ audio/ (incl. key estimator) prompts/ transcribe/
│  ├─ prompts/ templates.json · vocabulary.json · guidance.json · schema/
│  ├─ models/manifest.json
│  ├─ transcribe/ basic_pitch.weights · instrument_profiles.json
│  └─ tests/ (data/basic_pitch/: reference vectors from P8.1; data/prompts/: check corpus)
├─ notation/ src/ (notes JSON codec, quantiser, notation model, key-profile matcher and key estimation, MIDI and MusicXML writers) · tests/
├─ plugins/
│  ├─ common/ EngineClient · EngineLauncher · HostContext · ReaperBridge · TakeStore · StateCodec · Fifo
│  ├─ sideman/ SidemanProcessor · SidemanEditor · SidemanCore · CaptureRecorder · ProjectGrabber · TakePlayer
│  │           ui/ (components, DesignTokens.h [generated], Strings.h, Motion.h)
│  └─ tests/ (host-load test executable, core E2E, visual tests)
├─ tools/
│  ├─ dev/check_prereqs.sh
│  ├─ models/make_manifest.py · fetch_models.py
│  ├─ fixtures/compose_fixtures.py · render_fixtures.py · record_captions.py
│  ├─ analysis/evaluate_keys.py
│  ├─ prompts/evaluate.py
│  ├─ transcribe/make_reference.py · requirements.lock
│  ├─ licenses/notices.yaml · generate_notices.py
│  ├─ design/generate_tokens.py · export_reference.py
│  ├─ ci/check_no_placeholders.py · verify_pins.py · run_pluginval.py · visual_diff.py
│  │      validate_musicxml.py · check_smf.py · musescore_smoke.sh · check_ui_terms.py · run_clap_validator.py
│  └─ reaper/acceptance/*.lua · run_acceptance.sh
├─ fixtures/ songs/ (mixes, stems, note lists + owner recordings) · captions/<arranger>/ (recorded understand outputs) · FIXTURES_LICENSES.md
├─ installers/ windows/sideman.iss · macos/ (pkg scripts, readme) · linux/install.sh
├─ docs/ DEVELOPMENT_PLAN.md · PROGRESS.md · DECISIONS.md · ARCHITECTURE.md · API.md · USER_GUIDE.md · DAW_SETUP.md
│        TROUBLESHOOTING.md · THIRD_PARTY_NOTICES.md · RELEASING.md · prompts/EVALUATION.md · notes/EVALUATION.md
│        analysis/KEY_EVALUATION.md
│        ux/USABILITY.md
├─ .claude/rules/ realtime.md · engine.md · ui.md · notation.md
├─ .github/workflows/ ci.yml · nightly.yml · weekly.yml · release.yml · transcribe-reference.yml
└─ CLAUDE.md · LICENSE · CONTRIBUTING.md · README.md · CHANGELOG.md
```

### 9.2 Targets and compile definitions

| Target | Kind | Key settings |
| --- | --- | --- |
| `sideman-engine` | `juce_add_console_app` + `acestep-core` + `sideman-notation`; Basic Pitch weights via `juce_add_binary_data` | `JUCE_USE_CURL=1`, `JUCE_LOAD_CURL_SYMBOLS_LAZILY=1` (engine still starts without libcurl; downloads then report a clear error), `JUCE_WEB_BROWSER=0` |
| `sideman-common` | static library | no GUI types in `EngineClient`/`HostContext` maths |
| `sideman-notation` | static library (`notation/`) | `juce_core` + `juce_audio_basics`; no GUI, no ggml; linked by `sideman-engine` (quantiser, JSON) and `Sideman` (JSON, MIDI and MusicXML writers); never called from the audio thread |
| `Sideman` | `juce_add_plugin` | `FORMATS VST3 AU`, `COMPANY_NAME bass1st`, `BUNDLE_ID com.bass1st.sideman`, `PLUGIN_MANUFACTURER_CODE B1st`, `PLUGIN_CODE Sdmn`, `IS_SYNTH FALSE`, `NEEDS_MIDI_INPUT FALSE`, `VST3_CATEGORIES Fx`, `JUCE_USE_CURL=0`, `JUCE_WEB_BROWSER=0`, `JUCE_JACK=0`, `JUCE_VST3_CAN_REPLACE_VST2=0`, plugin installation only in dev presets; CLAP: `clap_juce_extensions_plugin(TARGET Sideman CLAP_ID com.bass1st.sideman CLAP_FEATURES audio-effect stereo mono)` → `Sideman_CLAP` (`Sideman.clap`; on Windows and Linux built into a `Sideman/` folder that mirrors the installed layout of §9.5) |
| `sideman-testhost` | console app (tests) | `JUCE_PLUGINHOST_VST3=1`, `JUCE_PLUGINHOST_AU=1` (macOS), `JUCE_JACK=0`, `JUCE_WEB_BROWSER=0`; hosts CLAP plugins through the CLAP C API (headers of the pinned CLAP SDK), because JUCE cannot host CLAP |
| `ace-understand` (from acestep.cpp) | dev tool, `SIDEMAN_BUILD_ACESTEP_TOOLS=ON` | used in P1.3 and fixture caption recording |

acestep.cpp is added with `add_subdirectory(... EXCLUDE_FROM_ALL)`; *verify* it builds as a subproject (paths relative to `CMAKE_CURRENT_SOURCE_DIR`) and record fixes as ADRs.

### 9.3 CMake presets (`CMakePresets.json`)

| Preset | Use |
| --- | --- |
| `dev-linux` | Ninja, Debug, Vulkan ON, ccache, copy plugins to `~/.vst3` and `~/.clap`, tests ON |
| `dev-linux-release` | As above, RelWithDebInfo (for listening and performance work) |
| `ci-linux` | Release, Vulkan ON (LunarG SDK `glslc`, §9.4), tests ON |
| `ci-windows` | Visual Studio 2026 generator, Release, Vulkan ON |
| `ci-macos-engine-arm64` / `ci-macos-engine-x86_64` | engine only, per architecture |
| `ci-macos-universal` | plugins + test host universal, engine taken from `SIDEMAN_ENGINE_PREBUILT_DIR` |
| `asan`, `tsan`, `coverage`, `fuzz` | Linux Clang variants |

Test labels (`ctest -L`): `unit`, `integration`, `realmodel`, `hostload`, `visual`, `fuzz`, `accuracy` (transcription accuracy on the full fixture corpus; a 6-stem subset also runs under `unit`).

### 9.4 Platform specifics

- **ggml:** `GGML_NATIVE=OFF` always. x86-64: `GGML_BACKEND_DL=ON` + `GGML_CPU_ALL_VARIANTS=ON` (runtime dispatch; ship all CPU variant libraries beside the engine). Windows/Linux: `GGML_VULKAN=ON`. macOS arm64: `GGML_METAL=ON`, `GGML_METAL_EMBED_LIBRARY=ON`, DL off. macOS x86_64: CPU only, DL off, baseline `x86-64-v2` (*verify*). Verified on 2026-12-18: acestep.cpp configures with `GGML_VULKAN=ON`, `GGML_BACKEND_DL=ON`, `GGML_CPU_ALL_VARIANTS=ON` using Ubuntu packages; **Ubuntu 24.04's `glslc` (2023.8) lacks several shader extensions** (NV coopmat2, integer dot product, bfloat16), so Linux release builds on `ubuntu-24.04` install the LunarG Vulkan SDK for a current `glslc`; Windows CI installs the LunarG SDK as well. The dev machine's `glslc` (2026.1) is current.
- **CMake 4.x:** all dependencies declare minimums ≥ 3.14, which CMake 4 accepts. If a future pin declares < 3.5, set `CMAKE_POLICY_VERSION_MINIMUM=3.5` for that subproject only (ADR).
- **macOS universal:** plugin with `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"`, deployment target 11.0 (JUCE 9's Apple Silicon minimum; raise to 12.0 by ADR if ggml Metal requires it); engine built twice and merged with `lipo -create`; every `.vst3`/`.component`/`.clap` ad-hoc signed (`codesign --force --deep --sign -`) and checked with `codesign --verify --deep --strict`; `auval` needs the component in `~/Library/Audio/Plug-Ins/Components` (restart `AudioComponentRegistrar` before validating).
- **Windows:** MSVC (VS 2026 on `windows-2025`); one CRT choice for all project libraries (*verify*); engine and DLLs in `Sideman.vst3\Contents\Resources\engine\x86_64-win\` and in `Sideman\Resources\engine\x86_64-win\` beside `Sideman\Sideman.clap`; long-path-aware manifest.
- **Linux:** release builds on `ubuntu-24.04` (glibc 2.39) run on 24.04+ including 26.04; `RPATH=$ORIGIN` for engine and backend libraries; tar.gz keeps the execute bit.

### 9.5 Bundle contents

```text
Sideman.vst3/Contents/<platform binary dir>/Sideman(.so|.vst3|binary)
Sideman.vst3/Contents/Resources/engine/<platform>/sideman-engine[.exe] + ggml backend libraries
Sideman.vst3/Contents/Resources/licenses/THIRD_PARTY_NOTICES.md
Sideman.component/Contents/Resources/engine/macos/… (AU, same engine)
Sideman.clap/Contents/Resources/engine/macos/… (CLAP on macOS, same engine)
Sideman/Sideman.clap + Sideman/Resources/engine/<platform>/… (CLAP on Windows and Linux: single-file plugin in its own folder)
```

---

## 10. Testing strategy (real tests only)

### 10.1 Principles

Real code with real inputs: fixture songs, real model weights, the real engine process, real HTTP, real files. **Forbidden:** mocks, fakes, stubbed responses, in-process engine replacements, monkey-patching, test-only branches in shipped code. **Allowed:** harnesses that drive real components (test host loading the built plugin; client calling the real engine); outputs recorded from the real engine committed as fixtures together with the producing script; fault injection through real OS conditions (killing the engine, read-only folders, a full RAM disk, truncated files, interrupted real downloads).

### 10.2 Tiers

| Tier | Scope | When |
| --- | --- | --- |
| T1 Unit | Engine modules (paths, manifest, scheduler, JSON, WAV I/O, aligner, stretcher, loudness vs EBU Tech 3341/3342 signals, key estimator on synthetic signals in all 24 keys and on the 24 fixture songs (§8.11), vocabulary mapping on recorded captions, ranking, slot filling, request assembly (§6.7), description check rules on the labelled corpus (§6.9); transcriber parity with the Basic Pitch reference per stage, note-event parity, 6-stem accuracy subset); notation library (quantiser and notation rules on composed note lists, key estimation, spelling, notes JSON codec, MIDI and MusicXML writers with round trips); common libs (state codec, position maths, FIFO, take store) | All OSes, every push (< 3 min) |
| T2 Engine integration | Real engine binary: every route, auth failures, path guard, concurrency, cancel, pause/resume, idle shutdown, crash recovery, interrupted-and-resumed real download of `vae-BF16.gguf`, `audio.transcribe` on fixture stems | Linux every push; all OSes nightly |
| T3 Real-model | `audio.analyze` on fixtures: non-empty caption and tags, and the key of the key phase equal to the estimator's T1 result (tempo and key are not taken from `understand`, §4); `audio.generate` lego 10 s (Q4_K_M base DiT, 0.6B LM, fixed seed): duration, non-silence, alignment < 20 ms, loudness ±1 LU, instrument dominance, bit-identical CPU reruns; `prompt.polish` non-empty; `audio.fit_tempo` tempo within 0.2 %; `audio.transcribe` on generated takes of every pitched instrument (valid JSON, notes inside the instrument range, 0.2–16 notes/s, MusicXML passes the schema) | Linux nightly (models cached); macOS arm64 (Metal) and Windows (CPU) weekly |
| T3a Accuracy (`accuracy` label) | Transcription: every fixture stem's note-level F1 (pitch exact, onset ±50 ms, offsets ignored, one-to-one matching as in `mir_eval`) ≥ the Python reference's F1 on the same stem − 0.01; results written to `build/notes-accuracy.json`. Key estimation: the owner's labelled recordings meet the targets of §8.11; results written to `build/key-accuracy.json` | Linux nightly; all OSes weekly |
| T4 Binary validation | pluginval strictness 10 (VST3 all OSes; AU macOS) + `auval`; clap-validator 0.4.1 (CLAP all OSes): no failures, and no warnings except those accepted by ADR (ADR-029) | All OSes every push; x86_64 on `macos-15-intel` |
| T5 Host-load | `sideman-testhost` loads the built VST3 (and AU on macOS, and CLAP through the CLAP C API), configures layouts incl. sidechain, runs 60 s of transport with loops, jumps, tempo changes and offline-render mode; sample-accurate playback; state save/restore; allocation tracker on the audio thread | All OSes every push |
| T6 Core E2E | `SidemanCore` with the real engine: listen → analyse → suggest → generate → align → play → persist | Linux nightly |
| T7 Visual regression | Offscreen renders of every §5.4 state at 100 %/200 %, dark/light, vs approved baselines (`design/baselines/<os>/`), perceptual diff fails above 0.5 % changed pixels; animation values checked by stepping the animator clock; tooltip coverage (every interactive component in every state has a catalogue entry and an accessible description). Baselines are produced by CI (`ci-linux` under Xvfb, macOS, Windows runners); local runs print diffs for information | All OSes every push |
| T8 REAPER acceptance | `tools/reaper/run_acceptance.sh` drives REAPER (`$SIDEMAN_REAPER_BIN`) with Lua scripts: build a project from fixtures, insert Sideman (VST3, and CLAP once ReaperBridge's CLAP route exists, P6.2), Grab from project, generate (Draft), Place on track, verify item and media file location, Place notes on new track (track below, item at the take's start, note count equals the notes JSON, one undo step), save, reopen | Owner's Ubuntu machine per phase from Phase 7 and per release candidate |
| T9 Usability and DAW matrix | §5.9 sessions; Appendix E | Phase 10; each release candidate |
| T10 Fuzz | libFuzzer: GGUF header parser, WAV reader, HTTP JSON parsing, state codec, notes JSON codec | Linux nightly, 10 min each |

### 10.3 Fixtures

- `tools/fixtures/compose_fixtures.py` (this project's own work) writes MIDI songs for the 12 genre families with known tempo, metre and key (drums, bass, keys, guitar/pads in various combinations, including sparse two-instrument songs; across the corpus at least one line for every pitched track, a swing-feel jazz piece, a 6/8 piece and a piece starting mid-bar); `render_fixtures.py` renders them with FluidSynth and FluidR3_GM (MIT) to 48 kHz WAV, both as the **mix** and as one **stem per instrument**. Ground truth stored as JSON beside each song: tempo, key, metre, instruments, and the **note list per stem** (pitch, onset, offset, velocity in seconds), which is the reference for transcription accuracy.
- **Basic Pitch reference vectors** (`engine/tests/data/basic_pitch/`): produced by `transcribe-reference.yml` (P8.1): for every fixture stem the reference note events and their F1 against ground truth; for 8 stems also the resampled input, every front-end stage and the three activation maps.
- **Owner recordings:** 6–10 short real recordings (e.g. bass and guitar loops, a full-band excerpt) provided by the owner and licensed to the project; used for aligner, stretch and analysis realism. The agent asks for them in P0.6. For key estimation (P4.6) the owner labels the key of each full-band recording, and the set grows to at least 30 recordings with a labelled key (songs or excerpts of 30–90 s; the owner decides which may be committed; the others stay on the owner's machine and are evaluated there).
- `fixtures/captions/`: real `understand` outputs recorded with `ace-understand` (P1.3) and later with the engine, regenerated and diffed weekly.

### 10.4 Performance budgets

`processBlock` ≤ 5 % of block time at 48 kHz/64 samples (slowest CI runner); plugin memory excluding takes ≤ 80 MB; engine idle without models ≤ 150 MB; `prompts/suggest` ≤ 50 ms; `prompts/check` ≤ 20 ms (hint line updates within 350 ms of the last keystroke); editor open-to-first-frame ≤ 250 ms; animation frame time ≤ 8 ms on macOS/Windows (CI runners as proxy until real machines are available); transcription ≥ 10× real time on one core of the CI Linux runner (a 3-minute take in ≤ 18 s); key estimation ≤ 250 ms for 60 s of song on one core of the CI Linux runner; writing a take's MIDI or MusicXML ≤ 50 ms; notes preview draw ≤ 2 ms per frame. If a budget is unattainable after profiling, stop and ask the owner (ADR); never relax silently.

### 10.5 Coverage

≥ 80 % line coverage for `engine/src`, `notation/src` and `plugins/common` (llvm-cov, Linux); exceptions need an ADR.

### 10.6 CI gates (required for merge to `main`)

Builds on all OSes; T1, T4, T5, T7 on all OSes; T2 on Linux; clang-format; clang-tidy; ASan+UBSan and TSan jobs; coverage; `verify_pins.py`; generated-file checks (`DesignTokens.h`, `THIRD_PARTY_NOTICES.md` up to date); `check_ui_terms.py` (§5.8: case-insensitive word-boundary scan of Strings.h, user-visible fields of `engine/prompts/*.json` and the manifest's display names, installer texts and the user documents of §14 for model, library and technique names, e.g. `ace-step`, `acestep`, `\bACE\b`, `stepfun`, `qwen`, `gguf`, `\bDiT\b`, `\bLM\b`, `\bLLM\b`, `\bVAE\b`, `lego`, `basic pitch`, `spotify`, `onnx`, `ggml`, `vulkan`, `cuda`, `hugging ?face`, `diffusion`, `tokens?`, `lora`, `chain-of-thought`, `\bJUCE\b`; list kept in the script); score and MIDI checks on the files written by the notation tests (`validate_musicxml.py`: `xmllint` against the pinned MusicXML 4.0 XSD; `check_smf.py`: independent standard-library SMF parser); `check_no_placeholders.py`: case-insensitive word-boundary regex `\b(TODO|FIXME|XXX|HACK|stub|stubs|stubbed|mock|mocks|mocked|fake|fakes|placeholder|unimplemented|lorem)\b` and the phrase `not implemented`, over `engine/`, `notation/`, `plugins/`, `installers/`, `cmake/`, `tools/` (excluding `external/`, licence texts and this rule's own definition file).

---

## 11. CI/CD workflows

- **`ci.yml`** (push, pull request): jobs `linux` (`ubuntu-24.04`), `windows` (`windows-2025`), `macos` (`macos-26`: two engine slices, lipo, universal plugin, ad-hoc signing) → build → T1, T4, T5, T7 → Linux also T2, score and MIDI checks (XSD cached with `actions/cache`), sanitizers, coverage, lint, pins, placeholder scan → artifacts (7 days). Follow-ups: `macos-15-intel` runs pluginval/auval/clap-validator + T1 on the x86_64 slice; `ubuntu-26.04` runs pluginval, clap-validator + T5 on the Linux artifact.
- **`nightly.yml`** (02:17 UTC): T2 all OSes; T3 Linux with `actions/cache` for models (`SIDEMAN_MODELS_DIR`); T3a Linux; T6; T10; `musescore_smoke.sh` (pinned MuseScore Studio AppImage run with `--appimage-extract-and-run` and `QT_QPA_PLATFORM=offscreen` under Xvfb; converts every test-written `.musicxml` to PDF and fails on a non-zero exit or an empty PDF; *verify* the headless invocation, ADR).
- **`weekly.yml`**: T3 on macOS arm64 and Windows; T3a on all OSes; caption fixture regeneration diff; manifest check (pinned files still downloadable, sizes/hashes match); dependency update report (summary only).
- **`transcribe-reference.yml`** (manual, `workflow_dispatch`): `ubuntu-24.04`, Python 3.11, `pip install -r tools/transcribe/requirements.lock`, `make_reference.py` → uploads the weights file and reference vectors as an artifact; the agent commits them with the run URL (P8.1). Re-run only when the Basic Pitch pin changes.
- **`release.yml`** (tag `v*.*.*`, `permissions: contents: write`): full matrix → `Sideman-<ver>-windows-x64-setup.exe` (Inno Setup → `%CommonProgramFiles%\VST3` and `%CommonProgramFiles%\CLAP\Sideman`) + zip; `Sideman-<ver>-macos-universal.pkg` (→ `/Library/Audio/Plug-Ins/VST3`, `/Library/Audio/Plug-Ins/Components`, `/Library/Audio/Plug-Ins/CLAP`) + zip; `Sideman-<ver>-linux-x86_64.tar.gz` + `install.sh` (`--user` → `~/.vst3` and `~/.clap/Sideman`, `--system` → `/usr/lib/vst3` and `/usr/lib/clap/Sideman`, `--uninstall`); `SHA256SUMS.txt`; notices; notes from `CHANGELOG.md` → `gh release create` (pre-release for `-rc` tags). No signing secrets are needed for 1.0.
- **Branch protection** (owner, P0.8): `main` keeps a linear history and refuses force pushes; it accepts the direct pushes of ADR-023, and `ci.yml` runs on every push.

---

## 12. Phases and tasks

Task format: **ID Title (size)** — deliverables; notes; *Tests*; *Accept*. Sizes: S ≈ ½ day, M ≈ 1–2 days, L ≈ 3–5 days of agent work plus owner review. `docs/PROGRESS.md` lists every ID (Appendix G).

### Phase 0: Bootstrap, fixtures, manifest, CI (L)

- **P0.1 Repository, licence and agent files (S).** Layout skeleton (§9.1); `LICENSE` (proprietary: "Copyright (c) 2026 bass1st. All rights reserved." with source-visibility note); `CONTRIBUTING.md` (no outside contributions); `README.md`; `CLAUDE.md` and `.claude/rules/*` (Appendix F); `docs/PROGRESS.md` (Appendix G); `docs/DECISIONS.md` with ADR-001…ADR-017 for F-01…F-17; owner accepts the JUCE 9 EULA (Starter) and the date is recorded (ADR). *Accept:* files committed.
- **P0.2 Submodules and pins (S).** Add all submodules at the pins in §7 (`acestep.cpp` recursive); `tools/ci/verify_pins.py` fails when a submodule is not at its recorded commit. *Accept:* `git clone --recursive` works; pins verified.
- **P0.3 Prerequisite checker (S).** `tools/dev/check_prereqs.sh` checks every §1 item (commands, versions, packages via `dpkg -s`, Vulkan devices, disk space, `SIDEMAN_REAPER_BIN`) and prints exact install commands for anything missing. *Tests:* shellcheck clean; run on the dev machine. *Accept:* passes on the owner's machine.
- **P0.4 CMake skeleton and presets (M).** `Product.cmake` (Project card values, version from `git describe`), presets (§9.3), warnings, targets (§9.2), acestep.cpp as subproject with `acestep-core` and optional `ace-understand`. *Accept:* `cmake --preset dev-linux && cmake --build --preset dev-linux` succeeds.
- **P0.5 Minimal real functionality (M).** Engine: `--version`, paths (§8.9), rotating logs, lock + discovery, `GET /v1/health` with auth, idle shutdown. Common: `EngineLauncher`, `EngineClient` (launch, discover, health). Plugin: bus layouts (§8.2), parameters, pass-through with `songMonitor`, minimal editor showing engine status and *Restart engine*, versioned state. Test host target. *Tests:* T1 paths/discovery/auth; T2 health, auth failure, second-instance exit, idle shutdown; T4; T5 load + bit-exact pass-through. *Accept:* loads in REAPER on Ubuntu and shows "Engine ready".
- **P0.6 Fixture corpus (M).** `compose_fixtures.py` + `render_fixtures.py` (§10.3) producing ≥ 24 songs (two per genre family) as mixes and per-instrument stems, with ground truth including per-stem note lists; owner recordings requested and added with licence statement in `FIXTURES_LICENSES.md`. *Tests:* T1 verifies ground-truth files and audio properties. *Accept:* corpus committed (audio via Git LFS if the total exceeds 200 MB; ADR).
- **P0.7 Model manifest and fetch tool (S).** `make_manifest.py` reads the repository's current commit (`/api/models/Serveurperso/ACE-Step-1.5-GGUF` → `sha`) and file sizes/SHA-256 (`/tree/<commit>`, `lfs.oid`) without downloading, for the sets: `ace-core` (VAE BF16, text encoder Q8_0), `ace-lm-0.6B` and `ace-lm-1.7B` (Q8_0), `ace-dit-base-Q4_K_M`, `ace-dit-base-Q8_0`, `ace-dit-turbo-Q4_K_M`, `ace-dit-turbo-Q8_0`; writes `engine/models/manifest.json` (set IDs, user-facing `display_name`: *Core* for `ace-core`, *Arranger* for the LM sets, *Performer* for the base DiT sets, *Sketch performer* for the turbo DiT sets, plus internal descriptions, licence, `used_by`, files with pinned URLs `https://huggingface.co/Serveurperso/ACE-Step-1.5-GGUF/resolve/<commit>/<file>`, size, sha256). `fetch_models.py --set … [--dir …]` downloads with resume and verifies hashes (used by developers and CI before the engine downloader exists). *Tests:* T1 manifest schema and non-empty size/hash check; T2-style real fetch of `ace-core` in CI. *Accept:* manifest committed; `fetch_models.py --set ace-core` succeeds locally.
- **P0.8 CI (M).** `ci.yml` (§11) with all jobs, LunarG SDK steps, lipo, ad-hoc signing, Intel job, artifacts, gates; owner enables branch protection (§11). *Accept:* green on all OSes. Hands-on checks on real macOS/Windows machines are tracked as "pending owner check" until P9.5 at the latest.
- **P0.9 CLAP format (M).** F-18 and §8.2–§8.4, §9: `external/clap-juce-extensions` submodule at the §7 pins (recursive) and in `verify_pins.py`; `clap_juce_extensions_plugin(...)` on the `Sideman` target with values from `cmake/Product.cmake` (CLAP ID = bundle ID); `SidemanProcessor` derives from `clap_juce_extensions::clap_properties` and `clap_juce_audio_processor_capabilities`; `EmbedEngine.cmake` embeds the engine in the CLAP layouts of §9.5 and the dev presets install to `~/.clap/Sideman/`; `SidemanCore::bundledEngineExecutable()` follows the rule of §8.3; `tools/ci/run_clap_validator.py` (temporary storage folders, stops the engines it starts); `check_prereqs.sh` checks clap-validator 0.4.1; `sideman-testhost` gains a CLAP path on the CLAP C API (audio ports including "Song", bit-exact pass-through, song monitor, state round trip, editor starts the engine); CI jobs of §11; `THIRD_PARTY_NOTICES` entries. clap-validator's denormal test warned in the 2026-12-21 evaluation (3–6× slower processing of denormals, also in RelWithDebInfo): find where the time goes and fix it in Sideman, or upstream in the wrapper (ADR). *Tests:* T4 clap-validator, T5 CLAP. *Accept:* clap-validator reports no failures on all OSes and no warnings except those accepted in ADR-029; T5 CLAP passes; loads in REAPER on Ubuntu as "CLAP: Sideman (bass1st)" and shows "Engine ready".

### Phase 1: UX and visual design (L)

- **P1.1 UX spec (M):** `design/UX_SPEC.md` covering §5 in full detail: every flow (first run, three Listen paths, Describe, Generate, Takes, Place, Fit to tempo, notes: ♪ chip, preview, MIDI drag, exports, *Place notes on new track*, errors, settings), every state of §5.4 with final copy, the prompt guidance of §6.8–§6.9 (balance dots, chip menus, check line, guide, more options, tour) and the complete tooltip catalogue with final copy (from Appendix J), keyboard map, accessibility notes, host-specific variations (REAPER vs others). All copy follows §5.8.
- **P1.2 Tokens and assets (S):** `design/tokens.json` (both themes, elevation, radii, spacing, type, motion), `tools/design/generate_tokens.py` → `DesignTokens.h` (CI checks it is up to date); Inter font files and Lucide icon subset with licences.
- **P1.3 Clickable prototype (M):** `design/prototype/` (plain HTML/CSS/JS, opened locally with `python3 -m http.server`), not shipped: main screen, all states, suggestion carousel, description guidance (balance dots, chip menus, check line, guide slide-over, more options), tooltips, the three-step tour, takes tray with the ♪ chip and notes preview, drag interactions, motion timings, using real copy and real captions recorded by running `ace-understand` (models from `fetch_models.py`) on the fixture songs (stored in `fixtures/captions/`).
- **P1.4 Owner review (S):** iterate until approved; approval recorded as an ADR; reference screenshots exported per state into `design/reference/`.

### Phase 2: Engine core (L)

- **P2.1 Job system (M):** state machine, progress, cancel, pause/resume (downloads), heavy/light workers, long-polling, partial results published when a phase ends (the key phase of `audio.analyze`, §6.4), per-type validation against JSON Schemas. *Tests:* T1 (TSan), T2.
- **P2.2 Hardware probe and tiers (M):** CPU features, RAM, GPU devices (type, VRAM) via ggml device APIs; tier selection (§8.7); `GET /v1/system`; settings persistence; timings store. *Tests:* T1 on real probe snapshots recorded from each CI runner and the dev machine; T2.
- **P2.3 Model manager and downloader (M):** embedded manifest; HTTPS via `juce::URL` with range resume, `.part`, SHA-256 verify, atomic rename, pause/resume, progress, free-space check, macOS backup exclusion; `GET /v1/models`, `POST /v1/models/download`. *Tests:* T2 interrupted-and-resumed real download of `vae-BF16.gguf`; corruption detection by truncating the real file; insufficient space on a real small RAM disk (Linux CI).
- **P2.4 Cache and file contract (S):** layout, path guard, size-limited LRU cleanup that never touches kept takes or exports. *Tests:* T1 traversal and symlink escapes; T2.

### Phase 3: ACE-Step integration (L)

- **P3.1 Build integration (M):** `acestep-core` + ggml per §9.4 on all OSes; backend libraries embedded; device selection. *Accept:* `/v1/health` lists CPU everywhere, Vulkan on Windows/Linux where available, Metal on macOS arm64.
- **P3.2 AceAdapter (L):** owns the `ModelStore`; mirrors `tools/ace-server.cpp` in-process for `lego`, `text2music`, `extract`, `understand` and LM text modes; cancellation; phase progress (LM tokens, DiT steps, VAE tiles) with measured timings; latents cache keyed by `analysis_id`; LRU integration. *Tests:* T3.
- **P3.3 Jobs (M):** `audio.analyze` (the listen phase: caption, latents; tags added in P5.3; the key phase is P4.6), `audio.generate` (request assembly exactly as §6.7: duration 10–240 s, steps 8–64, track in the allowed list, BPM mapping into 30–300, metre-to-numerator mapping, keyscale format, instrumental lyrics and language, caption verbatim; modes `lego`, `text_then_extract`; takes 1–3 with seeds `seed, seed+1, …`; latent reuse). *Tests:* T1 request assembly for every mapping row of §6.7; T2 validation; T3.

### Phase 4: Audio post-processing (M)

- **P4.1 Resampler (S):** r8brain, 44.1/48/88.2/96/192 kHz. *Tests:* T1 sine-sweep ripple and aliasing thresholds.
- **P4.2 Onset envelope and aligner (M):** spectral flux, ±250 ms cross-correlation, sub-sample refinement. *Tests:* T1 on real recordings shifted by known offsets (≤ 5 ms error).
- **P4.3 Tempo check and stretch (S):** Signalsmith; `audio.fit_tempo` job. *Tests:* T1 loops stretched ±3 % land within 0.2 %; T3 fit_tempo.
- **P4.4 Loudness (S):** BS.1770-4 integrated + true peak. *Tests:* T1 EBU conformance signals.
- **P4.5 Wiring (S):** post-processing in `audio.generate` with result metadata.
- **P4.6 Key estimator (M):** §8.11. `notation/`: the key-profile matcher (24 templates from the candidate profile sets, correlation, bass term, confidence, alternatives), shared with P8.4. `engine/src/audio/`: resampling, short-time spectrum, harmonic–percussive separation, tuning, harmonic and bass pitch-class profiles, MIDI-note profile and combination; the key phase of `audio.analyze` with the partial result (P2.1) and the result schema of §6.4 and Appendix D; runs without model files; `sideman-engine --estimate-key <wav> [--notes <json>]` prints the result as JSON. Evaluation tool `tools/analysis/evaluate_keys.py` (standard library; runs that command on a folder of WAV files with a key list and writes a per-song table, exact-key count, MIREX weighted score and coverage at `τ`); choose the profile set and `w` on the synthetic signals and the fixture songs; choose `τ` on the owner's labelled recordings by leave-one-out (each song is scored with the `τ` chosen on the other songs), so the reported numbers stay held-out (results in `docs/analysis/KEY_EVALUATION.md`, ADR). *Tests:* T1 synthetic signals in all 24 keys (tuning offsets, drums, noise), synthetic key changes (segments), the fixture songs (one segment each), silence and noise-only input (null key), MIDI-only and audio+notes inputs, the performance budget of §10.4; T2 `audio.analyze` without model files ends after the key phase; T3a on the owner's recordings. *Accept:* the targets of §8.11 are met; the owner listens to five songs where Sideman reports "Key ?" or a key other than the label and agrees with the behaviour.

### Phase 5: Prompt intelligence (L)

- **P5.1 Vocabulary (M):** `vocabulary.json` + schema from recorded real captions and the model documentation's examples: every term tagged with its dimension (sound, playing, feel, style, shape) and instruments, synonyms, relation phrases, opposite pairs, per-instrument chip vocabulary seeded from Appendix J.2, and the `gm_programs` keyword table used for notes (§8.10.4). *Tests:* T1 mapping on ≥ 100 recorded captions; `check_ui_terms.py` on user-visible fields.
- **P5.2 Template library (L):** `templates.json` + schema (Appendix C). *Tests:* schema, slots fillable, chip alternatives valid, no duplicate captions.
- **P5.3 Ranking and filling (M):** `POST /v1/prompts/suggest`, tags in `audio.analyze`; deterministic ordering. *Tests:* T1 ranking expectations (e.g. a drums+keys funk song ranks bass "locked groove" first), ≤ 50 ms.
- **P5.4 Polish (S):** `prompt.polish` (*verify* LM mode; ADR). *Tests:* T3.
- **P5.5 Description check and guide content (M):** `guidance.json` + schema (rules G1–G8, per-instrument guide content and ghost text, §6.8–§6.9); `POST /v1/prompts/check`, `GET /v1/prompts/guide`; *Polish* output re-checked. *Tests:* T1 on a labelled corpus of ≥ 200 descriptions (`engine/tests/data/prompts/check_corpus.json`: expected hints and coverage per description, including relation-phrase exemptions); zero hints on every shipped template; ≤ 20 ms per check; `check_ui_terms.py` clean.
- **P5.6 Generation settings study (M):** §6.11 with `tools/prompts/evaluate.py --study settings`. *Accept:* ADR with measurements fixing `guidance_scale`, `lm_temperature`, `use_cot_caption`, the ", instrumental" suffix, the metre mapping, the key policies (unsure estimate; song that changes key) and which of *Follow description*, *Variation*, *Avoid*, "+ Shape" and rule G8 ship; §6.7 values filled in by owner-approved plan update.
- **P5.7 Evaluation round 1 (M):** §6.6 with the settings from P5.6; rewrite or drop failing templates. *Accept:* every shipped template meets the bar; `docs/prompts/EVALUATION.md` published.

### Phase 6: Plugin foundation (L) — requires Phase 1 approval

- **P6.1 HostContext (S):** unified host position, conversions, REAPER tempo map. *Tests:* T1 on tempo maps recorded from fixture REAPER projects.
- **P6.2 ReaperBridge (M):** `IReaperHostApplication` via `VST3ClientExtensions::setIHostApplication`; functions resolved by name (Appendix B) with soft failure; `getReaperParent(1)` track, `(3)` project; message thread only; undo blocks; AudioAccessor reading; MIDI notes of the grabbed tracks' MIDI items within the section, positioned through the tempo map, for the key estimator (§8.5, §8.11); project media path. AU in REAPER: *verify* API access and record the available feature set. CLAP in REAPER: the API through `getExtension("cockos.reaper_extension")` (`reaper_plugin_info_t::GetFunc`) and track/project through `clap_get_reaper_context(host, 1 | 3)` (Appendix B). This needs the plugin's `clap_host` pointer, which clap-juce-extensions `cacbc07` does not expose (verified 2026-12-21): contribute an accessor upstream and pin the merged commit; if it is not merged by P6.2, the owner forks the repository and the pin names the fork's commit (ADR). Until then the CLAP version in REAPER works like other hosts (no Grab/Place) and the UI offers what that host supports. *Tests:* T8 scripts for the bridge functions (VST3; CLAP once available).
- **P6.3 EngineClient hardening (S):** back-off, relaunch, protocol negotiation, typed results, polling that survives editor close. *Tests:* T2 kill-mid-job → failure → relaunch → retry succeeds.
- **P6.4 TakeStore and StateCodec (M):** take metadata (UUID, file, SHA-256, start position, length, instrument, caption used, seed, quality, BPM at generation), promotion to kept takes, exports folder, optional embedding, versioned state with migrations, corrupt-state recovery. *Tests:* T1.
- **P6.5 UI kit (L):** tokens, typography, icons, buttons, chips, cards, carousel, segmented controls, progress ring + phase list, toast, banner, slide-over, glass panel (cached blur), shadows, waveform view (multi-resolution peaks), drag-and-drop infrastructure (§5.6), rich tooltip window (§6.8 item 10), coach-mark overlay, hint line with fix buttons, balance dots, searchable chip menu, `Motion.h` (juce_animation + token durations + reduce motion), OS reduce-motion detection on all three OSes, adaptive quality monitor, component gallery. *Tests:* T7 gallery in every state/theme against baselines approved by the owner in this task; animation clock-stepping; accessibility tree. *Accept:* owner approves the gallery against the Phase 1 design.

### Phase 7: Sideman features (L)

- **P7.1 First run and models (M):** welcome card, tier summary, download size and folder path, free-space check, progress with pause/resume, *Show in folder*, completion toast with path and size.
- **P7.2 Listen (M):** Grab from project (track picker, selection/loop/project rules, `notes.json` from ReaperBridge for the key estimator), Listen while playing (RT-safe capture, live waveform), drop audio (formats, position choice, invalid feedback). *Tests:* T5 capture accuracy; T8 grab.
- **P7.3 Song card (S):** waveform, range, chips (tempo/metre/key/style) with edit popovers, tempo-change warning, analysis skeletons; the key chip fills from the key phase's partial result, shows "Key ?" when the estimator reports no key (low confidence) and the key-change mark with its tooltip when the section changes key (§8.11).
- **P7.4 Describe (L):** instrument tiles; carousel bound to `/v1/prompts/suggest`; prompt editor with chips and text, per-instrument ghost text and 400-character limit; balance dots and dimension chip menus; description check line bound to `/v1/prompts/check` with one-click fixes and dismissal; ⓘ guide slide-over from `/v1/prompts/guide`; song-chip tips (key popover limited to major/minor, metre warning, tempo mapping); *More options* (only the controls P5.6 kept); Polish with diff/undo; duplicate as variation. *Tests:* T1 (`SidemanCore` builds the `audio.generate` parameters of Appendix D from every UI option and state), T7 (every guidance state).
- **P7.5 Generate (M):** quality and takes selectors; progress-ring morph and phase list; ETA; cancel; background continuation; badge when results arrive with the editor closed.
- **P7.6 Takes (M):** tray (mini waveform, instrument, caption used, quality), audition with/without song, A/B, reorder, delete with undo, details popover (description used, quality, options, seed), *Refine this take*, *Copy description*, drag-out (WAV at host rate to exports), *Place on track* (REAPER: copy into project media folder, insert item, undo block, confirmation animation), *Export audio…*, *Fit to new tempo*. *Tests:* T5, T7, T8.
- **P7.7 Settings and About (S):** Sound engine (components by display name, sizes, folder), Performance, Appearance, Help (*Show tips and hints*, guide, tour replay, user guide), About (version, *Open-source licences* opening the notices file in the system viewer, *Copy diagnostics*).
- **P7.8 Persistence (S):** reopening a project restores song, analysis, takes and playback. *Tests:* T5; T8 reopen.
- **P7.9 Tips, tooltips and tour (M):** the Appendix J catalogue (final copy from `UX_SPEC.md`) on every interactive control, tooltip behaviour of §6.8 item 10, *Show tips and hints* effects, three-step tour with replay. *Tests:* T7 tooltip coverage (walks the editor's component tree in every state and fails if an interactive component lacks a catalogue entry or an accessible description), T7 tooltip and tour renders, `check_ui_terms.py` clean.
- **P7.10 Design review (S):** owner compares with the approved prototype; fixes; final T7 baselines committed.

### Phase 8: Notes and score export (L)

Specification: §8.10. P8.1–P8.6 are engine and library work and may run before Phase 6 while Phase 1 approval is pending (§0.2).

- **P8.1 Reference data and weights (S):** `tools/transcribe/make_reference.py` + `requirements.lock` (Python 3.11; `basic-pitch[onnx]==0.4.0`, `onnx`, `onnxruntime`, `numpy`, all pinned) run by `transcribe-reference.yml` (§11): exports `engine/transcribe/basic_pitch.weights` (+ SHA-256) from `nmp.onnx` at the pinned basic-pitch commit, and writes reference data (§10.3): note events and F1 for every fixture stem, full stage-by-stage vectors for 8 of them. ADR recording the commit and checking every constant and default used in §8.10.3–§8.10.4. *Accept:* files committed with the producing workflow run linked.
- **P8.2 Transcriber (L):** §8.10.3 in `engine/src/transcribe/`. *Tests:* T1 parity per stage on all OSes (front-end stages max abs error ≤ 1e-4, activation maps ≤ 1e-3; confirmed or tightened by ADR after the first measurement); window stitching on inputs of 1 s, exactly one window and 3 minutes; cancellation between windows; speed budget (§10.4).
- **P8.3 Note events and instrument profiles (M):** §8.10.4, plus the C++ note-level metric (pitch exact, onset ±50 ms, offsets ignored, optimal one-to-one matching as in `mir_eval`). *Tests:* T1 note-event parity with the reference (≥ 99 % identical notes, onsets within ±1 frame); T3a (`accuracy`) F1 per stem ≥ reference F1 − 0.01; tuned profile values and per-instrument F1 recorded in an ADR.
- **P8.4 Quantiser and notation model (L):** §8.10.5 in `notation/` (grid choice, swing, project bar numbers and mid-bar starts, ties, beat rules, voices, staves and clefs, key estimation from the take's notes with the key-profile matcher of P4.6, key-signature changes where the notes change key for at least 4 bars, spelling). *Tests:* T1 on composed note lists covering every rule (straight, swing, triplets, 6/8, mid-bar start, ties across bar lines, two voices, grand-staff split, single-staff clef choice, all 24 keys including minor spelling, missing key); every measure's durations per voice sum to the measure length.
- **P8.5 Notes JSON and writers (M):** notes JSON codec and schema (§8.10.6), MIDI writer (§8.10.2, `juce::MidiFile`), MusicXML 4.0 writer (`juce::XmlElement` with the partwise DOCTYPE); `tools/ci/validate_musicxml.py`, `check_smf.py`, `musescore_smoke.sh` (all read the files the notation tests write to `<build>/test-output/notation/`). *Tests:* T1 round trips (MIDI re-read by JUCE and by `check_smf.py`; MusicXML re-read and compared with the notation model); schema validation in CI; nightly MuseScore smoke conversion; owner opens three exported scores in MuseScore Studio and checks clefs, keys and bar numbers (pending owner check until P8.8).
- **P8.6 `audio.transcribe` job (S):** route, JSON Schema, light worker with the thread pool, cancel, allowed roots (§8.6), output beside the take. *Tests:* T2 (validation, cancel, path guard, concurrent jobs); T3 on generated takes of every pitched instrument (§10.2).
- **P8.7 Notes in the plugin (M):** ♪ chip states and drag (§5.3–§5.6), piano-roll preview synced to playback, *Export MIDI…*, *Export score (MusicXML)…*, *Write out notes again*, Settings → Notes, automatic transcription after generation and after *Fit to new tempo*, REAPER *Place notes on new track* (Appendix B MIDI functions), StateCodec migration from state version 1 to 2 (notes status and file per take; kept takes carry their notes JSON). *Tests:* T5 (migration from a real version-1 state, restore), T7 (new states), T8 (Place notes).
- **P8.8 Notes evaluation (S):** the owner rates 10 generated takes per pitched instrument (MIDI on an instrument track in REAPER; score in MuseScore Studio, §1.8): "notes usable" 1–5. An instrument with a median below 3 has notes disabled in 1.0 (ADR; UI copy as for drums). Results in `docs/notes/EVALUATION.md`. *Accept:* owner sign-off.

### Phase 9: Packaging and release automation (M)

- **P9.1 Release workflow and installers (M):** §11 `release.yml`, Inno Setup script, pkgbuild/productbuild scripts, `install.sh`, version stamping, checksums, notices.
- **P9.2 macOS checks (S):** `lipo -info` on every Mach-O, signature verification, quarantine instructions (`xattr -dr com.apple.quarantine "<plugin path>"`; *Open Anyway* for the unsigned .pkg) in the package readme and README.
- **P9.3 Windows (S):** per-machine install; uninstaller asks before removing models and kept takes; SmartScreen note.
- **P9.4 Linux (S):** `install.sh` (user/system/uninstall; glibc ≥ 2.39 check; permissions).
- **P9.5 Pre-release (S):** `v0.9.0-rc.1`; owner installs on Ubuntu 26.04 (REAPER) and, when available, on macOS and Windows using only the release notes; all "pending owner check" items from P0.8 resolved.

### Phase 10: Hardening and UX polish (L)

- **P10.1 Performance (M):** budgets (§10.4) and real generation times on CI and the owner's i7-8700; tune tiers/quality defaults (ADR with numbers); ETA accuracy ±25 %.
- **P10.2 Robustness (M):** disk full, read-only models folder, engine killed during download, generation and transcription, sample-rate change during playback, plugin removed during a job, 16 instances (one engine, fair queueing), project moved to another machine (missing takes handled; embedded takes restore).
- **P10.3 Fuzzing (S):** T10 clean.
- **P10.4 Accessibility (S):** VoiceOver and Narrator checklists (when machines are available), contrast in both themes, scaling 75–200 %.
- **P10.5 Usability study (M):** 5–8 participants (owner recruits), scripted tasks including writing a description from scratch, SUS, tips helpfulness rating; fix top issues; repeat until §5.9 targets are met; `docs/ux/USABILITY.md`.
- **P10.6 DAW matrix (M):** Appendix E filled; fixes or `DAW_SETUP.md` workarounds.
- **P10.7 Prompt evaluation round 2 (S):** with real prompts collected (with consent) in the study.

### Phase 11: Release candidate and 1.0 (M)

- **P11.1 Documentation complete (S)** (§14).
- **P11.2 Release candidates (M):** `v1.0.0-rc.N` until T8 and T9 pass with no blocker/major issues.
- **P11.3 Licence audit (S):** every shipped file and every downloaded model covered in `THIRD_PARTY_NOTICES.md` (opened from About; the UI itself names no components, §5.8); `check_ui_terms.py` clean.
- **P11.4 Release (S):** tag `v1.0.0`; publish; attach CI summaries, Appendix E matrix, T8 output and usability summary.

---

## 13. Versioning

Semantic versioning for the product; integer engine protocol version; integer plugin state version with migrations (version 2 from P8.7, adding notes per take); notes JSON `version` field (schema changes need a reader for every earlier version); Keep a Changelog; `docs/RELEASING.md` with exact steps.

## 14. Documentation

`README.md` (repository and developer overview, install per OS, quick start, engine folder and size); `docs/USER_GUIDE.md` (three steps, suggestions, **describing a part** (the four dimensions, works-well and avoid lists, per-instrument examples, the description check, more options, *Refine this take*), Polish, quality, takes, placing, Fit to tempo, notes: MIDI drag, exports, *Place notes on new track*, opening and printing scores in MuseScore Studio, what the transcription can and cannot do, converting drum takes with the DAW's audio-to-MIDI); `docs/DAW_SETUP.md` (which format to use in each host (VST3, AU or CLAP); sidechain routing per host; REAPER *Grab from project*); `docs/TROUBLESHOOTING.md` (macOS quarantine, SmartScreen, graphics drivers, slow generation, downloads, `SIDEMAN_MODELS_DIR`, diagnostics); `docs/ARCHITECTURE.md`, `docs/API.md`; `docs/THIRD_PARTY_NOTICES.md`; in-plugin Help link. User-facing documents (`USER_GUIDE.md`, `DAW_SETUP.md`, `TROUBLESHOOTING.md`, the package readmes and installer texts) follow §5.8 and are scanned by `check_ui_terms.py`; developer documents (`README.md`, `ARCHITECTURE.md`, `API.md`, this plan) and `THIRD_PARTY_NOTICES.md` name components freely.

## 15. Risks

| Risk | Likelihood | Impact | Mitigation |
| --- | --- | --- | --- |
| CPU generation too slow | High | High | Tiers, Q4, Draft, background jobs, honest ETAs, GPU backends, latent reuse |
| lego part drifts from the grid | Medium | Medium | Aligner + stretcher; ±50 ms nudge on take cards |
| Analysis captions wrong on sparse songs | Medium | Medium | Editable chips; neutral fallback templates |
| Wrong key for the song (the model's listening named it for 3–4 of 24 fixture songs, P1.3) | Medium | High | Key from Sideman's own estimator (F-19, §8.11) with measured targets; "Key ?" when unsure, with the request policy measured in P5.6 (an omitted key is chosen by the Arranger itself); MIDI notes in REAPER; editable key chip; lego hears the song's harmony (to be confirmed in P5.6) |
| Songs that change key get one key for the whole section | Medium | Medium | Key timeline with segments (§8.11); key-change mark and advice to generate each part separately; per-segment generation with lego regions if P5.6 shows it works; key-signature changes in scores |
| Effects too heavy on Linux software rendering | Medium | Medium | Cached blur layers, adaptive quality |
| Host quirks (sidechain, drag-and-drop, Logic's AU hosting, REAPER AU API access) | Medium | Medium | T5, Appendix E, `DAW_SETUP.md` |
| Unsigned macOS binaries blocked | Medium | High | Ad-hoc signing, quarantine docs; notarization post-1.0 |
| acestep.cpp as subproject or its API changes | Medium | Medium | Pinned commit; ADR-recorded fixes; deliberate updates with full tests |
| Model repository changes or disappears | Low | High | Pinned-commit URLs; MIT allows mirroring the exact files to this repo's Releases |
| "Sideman" name conflict (no trademark check yet) | Low–Medium | Medium | Name lives in one CMake file; renaming is cheap before 1.0; owner re-evaluates before public promotion |
| Source visible while public | Certain | Medium | Proprietary licence; never commit secrets; §17 |
| Transcribed notes inaccurate for some instruments (dense chords, distorted guitar, pads) | Medium | Low–Medium | Takes are isolated stems; per-instrument profiles tuned on ground truth (P8.3); owner rating gate (P8.8) disables weak instruments; preview before export; audio take never affected |
| Port drifts from the Basic Pitch reference | Low | Medium | Stage-by-stage parity tests on all OSes against committed reference vectors (P8.2–P8.3) |
| Users write weak descriptions and blame the results | High | High | Pre-filled suggestions; balance dots, chip menus, check line, guide, tour (§6.8); *Refine this take*; tips measured in the usability study |
| Tips feel intrusive | Medium | Medium | At most two hints, warnings first, dismissible, reserved layout space, *Show tips and hints* switch |
| An option or rule has no audible effect with this model build | Medium | Medium | Settings study P5.6 decides; anything without measured effect is removed, never shipped as a dead control |
| A component name leaks into the UI | Medium | Low | `check_ui_terms.py` gate; engine messages never shown verbatim (§5.8) |
| Scores import differently across notation programs | Medium | Low | Schema validation in CI, MuseScore smoke test nightly, owner checks in MuseScore Studio; conservative MusicXML (no optional extensions) |
| clap-juce-extensions is unofficial (not supported by the JUCE team); a JUCE update can break it | Medium | Low–Medium | Pinned commits; clap-validator and T5 CLAP gates; active upstream (JUCE 9 support since its PR #178); a release can leave CLAP out without affecting VST3 and AU |

## 16. Definition of Done for 1.0

1. All tasks accepted; CI green on the tagged commit; nightly and weekly green for 7 consecutive runs.
2. pluginval strictness 10 (VST3 all OSes, AU macOS) and `auval` pass; clap-validator reports no failures (CLAP all OSes) and no warnings beyond ADR-029.
3. T8 passes; Appendix E has no blocker/major entries for REAPER, Bitwig, Ableton Live, Cubase, Studio One, FL Studio, Logic Pro.
4. No placeholders/stubs/mocks; no warnings; sanitizers and fuzzers clean.
5. §10.4 budgets and §5.9 UX targets met.
6. Guidance: every interactive control has a catalogue tooltip (T7 coverage); `check_ui_terms.py` clean; no shipped template triggers a hint; the §5.9 tips targets are met; every user-facing option has measured support (P5.6).
7. Notes: T3a accuracy gates pass on all OSes; `docs/notes/EVALUATION.md` signed off by the owner (P8.8); every exported score in the test corpus validates against the MusicXML 4.0 schema and imports in MuseScore Studio.
8. Installers work on clean machines from the package readme alone; uninstallers leave only user data the user chose to keep.
9. Documentation and licence notices complete.

**Post-1.0 roadmap:** notarization and Windows signing; AAX; CUDA backend pack; ARA2; style LoRAs; vocals/lyrics; localisation. Notes: drum and percussion transcription (General MIDI drum map); chord symbols in scores; "re-perform from edited notes" study using the `cover` task (§8.10.1); evaluation of score-first generation models (ACE Music V1 Flash, YuE2) and of commercially licensable multi-instrument transcription models.

## 17. Moving from public to closed source

1. Licences are already proprietary/Starter (F-03); switch the repository to private in GitHub settings.
2. Anything published while public remains in existing clones and forks; never commit secrets.
3. CI cost: standard GitHub-hosted runners are free only for public repositories; private repositories use the plan's included allowance, with Windows minutes counted 2× and macOS minutes 10× Linux minutes. Before switching: Linux on every push to `main`; Windows and macOS nightly and on releases (all work is pushed directly to `main`, ADR-023); weekly-only `ubuntu-26.04` and Intel jobs. Self-hosted runners on private repositories carry a per-minute platform charge since March 2026.
4. Revisit the JUCE tier when annual revenue approaches US$20,000.

---

## Appendix A: Engine requests to acestep.cpp (internal)

All values are assembled from the UI exactly as §6.7 specifies; values marked P5.6 come from the settings study ADR.

- **lego:** `task_type="lego"`, `track`, `caption` (verbatim, ", instrumental" rule per P5.6), `lyrics="[Instrumental]"`, `vocal_language="unknown"`, `bpm` (integer, 30–300 mapping), `keyscale` ("F# minor" form, omitted if unknown), `timesignature` (numerator string per §6.7), `duration` (10–240 s), `src_latents` (from analysis) or `src_audio`, optional region, `inference_steps` (20/32/50), `guidance_scale` (P5.6), `shift` 1.0, `lm_temperature` (P5.6), `lm_cfg_scale` 2.0, `lm_top_p` 0.9, `lm_negative_prompt` (*Avoid*, if shipped), `seed`, `synth_model` (base DiT per tier), `lm_model` (per tier), `use_cot_caption` (false unless P5.6 decides otherwise), `output_format="wav32"`.
- **text_then_extract:** `text2music` (turbo DiT, 8 steps, same caption and metadata rules) then `extract` (base DiT) of `track`.
- **understand:** song audio → caption, `bpm`, `keyscale`, `timesignature` (numerator; Sideman's API reports it as a metre string: "2" → "2/4", "3" → "3/4", "4" → "4/4", "6" → "6/8"), latents.
- **polish:** LM text-only (`format` vs CoT enrichment *verified* in P5.4) with `caption` and `lyrics="[Instrumental]"`.

## Appendix B: REAPER API functions (resolve by name; verify signatures against `reaper_plugin_functions.h`)

Project/tracks: `EnumProjects`, `GetProjectPathEx`, `CountTracks`, `GetTrack`, `GetSetMediaTrackInfo_String` (`P_NAME`), `GetMediaTrackInfo_Value` (`B_MUTE`). Time: `TimeMap2_QNToTime`, `TimeMap2_timeToQN`, `TimeMap_GetTimeSigAtTime`, `CountTempoTimeSigMarkers`, `GetTempoTimeSigMarker`, `GetSet_LoopTimeRange2`. Audio: `CreateTrackAudioAccessor`, `GetAudioAccessorStartTime`, `GetAudioAccessorEndTime`, `GetAudioAccessorSamples`, `DestroyAudioAccessor`. Items: `AddMediaItemToTrack`, `AddTakeToMediaItem`, `PCM_Source_CreateFromFile`, `SetMediaItemTake_Source`, `SetMediaItemInfo_Value` (`D_POSITION`, `D_LENGTH`), `GetSetMediaItemTakeInfo_String` (`P_NAME`), `UpdateItemInProject`. MIDI (Grab, for the key estimator): `CountTrackMediaItems`, `GetTrackMediaItem`, `GetMediaItemInfo_Value` (`D_POSITION`, `D_LENGTH`), `TakeIsMIDI`, `MIDI_CountEvts`, `MIDI_GetNote`, `MIDI_GetProjTimeFromPPQPos`. MIDI (Place notes): `InsertTrackAtIndex`, `GetMediaTrackInfo_Value` (`IP_TRACKNUMBER`), `CreateNewMIDIItemInProj`, `GetActiveTake`, `MIDI_GetPPQPosFromProjTime`, `MIDI_InsertNote`, `MIDI_InsertCC` (pitch bend, chanmsg `0xE0`), `MIDI_Sort`, `TrackList_AdjustWindows`. Undo/UI: `Undo_BeginBlock2`, `Undo_EndBlock2`, `UpdateArrangeView`. Transport (the take card's ▶ *Play from the take's start*, owner decision 2026-12-22, ADR-034): `GetPlayStateEx`, `SetEditCurPos2`, `OnPlayButtonEx`. VST3 access: `IReaperHostApplication::getReaperApi(name)`, `getReaperParent(1 = track, 3 = project)` (header: `external/JUCE/examples/Plugins/extern/reaper_vst3_interfaces.h`). CLAP access (REAPER 6.80+, `reaper_plugin.h` of the REAPER SDK): `clap_host.get_extension(host, "cockos.reaper_extension")` returns a `reaper_plugin_info_t*` whose `GetFunc(name)` resolves the functions above; `GetFunc("clap_get_reaper_context")` returns `void* (*)(const clap_host*, int sel)` with `sel` 1 = parent track and 3 = project (the equivalents of `getReaperParent(1)` and `(3)`).

## Appendix C: Prompt template schema (`engine/prompts/schema/template.schema.json`)

Fields: `id` (unique), `instrument` (one of the 10 tracks), `families` (family IDs), `role`, `title` (≤ 28 chars), `caption` (with `{slot}` markers), `slots` (slot → vocabulary category), `chips` (`{id, label, text, alternatives[], default_active}`), `bpm_range` (optional `[min, max]`), `metres` (optional), `notes` (curation notes, not shown). Example caption shape: `"{variant} electric bass, {genre}, {feel}, locked to the kick, {tone} tone, instrumental"`.

## Appendix D: Engine API examples (full JSON Schemas in `engine/src/http/schemas/`)

```jsonc
// POST /v1/jobs  audio.analyze
{ "type": "audio.analyze", "params": { "song_path": "<cache>/inputs/<uuid>/song.wav" } }
// params may add "notes_path": "<cache>/inputs/<uuid>/notes.json" (Grab from project in REAPER, §8.5)
// partial result after the key phase: { "key": { … } }
// result: { "analysis_id": "…",
//           "key": { "keyscale": "D minor", "confidence": 0.62, "tuning_cents": -7, "source": "audio",
//                    "alternatives": [ { "keyscale": "F major", "score": 0.71 }, { "keyscale": "A minor", "score": 0.58 } ],
//                    "changes_key": false,
//                    "segments": [ { "start_s": 0.0, "end_s": 64.0, "keyscale": "D minor", "confidence": 0.62 } ] },
//           "caption": "…",
//           "tags": { "genres": ["funk"], "families": ["funk_soul_rnb"], "moods": ["groovy"],
//                     "energy": "medium", "instruments_heard": ["drums", "keyboard"] } }

// POST /v1/jobs  audio.generate
{ "type": "audio.generate",
  "params": { "mode": "lego", "track": "bass", "caption": "…", "analysis_id": "…",
              "song_path": "<cache>/inputs/<uuid>/song.wav", "duration_s": 32.0,
              "bpm": 96, "time_signature": "4/4", "keyscale": "D minor",
              "quality": "good", "seed": 12345, "takes": 2, "target_lufs": -18.0 } }

// POST /v1/jobs  audio.fit_tempo
{ "type": "audio.fit_tempo", "params": { "take_path": "<app data>/takes/<project>/<take>.wav", "from_bpm": 96, "to_bpm": 100 } }

// POST /v1/jobs  audio.transcribe
{ "type": "audio.transcribe",
  "params": { "take_path": "<cache>/results/<job>/take1.wav", "take_id": "…", "instrument": "bass",
              "caption_used": "fingerstyle electric bass, funk, …", "bpm": 96, "time_signature": "4/4",
              "keyscale": "D minor", "start_bar": 17, "start_beat_offset": 0.0, "take_number": 1 } }
// result: { "notes_path": "<cache>/results/<job>/take1.notes.json", "single_line": true,
//           "key_source": "request", "stats": { "note_count": 212, "pitch_min": 26, "pitch_max": 50,
//           "polyphony_max": 1, "notes_per_second": 6.6 }, "timings": { "total_s": 2.4 } }

// POST /v1/prompts/suggest
{ "instrument": "bass", "analysis_id": "…", "host_bpm": 96, "time_signature": "4/4", "count": 8 }

// POST /v1/prompts/check
{ "instrument": "bass", "caption": "funky bass at 120 bpm with drums, slow", "host_bpm": 150, "time_signature": "4/4" }
// result: { "coverage": { "sound": false, "playing": false, "feel": true, "style": true },
//           "hints": [ { "rule": "G1", "severity": "warning", "span": [11, 21],
//                        "message": "Tempo, key and time signature come from your project, so you can leave out 'at 120 bpm'.",
//                        "fix": { "kind": "remove", "text": "at 120 bpm" } },
//                      { "rule": "G3", "severity": "warning", "span": [22, 32],
//                        "message": "This mentions drums. Sideman plays one bass part; to play along with it, try 'locked to the kick'.",
//                        "fix": { "kind": "replace", "text": "with drums", "replacement": "locked to the kick" } } ] }
// (G5 for "slow" at 150 BPM is not shown: at most two hints, warnings first.)
```

## Appendix E: DAW compatibility matrix (filled in Phase 10)

| Host | OS | Loads (per format) | Sidechain | Transport sync | Offline render | Audio drag-out | MIDI drag-out | MusicXML import | Grab/Place (REAPER) | Remarks |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| REAPER 7 | Linux / macOS / Windows | | | | | | | n/a (notation from MIDI) | | |
| Bitwig Studio | Linux / macOS / Windows | | | | | | | n/a | n/a | |
| Ableton Live | macOS / Windows | | | | | | | n/a | n/a | |
| Cubase | macOS / Windows | | | | | | | | n/a | |
| Studio One | macOS / Windows | | | | | | | | n/a | |
| FL Studio | macOS / Windows | | | | | | | n/a | n/a | |
| Logic Pro (AU) | macOS | | | | | | | | n/a | |
| MuseScore Studio (score viewer) | Linux / macOS / Windows | n/a | n/a | n/a | n/a | n/a | n/a | | n/a | |

Cell values: OK / minor / major / blocker, linked to issues; "n/a" where the host has no such feature. Each host is tested in every format it loads (VST3, AU, CLAP); a cell names the format when the results differ.

## Appendix F: Agent instruction files (create in P0.1)

Claude Code loads `CLAUDE.md` into every session (keep it under 200 lines; do **not** `@`-import this plan, because imports load in full every session). Path-scoped rules in `.claude/rules/` load only when matching files are touched. No `AGENTS.md` is used (Claude Code reads `AGENTS.md` only when no `CLAUDE.md` exists).

**`CLAUDE.md`**

```markdown
# Sideman (by bass1st): agent instructions
Plan: docs/DEVELOPMENT_PLAN.md (owner-controlled). Status: docs/PROGRESS.md. Decisions: docs/DECISIONS.md.
Start every session by reading docs/PROGRESS.md, then the plan sections cited by the next open task.

## Identity
Plugin "Sideman", vendor "bass1st", bundle com.bass1st.sideman, manufacturer code B1st, plugin code Sdmn,
AU aufx/Sdmn/B1st, CLAP ID com.bass1st.sideman, engine "sideman-engine" (protocol 1). Formats VST3, AU, CLAP.
All names come from cmake/Product.cmake.

## Non-negotiable rules
- Production code only: no placeholders, stubs, mocks, fakes, TODO/FIXME/XXX, "not implemented" paths, dummy UI.
- Real tests only (plan §10). Never weaken a CI gate; fix the cause or ask the owner.
- Follow phases and task IDs in order (plan §12); update PROGRESS.md, DECISIONS.md (ADRs) and CHANGELOG.md per task.
- Commit directly to main; never create working, feature or phase branches (owner decision, ADR-023).
- Ask the owner for credentials, recordings, approvals, identifiers, or when the plan/UX spec does not cover something.
- Licence: proprietary; JUCE under the JUCE 9 Starter licence. Never add GPL/AGPL code to shipped targets.
- UI language is Sideman-only (plan §5.8): never name the models, libraries or techniques in UI copy, tooltips,
  content JSON or user documents. Gate: python3 tools/ci/check_ui_terms.py
- Python tools: standard library only (sole exception: tools/transcribe/make_reference.py, run only by its CI workflow).

## Commands (Ubuntu 26.04 dev machine)
- Prerequisites: tools/dev/check_prereqs.sh
- Configure/build: cmake --preset dev-linux && cmake --build --preset dev-linux
- Tests: ctest --preset dev-linux -L unit | -L integration | -L hostload | -L visual | -L realmodel | -L accuracy
- Score/MIDI checks: python3 tools/ci/validate_musicxml.py && python3 tools/ci/check_smf.py (after the tests)
- Models for development: python3 tools/models/fetch_models.py --set ace-core --set ace-lm-0.6B --set ace-dit-base-Q8_0
- Plugin validation: pluginval --strictness-level 10 --validate ~/.vst3/Sideman.vst3
- CLAP validation: python3 tools/ci/run_clap_validator.py ~/.clap/Sideman/Sideman.clap
- REAPER acceptance: tools/reaper/run_acceptance.sh   (uses $SIDEMAN_REAPER_BIN)
- Before a PR: clang-format, python3 tools/ci/check_no_placeholders.py, python3 tools/ci/verify_pins.py,
  python3 tools/ci/check_ui_terms.py, full local tests.

## Where things are
engine/ (HTTP API, jobs, ACE-Step adapter, audio post, prompts, transcribe/) · notation/ (notes JSON, quantiser, MIDI/MusicXML)
plugins/common/ · plugins/sideman/ (processor, core, editor, ui/)
design/ (UX_SPEC.md, tokens.json, prototype/, baselines/) · tools/ · fixtures/ · installers/ · .github/workflows/
```

**`.claude/rules/realtime.md`**

```markdown
---
paths:
  - "plugins/**/*.cpp"
  - "plugins/**/*.h"
---
# Real-time and host rules
- processBlock and anything it calls: no locks, no allocation, no logging, no exceptions, no file or network I/O.
- Share data with the audio thread only via atomics, lock-free FIFOs, or atomically swapped shared_ptr to immutable data
  (release old buffers on the message thread).
- REAPER API calls only on the message thread; wrap edits in Undo_BeginBlock2/Undo_EndBlock2.
- Playback is driven by host position (timeInSeconds / PPQ); it must also work during offline rendering.
```

**`.claude/rules/engine.md`**

```markdown
---
paths:
  - "engine/**"
---
# Engine rules
- Every request path is canonicalised (symlinks resolved) and must stay inside an allowed root: cache, app-data takes/ or exports/;
  otherwise 400 path_outside_allowed. Outputs go only to the cache or beside an input take.
- All jobs are cancellable; long loops poll the cancel flag; acestep.cpp cancel callbacks are always wired.
- Every model file is verified by SHA-256 from the manifest before use; the engine refuses an incomplete manifest.
- Errors: Result<T> types, codes + plain-language messages; no exceptions across module boundaries.
- Request/response shapes must match engine/src/http/schemas/*.json (validated in tests).
```

**`.claude/rules/ui.md`**

```markdown
---
paths:
  - "plugins/sideman/ui/**"
  - "design/**"
---
# UI rules
- Follow design/UX_SPEC.md and design/tokens.json exactly; DesignTokens.h is generated (tools/design/generate_tokens.py).
- Motion only through Motion.h (token durations, Reduce motion respected); blur only on cached layers.
- UI copy lives in Strings.h (content-library text in engine/prompts/*.json); plain language; every error has what/why/fix.
- Sideman-only language (plan §5.8): no model, library or technique names anywhere in the UI; never show engine
  error text verbatim; run tools/ci/check_ui_terms.py.
- Every interactive control gets a tooltip from the catalogue (plan §6.8, Appendix J; tip.<area>.<control> IDs),
  also used as its accessible description. Guidance never blocks Generate and never shifts the layout.
- Keyboard order follows the visual flow.
- Any visual change updates T7 baselines only after owner approval.
```

**`.claude/rules/notation.md`**

```markdown
---
paths:
  - "engine/src/transcribe/**"
  - "engine/transcribe/**"
  - "notation/**"
---
# Transcription and notation rules
- Spec: plan §8.10. Constants and defaults come from the pinned Basic Pitch commit (ADR from P8.1); never tune
  silently: instrument-profile changes need T3a results in an ADR.
- Deterministic: no randomness, no clock reads (callers pass dates in), no locale-dependent number formatting.
- Parity tests compare with committed reference vectors; regenerate them only via transcribe-reference.yml.
- A transcription failure must never alter or delete the audio take.
- MusicXML output must validate against MusicXML 4.0 (tools/ci/validate_musicxml.py); MIDI must pass tools/ci/check_smf.py.
- Notation code never runs on the audio thread.
```

## Appendix G: Initial `docs/PROGRESS.md`

```markdown
# Progress (status: todo | in-progress | review | done | blocked)
| ID | Task | Status | Notes / commits |
|---|---|---|---|
| P0.1 | Repository, licence and agent files | todo | |
| P0.2 | Submodules and pins | todo | |
| P0.3 | Prerequisite checker | todo | |
| P0.4 | CMake skeleton and presets | todo | |
| P0.5 | Minimal real functionality | todo | |
| P0.6 | Fixture corpus (needs owner recordings) | todo | |
| P0.7 | Model manifest and fetch tool | todo | |
| P0.8 | CI | todo | |
| P0.9 | CLAP format | todo | |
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
| P4.6 | Key estimator | todo | |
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
(none yet)
```

## Appendix H: Glossary

**Lego**: ACE-Step task generating one instrument layer over a song. **Extract**: isolates one instrument from a mix. **Understand**: estimates caption, tempo, key, metre from audio (Sideman uses only the caption, §4). **Key estimator**: Sideman's own estimate of the song's key from its audio (and MIDI notes in REAPER), with a confidence (§8.11). **Pitch-class profile** (chroma): how much of each of the 12 pitch classes a sound contains. **MIREX weighted score**: key-estimation score giving 1 for the exact key, 0.5 for a fifth, 0.3 for the relative and 0.2 for the parallel key. **Polish**: LM rewrite of a prompt into the model's preferred phrasing. **Take**: one generated result; for pitched instruments it carries a notes JSON. **Transcription**: turning audio into notes (here: Basic Pitch on a take). **Activation maps** (posteriorgrams): the transcriber's per-frame onset, note and contour probabilities. **Quantisation**: snapping played note times to a rhythmic grid for notation. **SMF**: Standard MIDI File (`.mid`). **Description**: the user's text for a part (sent as the model's caption). **Dimensions**: Sound, Playing, Feel, Style (§6.8). **Description check**: the rule engine G1–G8 behind the hint line (§6.9). **Sound engine components**: *Core*, *Arranger*, *Performer*, *Sketch performer*, the user-facing names of the downloaded model sets. **MusicXML**: the standard exchange format for scores (`.musicxml`). **Tier**: automatic device/quantisation/quality choice. **Sidechain**: the plugin's second input carrying the song. **ADR**: architecture decision record in `docs/DECISIONS.md`.

## Appendix I: Sources checked (2026-12-18; CLAP 2026-12-21)

- `acestep.cpp` @ `dea01b4`: README (routes, latent reuse), `docs/ARCHITECTURE.md` (tasks, compatibility, lego, LM modes, CoT caption), `src/pipeline-understand.h`, `src/pipeline-*.h` (cancel callbacks), `CMakeLists.txt` (`acestep-core`), `models.sh`; ggml `src/ggml-vulkan/CMakeLists.txt` (glslc and SPIRV-Headers requirements); local configure test with Vulkan, backend DL and CPU variants on Ubuntu 24.04 packages.
- Hugging Face `Serveurperso/ACE-Step-1.5-GGUF`: model card (MIT) and API tree (sizes, `lfs.oid` SHA-256).
- JUCE 9.0.7: `LICENSE.md`, README requirements, CHANGE_LIST (animation module, Direct2D, VBlank animations, variable fonts, SVG parser, VST3 SDK 3.8.0), `docs/CMake API.md` (manufacturer/plugin code rules), `docs/Linux Dependencies.md`, `juce_Image.h` (native blur), REAPER VST3 interface header; JUCE forum (JUCE 9 keeps JUCE 8 tiers; Starter limit US$20,000).
- melatonin_blur (MIT, `4147dba`); Signalsmith Stretch 1.4.0 + Signalsmith Linear 0.6.4 (MIT); r8brain-free-src 6.5 (MIT); Catch2 v3.16.1; pluginval v1.0.4 release assets.
- Ubuntu 26.04 (resolute) archive package indexes (main, universe): all §1.1 package names and versions.
- Claude Code docs: quickstart (native installer), VS Code extension (ID, VS Code ≥ 1.94.0), memory (CLAUDE.md size guidance, imports, AGENTS.md behaviour, path-scoped rules).
- GitHub Actions docs: runner labels; billing (free standard runners for public repositories; OS minute multipliers; self-hosted platform charge from March 2026).
- Steinberg VST 3 licensing (MIT since 3.8); REAPER ReaScript API (AudioAccessor and MIDI item functions).
- Prompt format and guidance (2026-12-18): ACE-Step 1.5 `docs/en/Tutorial.md` (caption dimensions, specific over vague, conflicts, metadata kept out of the caption, metadata ranges, CoT and LM parameters, guidance and shift, seeds), `docs/en/GRADIO_GUIDE.md` (lego, extract and complete inputs; time-signature options), the repository's songwriting skill (caption dimensions and principles), `acestep/constants.py` (task instructions incl. lego, track names, keyscale grammar, time signatures 2/3/4/6, BPM and duration ranges, languages); acestep.cpp `docs/ARCHITECTURE.md` (request fields and defaults, numerator time signature, CoT skipping when metadata is complete, verbatim caption with `use_cot_caption=false`, lego example caption and preset); JUCE forum (JUCE 8 Starter tier: no splash screen).
- Notes and score (2026-12-18): `spotify/basic-pitch` README (Apache-2.0; 22 050 Hz input; one instrument at a time works best), releases (v0.4.0 latest), `constants.py`, `inference.py` (windowing, defaults), `models.py` (network layers); NeuralNote README (v2 moved to MuScriptor; MuScriptor weights CC BY-NC 4.0; muscriptor.cpp MIT); acestep.cpp README (tasks: text2music, cover, repaint, lego, extract, complete; no MIDI/score output); ACE Music V1 Flash documentation (ABC score written before audio; community licence); MuseScore Studio command-line documentation; `w3c/musicxml` repository (schema location); Ubuntu 26.04 index (`libxml2-utils`).
- CLAP (2026-12-21): JUCE 9.0.7 `docs/CMake API.md` (`FORMATS`: Standalone, Unity, VST3, AU, AUv3, AAX, VST, LV2; no CLAP); `free-audio/clap-juce-extensions` @ `cacbc07` (MIT; JUCE 9 support; `clap_juce_extensions_plugin` CMake API; `clap_properties`, `clap_juce_audio_processor_capabilities::getExtension`; no public `clap_host` accessor); CLAP SDK 1.2.10 `include/clap/entry.h` (search paths, recursive scanning, single-file plugin on Linux and Windows, bundle on macOS); REAPER SDK `reaper_plugin.h` (REAPER API for CLAP plugins); `free-audio/clap-validator` 0.4.1 release assets (MIT); a local build of Sideman as CLAP against JUCE 9.0.7 with clap-validator runs (Debug and RelWithDebInfo: 44 tests, 0 failed, 2 warnings, 11 skipped).

## Appendix J: Guidance content (draft copy; final copy in `design/UX_SPEC.md`, P1.1)

All text follows §5.8 and §6.10. `{braces}` are filled at run time. *Tip* lines are hidden when *Show tips and hints* is off.

### J.1 Tooltip and tip catalogue

| Area | Control | Tooltip (title: body) | Tip |
| --- | --- | --- | --- |
| Header | Engine status | **Sound engine:** shows whether Sideman is ready and where it runs (this computer's processor or graphics card). | Click for details and to restart it. |
| Header | Settings | **Settings:** sound engine files, performance, notes, appearance and help. | |
| Listen | Grab from project (REAPER) | **Grab from project:** reads your other tracks instantly, without playing them. Uses the time selection, else the loop, else up to 4 minutes from the start. | Mute tracks you don't want Sideman to hear. |
| Listen | Listen while playing | **Listen while playing:** records the song from Sideman's sidechain input the next time you press Play. | Send your mix or a bus to the sidechain first; the setup guide shows how for your DAW. |
| Listen | Drop area | **Drop a bounce:** drop an audio file of your song (WAV, AIFF, FLAC, MP3, OGG). | Use at least 10 seconds; 30 seconds or more gives the best fit. |
| Song card | Tempo chip | **Tempo:** from your project. The part is played at this tempo and locked to your grid. | No need to write the tempo in the description. |
| Song card | Time signature chip | **Time signature:** from your project. | Sideman follows 2/4, 3/4, 4/4 and 6/8 most reliably. |
| Song card | Key chip | **Key:** what Sideman heard. Click to change it. | For modal songs, choose the closest major or minor key. |
| Song card | Style chip | **What Sideman heard:** style words from listening to your song. They shape the suggestions. | |
| Describe | Instrument tile | **{Instrument}:** the part Sideman will play. Each take contains only this instrument. | |
| Describe | Suggestion card | **{Title}:** a starting point picked for your song. Click to load it into the description. | Suggestions favour parts your song doesn't have yet. |
| Describe | More suggestions (↻) | **More suggestions** | |
| Describe | Description editor | **Description:** tell Sideman how the part should sound and be played. | Specific beats vague: "warm fingerstyle bass, laid-back" works better than "nice bass". |
| Describe | Balance dots | **Description balance:** lit dots show what your description covers: Sound, Playing, Feel, Style. Click an empty dot for ideas. | Three or four lit dots usually give the most predictable takes. |
| Describe | + Sound | **Sound:** the instrument's type and tone, e.g. "upright bass", "warm", "punchy". | Texture words like warm, crisp or airy also shape the mix. |
| Describe | + Playing | **Playing:** technique and role, e.g. "walking", "arpeggiated", "locked to the kick". | |
| Describe | + Feel | **Feel:** rhythm, groove and energy, e.g. "laid-back", "driving", "half-time feel". | |
| Describe | + Style | **Style:** genre, era and production, e.g. "70s soul", "modern trap", "live recording". | Describe eras and genres rather than specific artists. |
| Describe | + Shape (if kept by P5.6) | **Shape:** how the part develops, e.g. "sparse at first, fuller later". | |
| Describe | Chip | **{Chip}:** click to turn on or off; right-click for alternatives. | |
| Describe | Hint fix button | **{Fix label}:** applies the suggested change. Undo with Ctrl/Cmd+Z. | |
| Describe | Hint dismiss (×) | **Dismiss this tip** | |
| Describe | Guide (ⓘ) | **How to describe a part:** tips and examples for {instrument}. | |
| Describe | Polish | **Polish:** rewrites your description in the phrasing Sideman understands best. You'll see the changes and can undo them. | Works best on short descriptions. |
| Generate | Quality | **Quality:** Draft is quickest for trying ideas; Best is the most detailed. About {eta} per take on this computer. | Find the right description in Draft, then use *Refine this take* to render it in Best. |
| Generate | Takes | **Takes:** how many versions to make. Each take is a different performance of the same description. | |
| Generate | Generate | **Generate ({shortcut}):** Sideman writes the part in the background; you can keep working or close the window. | |
| Generate | More options | **More options:** finer control over how Sideman follows your description. | |
| Generate | Follow description | **Follow description:** Strict sticks closely to your words; Loose leaves Sideman more freedom. | If takes ignore a detail, try Strict before rewriting. |
| Generate | Variation | **Variation:** how different takes are from each other. Steady keeps them close; Adventurous explores. | |
| Generate | Performance | **Performance:** "New each time" gives fresh takes; "Keep" reuses one performance so you hear exactly what a description change does. | |
| Generate | Avoid (if kept by P5.6) | **Avoid:** sounds you don't want, e.g. "distortion, reverb". | |
| Generate | Reset to defaults | **Reset options** | |
| Takes | Take card | **Take {n}:** click to hear it with your song; drag it onto a track to place the audio. | |
| Takes | ♪ chip | **Notes:** drag into your DAW as MIDI; click to show the notes. | |
| Takes | Hear alone / with song | **Hear the take alone or with your song.** | |
| Takes | Compare (A/B) | **Compare:** switch between two takes in time with the song. | |
| Takes | Place on track (REAPER) | **Place on track:** puts the take on this track at the right position. Undo with Ctrl/Cmd+Z. | |
| Takes | Refine this take | **Refine this take:** loads this take's description and keeps its performance, so only your changes are heard. | Also the way to render a Draft idea in Best. |
| Takes | Copy description | **Copy description** | |
| Takes | Fit to new tempo | **Fit to new tempo:** your project tempo changed since this take was made; Sideman stretches it to match. | |
| Takes | Export audio / MIDI / score | **Export audio / MIDI / score:** saves the take as a WAV file, its notes as MIDI, or a score for notation apps. | |
| Takes | Place notes on new track (REAPER) | **Place notes on new track:** adds a MIDI track below with this take's notes. | Add an instrument to the new track to hear them. |
| Takes | Write out notes again | **Write out notes again** | |
| Takes | Delete | **Delete take:** you can undo for 10 seconds. | |
| Settings | Sound engine | **Sound engine files:** where Sideman keeps its engine and how much space it uses. | Deleted files are downloaded again when needed. |
| Settings | Device | **Device:** where the sound engine runs. A graphics card is faster when one is available. | |
| Settings | Memory budget | **Memory budget:** how much memory the sound engine may use; lower values free memory sooner. | |
| Settings | Write out notes automatically | **Write out notes automatically:** notes for pitched takes are ready as soon as the take is. | |
| Settings | MIDI timing | **MIDI timing:** As played keeps the feel; Quantised snaps notes to the grid. | |
| Settings | Include pitch bends | **Include pitch bends:** adds bends and slides to single-line parts. | |
| Settings | Show tips and hints | **Show tips and hints:** tip lines, description tips and the tour. Warnings always show. | |
| Settings | Show the tour again | **Show the tour again** | |
| Settings | Reduce motion & effects | **Reduce motion & effects:** shortens or turns off animations and blur. | |
| Settings | Open-source licences | **Open-source licences:** opens the licence notices in your text viewer. | |
| Settings | Copy diagnostics | **Copy diagnostics:** copies technical details for support. | |

### J.2 Per-instrument description guide (seed vocabulary; P5.1 finalises)

| Instrument | Sound | Playing | Feel | Style | Example description (ghost text) |
| --- | --- | --- | --- | --- | --- |
| Drums | acoustic kit, tight snare, roomy, punchy, vintage, brushes, 808 kit | backbeat, four-on-the-floor, ghost notes, ride cymbal, hi-hat 16ths, fills into choruses | laid-back, driving, half-time feel, shuffle, steady | 70s funk, boom bap, modern pop, live recording, lo-fi | tight acoustic kit, ghost notes on the snare, laid-back pocket, 70s soul, live recording |
| Bass | fingerstyle electric bass, upright bass, synth bass, 808 sub, warm, round, growly | locked to the kick, walking, root notes, slap, melodic fills, octave jumps | laid-back, driving, syncopated, steady eighths | 70s soul, Motown, modern R&B, punk, studio-polished | warm fingerstyle electric bass, locked to the kick, laid-back, 70s soul |
| Guitar | clean electric guitar, crunchy, distorted, steel-string acoustic, nylon-string, twangy | muted funk chops, strummed, arpeggiated, power chords, riff, lead lines, fingerpicked | tight, loose, driving, dreamy | disco, 90s grunge, indie rock, surf, country | clean electric guitar, muted funk chops, tight, disco |
| Keys | grand piano, electric piano, organ, clavinet, upright piano, warm, bright | comping, block chords, arpeggios, stabs, sustained chords | gentle, bouncy, driving | gospel, jazz, 70s soft rock, neo-soul, lo-fi | warm electric piano, gentle comping, laid-back, neo-soul |
| Strings | string section, solo cello, string quartet, lush, intimate | legato swells, pizzicato, staccato, tremolo, counter-melody | slow-building, soaring, tense | cinematic, disco strings, chamber, orchestral | lush string section, long legato swells, slow-building, cinematic |
| Synth | analog pad, saw lead, pluck, bell-like, warm, glassy, gritty | arpeggiated, sustained chords, sequenced 16ths, filter sweeps | pulsing, evolving, hypnotic | 80s synth-pop, synthwave, house, ambient | warm analog pad, slow filter sweeps, evolving, 80s synthwave |
| Brass | horn section, trumpet, trombone, muted trumpet, bright, mellow | stabs, swells, unison lines, call and response | punchy, tight, triumphant | funk horns, big band, ska, soul | bright horn section, short punchy stabs, tight, 70s funk |
| Woodwinds | tenor saxophone, alto saxophone, flute, clarinet, breathy, smoky | melodic lead, riffs, long tones, runs, answering phrases | relaxed, soulful, playful | smooth jazz, soul, bossa nova, folk | smoky tenor saxophone, soulful melodic lines, relaxed, late-night jazz |
| Percussion | congas, bongos, shaker, tambourine, cowbell, cajón | steady shaker 16ths, conga pattern, tambourine on 2 and 4, fills | groovy, driving, loose | latin, afrobeat, disco, acoustic folk | congas and shaker, interlocking pattern, groovy, afro-latin |
| FX | risers, impacts, ambient textures, vinyl crackle, reverse swells, noise sweeps | builds into sections, sparse hits, atmospheric bed | tense, dreamy, airy | cinematic, EDM, lo-fi, ambient | airy ambient textures, reverse swells into sections, dreamy, cinematic |

Ghost text pattern: "Describe the {instrument}: sound, playing, feel and style, e.g. {example}". Guide example pairs per instrument follow the pattern "nice {instrument}" → the example description.
