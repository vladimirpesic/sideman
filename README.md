# Sideman

**Sideman** by **bass1st** is an AI "session player" plugin for audio tracks: VST3 and CLAP on Windows, macOS and Linux,
and AU on macOS. It listens to the song (or reads it directly in REAPER), suggests fitting descriptions, and generates a new
instrument part as audio (drums, bass, guitar, keys, strings…) with ACE-Step 1.5 through `acestep.cpp`, locked to the
project's tempo, metre and key. Pitched takes also come with their notes, as a MIDI file and a MusicXML score.

A background engine process (`sideman-engine`) runs the models on the CPU or GPU and is shared by all plugin
instances.

## Status

Sideman is in development and has no releases yet. Work follows the
[development plan](docs/DEVELOPMENT_PLAN.md); the state of every task is in [docs/PROGRESS.md](docs/PROGRESS.md) and
every decision in [docs/DECISIONS.md](docs/DECISIONS.md).

## Installing a release

Releases (from version tags, by `.github/workflows/release.yml`) carry an installer per system:

- **Windows:** `Sideman-<version>-windows-x64-setup.exe` installs the VST3 and the CLAP for every user. The installer is
  not signed: if SmartScreen stops it, choose *More info*, then *Run anyway*.
- **macOS:** `Sideman-<version>-macos-universal.pkg` installs the VST3, AU and CLAP in `/Library/Audio/Plug-Ins`. The
  package is not notarised: if macOS refuses it, choose *Open Anyway* in System Settings → Privacy & Security. If a DAW
  then reports a Sideman plugin as damaged, run `sudo xattr -dr com.apple.quarantine "<plugin path>"` for it.
- **Linux:** unpack `Sideman-<version>-linux-x86_64.tar.gz` and run `./install.sh` (this user) or
  `sudo ./install.sh --system` (every user); `./install.sh --uninstall` removes it. glibc 2.39 or later is needed.

`SHA256SUMS.txt` lists every file's checksum. Each package's readme explains the same steps.

## Development

- **Machine setup:** plan §1 (Ubuntu 26.04 LTS x64 with the packages of §1.1, pluginval, clap-validator and REAPER).
- **Rules for contributors and coding agents:** plan §0.2, [CLAUDE.md](CLAUDE.md) and `.claude/rules/`.
- **Changes:** [CHANGELOG.md](CHANGELOG.md).

```bash
git clone --recursive https://github.com/vladimirpesic/sideman.git && cd sideman
tools/dev/check_prereqs.sh                 # prints the exact fix for anything missing
cmake --preset dev-linux                   # configure (Debug, Vulkan, ccache)
cmake --build --preset dev-linux           # build into build/dev-linux/
ctest --preset dev-linux -L unit           # tests by label: unit, integration, hostload (plan §9.3)
python3 tools/ci/run_pluginval.py ~/.vst3/Sideman.vst3   # pluginval, strictness 10
python3 tools/ci/run_clap_validator.py ~/.clap/Sideman/Sideman.clap   # clap-validator
python3 tools/licenses/generate_notices.py   # regenerate docs/THIRD_PARTY_NOTICES.md
python3 tools/design/generate_tokens.py      # check design/tokens.json, regenerate DesignTokens.h and the prototype's tokens.css
python3 tools/fixtures/verify_fixtures.py  # check the fixture corpus (fixtures/FIXTURES_LICENSES.md)
python3 -m http.server 8000                # then open http://localhost:8000/design/prototype/ (design/prototype/README.md)
python3 tools/design/export_reference.py   # screenshots of every prototype state into design/reference/ (needs Chrome)
```

The `dev-linux` build installs the plugin, with the engine and the licence notices inside, to `~/.vst3/Sideman.vst3`
(VST3) and `~/.clap/Sideman/` (CLAP: `Sideman.clap` with `Resources/` beside it).

Other presets: `dev-linux-release`, `ci-linux`, `ci-windows`, `ci-macos-engine-arm64`, `ci-macos-engine-x86_64`, and the
Clang variants `asan`, `tsan`, `coverage` and `fuzz` (`cmake --list-presets`).

## Repository layout

The target layout (plan §9.1). Folders appear as the tasks that fill them land (ADR-020).

| Path | Contents |
| --- | --- |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | Build configuration; `cmake/Product.cmake` holds every product identifier |
| `external/` | Pinned submodules: JUCE, acestep.cpp, melatonin_blur, Signalsmith Stretch and Linear, r8brain-free-src, Catch2 |
| `design/` | UX specification, design tokens, fonts, icons, clickable prototype, visual-test baselines |
| `engine/` | `sideman-engine`: HTTP API, jobs, model manager, ACE-Step adapter, audio post-processing, prompt service, transcriber; prompt content, model manifest, transcriber weights, tests |
| `notation/` | `sideman-notation`: notes JSON codec, quantiser, notation model, key estimation, MIDI and MusicXML writers; tests |
| `plugins/common/` | `sideman-common`: engine client and launcher, host context, REAPER bridge, take store, state codec, FIFO |
| `plugins/sideman/` | The `Sideman` plugin: processor, editor, core, capture, project grabber, take player, UI components |
| `plugins/tests/` | Host-load test executable, core end-to-end tests, visual tests |
| `tools/` | Developer and CI tools: prerequisite checker, model manifest and fetch, fixtures, prompt evaluation, transcription reference, licence notices, design tokens, CI gates, REAPER acceptance |
| `fixtures/` | Test songs (mixes, stems, note lists, owner recordings) and recorded captions, with their licences |
| `installers/` | Windows (Inno Setup), macOS (pkg) and Linux (`install.sh`) packaging |
| `docs/` | Plan, progress, decisions, architecture, API, user guide, DAW setup, troubleshooting, notices, releasing, evaluations |
| `.claude/rules/` | Path-scoped rules for coding agents |
| `.github/workflows/` | CI, nightly, weekly, release and transcription-reference workflows |

## Licence

Proprietary. Copyright (c) 2026 bass1st. All rights reserved. See [LICENSE](LICENSE). Outside contributions are not
accepted ([CONTRIBUTING.md](CONTRIBUTING.md)).
