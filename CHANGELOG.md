# Changelog

All notable changes to Sideman are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Repository foundation (P0.1): proprietary licence, contribution policy, developer README, agent instructions
  (`CLAUDE.md`, `.claude/rules/`), progress tracker and architecture decision records ADR-001…ADR-020.
- Pinned dependency submodules (P0.2): JUCE 9.0.7, acestep.cpp `dea01b4` with ggml `9b044a1`, melatonin_blur,
  Signalsmith Stretch 1.4.0 and Linear 0.6.4, r8brain-free-src 6.5, Catch2 v3.16.1; `tools/ci/verify_pins.py` gate.
- Prerequisite checker `tools/dev/check_prereqs.sh` (P0.3): packages, tool versions, LLVM 21 toolchain and runtimes,
  Vulkan devices, disk space, REAPER path, VS Code and Claude Code; prints the exact fix commands.
- Build system (P0.4): CMake presets for Linux development, CI on all three OSes and Clang sanitizer, coverage and
  fuzz variants; product identity in `cmake/Product.cmake`; strict warnings as errors; JUCE 9 and acestep.cpp with
  ggml (CPU variants and Vulkan loaded at run time); `sideman-engine` command line (`--version`, `--help`).
- Minimal real functionality (P0.5): `sideman-engine` with per-user storage folders, rotating log, single-instance
  lock, atomic discovery file, session token, `GET /v1/health`, `POST /v1/shutdown`, idle shutdown and crash
  marker; engine launcher and client; the Sideman VST3/AU plugin (main and "Song" sidechain buses, take gain, song
  monitor and take playback parameters, pass-through, versioned state) with a window showing the engine status and
  *Restart engine*; the engine embedded in the plugin bundle; `sideman-testhost`; `tools/ci/run_pluginval.py`.
- Fixture corpus (P0.6): 24 composed test songs, two per genre family, with mixes, per-instrument stems and exact
  note-level ground truth; tools to compose, render and verify them (`tools/fixtures/`).
- Model manifest and fetch tool (P0.7): `engine/models/manifest.json` (seven model sets pinned to one repository
  commit, with sizes and SHA-256), `tools/models/make_manifest.py` and `tools/models/fetch_models.py` (resumable,
  verified downloads into the per-user models folder).
- Continuous integration (P0.8): Linux, Windows and macOS builds with unit, integration and host-load tests, sanitizers,
  coverage, pluginval and auval, and the lint gates (`tools/ci/check_no_placeholders.py`, `check_ui_terms.py`,
  `coverage_gate.py`); the test host also loads AU plugins on macOS and checks the AU's song input through the Audio
  Unit API (mono or stereo song with a mono or stereo part, and the song input left unconnected).
- CLAP format (P0.9): `Sideman.clap` on Windows, macOS and Linux from the same plugin, with the engine embedded (a
  bundle on macOS; on Windows and Linux a single file in its own `Sideman/` folder with `Resources/` beside it); the
  test host hosts CLAP through the CLAP C API; `tools/ci/run_clap_validator.py` and clap-validator on every OS in CI.
- Licence notices: `docs/THIRD_PARTY_NOTICES.md`, generated from `tools/licenses/notices.yaml` and shipped in every
  plugin package.
- UX specification (P1.1): `design/UX_SPEC.md` with every state, flow and message, the description guidance, the
  tooltip catalogue, keyboard map, accessibility, motion and host variations, in final copy, and the owner's
  decisions on the choices the plan left open.
- Design values and assets (P1.2): `design/tokens.json` with dark and light themes that meet WCAG AA, the generator
  `tools/design/generate_tokens.py` and the generated `plugins/sideman/ui/DesignTokens.h`, the Inter font and the
  icon set (Lucide icons and Sideman's own instrument icons) with their licences.
- Clickable prototype (P1.3): `design/prototype/`, Sideman's whole window in the browser with the specification's
  copy, the design values, a simulated DAW built from the fixture songs and every state reachable from a review panel.
- Recorded captions (P1.3): what the music model hears in each fixture song with the 0.6B and the 1.7B Arranger, in
  `fixtures/captions/<arranger>/`, recorded by `tools/fixtures/record_captions.py`.
- Reference screenshots (P1.4): Sideman's window in every state of the prototype, in `design/reference/`, exported by
  `tools/design/export_reference.py`.
- Engine job system (P2.1): heavy, light and download workers; job states, progress, partial results, cancel, pause
  and resume; `POST /v1/jobs`, `GET /v1/jobs/{id}` with long-polling, pause, resume and cancel routes; JSON Schemas
  for the API embedded in the engine and checked by a built-in validator.
- Hardware probe and tiers (P2.2): the engine finds the processor, memory and graphics cards and chooses the device,
  model sets, default quality and memory budget for the computer; `GET /v1/system`; settings in
  `<app data>/settings.json` with `GET/PUT /v1/settings` (device, memory budget, default quality, idle shutdown); a
  store of measured timings per device for time estimates; `sideman-engine --probe`, recorded on every CI runner.
- Model manager and downloader (P2.3): `GET /v1/models` with every model set's status, sizes and folder;
  `POST /v1/models/download` starts a download that resumes after interruptions, can be paused and cancelled, checks
  free space first, verifies every file by SHA-256 and repairs truncated files; verified files are remembered so they
  are not hashed again; the models folder is kept out of Time Machine on macOS.
- Cache and file contract (P2.4): fixed places in the cache for song captures, results and analyses; the cache is kept
  within a size limit (`cache_limit_gb` in the settings, 8 GB by default), removing what was used least recently but
  nothing used in the last day, and never kept takes or exports; request paths are resolved and must stay inside the
  cache, kept takes or exports.
- Compute device selection (P3.1): the engine finds the processor or the chosen graphics device by its id for running
  the models; each build is checked for its backends (Metal on Apple Silicon, the Vulkan module on Windows and Linux).
- The models run inside the engine (P3.2): listening to a song, playing a part over it, writing a part without a song,
  polishing a description; one model task at a time, cancellable between steps, with progress per phase, measured
  timings, and every model unloaded after five idle minutes; the engine's diagnostics go to its log without any
  description.
- Analyze and generate jobs (P3.3): `audio.analyze` listens to a song and keeps its encoding for later generations;
  `audio.generate` plays one to three takes of a part over the song (or without a song) from the description, the
  host's tempo and metre and the key, exactly as the development plan's request rules prescribe; paths are checked when
  a job is submitted.
- Sample-rate conversion (P4.1): songs recorded at 44.1, 88.2, 96 or 192 kHz are converted to 48 kHz with 24-bit
  quality, keeping every sound in its place.
- Takes are locked to the song (P4.2–P4.5): their tempo is checked and corrected when it is more than 0.5 % off, a
  clear offset against the song's onsets is removed, they are cut to the song's length and brought to −18 LUFS with
  true peaks at most −1 dBTP; `audio.fit_tempo` fits an existing take to a new project tempo without changing its
  pitch.
- Key estimator (P4.6): Sideman finds the song's key itself, without the sound engine's files, within a second: from
  the audio (with drums and percussion set aside) and, after *Grab from project*, the MIDI notes; it reports how sure
  it is, the tuning, the next likely keys and where the song changes key; `audio.analyze` publishes the key first.
  `sideman-engine --estimate-key` and `tools/analysis/evaluate_keys.py` evaluate it.
- Vocabulary (P5.1): the words Sideman recognises in descriptions and in what it hears, by sound, playing, feel,
  style and shape, with the instruments they belong to, synonyms, phrases that tie a part to another instrument
  ("locked to the kick"), opposite pairs, the chip menus and example text of every instrument, and the sounds used
  for notes; checked on everything the sound engine heard in the fixture songs and their single instruments.
- Template library (P5.2): 282 ready descriptions for the ten instruments across the twelve genre families, each with
  chips that offer alternatives for its sound, playing, feel, genre and style.
- Suggestions (P5.3): `audio.analyze` reports the song's genres, moods, energy and the instruments heard;
  `POST /v1/prompts/suggest` ranks the templates for the chosen instrument by the song's style, mood and energy, the
  parts it already has and the host tempo, and fills the genre and feel chips from the song.
- Polish (P5.4): the `prompt.polish` job rewrites a description in the sound engine's own phrasing, as text only.
- Description check and guide (P5.5): `POST /v1/prompts/check` lights the four balance dots and gives hints with
  one-click fixes when a description names the tempo, key or time signature, vocals, other instruments, opposite
  words, a feel that fights the tempo, too little or too much, or a negation; `GET /v1/prompts/guide` serves the
  "How to describe a part" guide and the chip menus; polished descriptions are checked before they are offered.
- Host position and tempo map (P6.1): the plugin follows the host's position on every audio block without blocking,
  and converts between seconds, beats and bars as REAPER does, including gradual tempo changes and odd time
  signatures; `tools/reaper/record_tempo_maps.py` records REAPER's own conversions for the tests.
- REAPER integration (P6.2): in REAPER the VST3 plugin reads the project's tracks, time selection and tempo map,
  mixes tracks down, takes the MIDI notes of the grabbed tracks for the key estimator and makes its edits undoable in
  one step; `tools/reaper/run_acceptance.sh` checks it inside REAPER.
- The CLAP version of Sideman reaches REAPER's features too: grabbing tracks, notes, the tempo map and undoable
  edits work in REAPER for both the VST3 and the CLAP version (P6.2).
- Reliable jobs (P6.3): each plugin instance follows its jobs in the background, also while its window is closed;
  when the sound engine stops during a job, the job says so, the engine starts again, and the job can be retried.
- Takes and project state (P6.4): Sideman remembers each take with its description, seed, quality and tempo, keeps
  the takes of a saved project in its own folder, exports copies that are never cleaned up, can store takes inside
  the project, and saves what it can from damaged project state instead of losing it.
- Motion (P6.5, in progress): every animation follows the design's durations and easings, and *Reduce motion &
  effects* follows the operating system's setting by default.
- Generation settings study (P5.6, in progress): the sound engine can be started for the study, which varies the
  settings Sideman's descriptions are generated with and measures how strongly each take is the requested instrument
  (the plugin never uses this); `tools/prompts/evaluate.py` runs the study over fixture songs, resumably.
- The plugin plays the active take with the song, following the host's position, and keeps the song, its analysis,
  the description and the takes with the project (P7.2–P7.6, in progress).
- The plugin window (P7.2–P7.6, in progress): the four steps Listen, Describe, Generate and Takes. Drop or grab
  a song and see its tempo, metre, key and style; pick an instrument, write or pick a description with live
  checking and one-click fixes; choose quality and the number of takes, follow progress and cancel; play,
  switch, export (drag out or menu) and delete takes, with the take level and *With song* / *Alone*.
- First run (P7.1, in progress): a welcome card shows what this computer will use, the download size and folder and
  the free space; the download runs in the sound engine with progress, speed and time left, pause and resume (also
  after the DAW was closed), and a toast when it is done. Download problems show a banner with their fix.
- Generating without a song: Sideman plays the part on its own at the project tempo, over REAPER's time selection
  or the loop, or for a chosen length from the bar at the playhead; the first time it offers the Sketch performer's
  download and then generates.
- Listen while playing (P7.2): Sideman records its Song input (the sidechain) from the next Play until the DAW
  stops, the loop ends or 4 minutes pass, with a live waveform, the elapsed time and Stop; it warns when nothing
  reaches the Song input, and the song is then analysed like a dropped one. Saving the project keeps its takes
  out of the cache (P7.8).
- Takes (P7.6, in progress): delete with Undo, Details (description, quality, performance, tempo, metre, key,
  when), Copy description, Show in folder, an "Audio missing" card with Remove; drag-out and *Export audio…*
  write a 24-bit WAV at the host's rate named after the instrument, tempo, key and take; in REAPER *Place on track*
  (copied into the project's media folder, one undo step) and ▶ play from the take's start; a toast when a
  generation is cancelled instead of an error.
- A dropped bounce is placed where it starts ("At the playhead (bar 17)" or "At bar 1") with the tempo and metre
  there; dragging a file over the window says whether it can be used. *More options* keeps a performance (Keep
  #seed) or makes a new one each time; *Refine this take* loads a take's description and quality and keeps its
  performance (P7.2, P7.5, P7.6).
- Fit to new tempo: a take made at another tempo than the project's shows "Tempo changed"; the badge, its menu
  item or *Fit all to {bpm} BPM* stretch it to the project tempo while the old version keeps playing, and it
  stays on its beat. A "Takes muted" badge shows while take playback is off. The key chip opens a chooser of
  the 24 major and minor keys or *Let Sideman decide*, and keys are written with ♯ and ♭. The engine chip opens
  the engine popover with its status, device, error, *Restart engine* and *Sound engine settings* (P7.6, P7.3,
  P7.1).
- Every interactive control carries its tooltip from the catalogue (P7.9, in progress); a test walks the window in
  its states and fails on any control without one.
- Tooltips appear after 600 ms in Sideman's look (title, body, and the tip line in the accent colour); *Show tips
  and hints* in Settings → Help hides the tip lines and the tour. The first-session tour (three coach marks over
  Listen, Describe and Generate with Takes; Next, Skip, Done, Esc) starts once the sound engine is ready, and
  *Show the tour again* replays it (P7.9).
- Compare: the selected take is A and the next card clicked B; clicking them or ←/→ switches at the same song
  position, and every switch crossfades over 5 ms so it never clicks. Takes are reordered by dragging a card along
  the tray (Alt+←/→ with the keyboard) or deleted by dropping it on the trash zone; dragging it out of the window
  still places the WAV in the DAW (P7.6).
- Notation (P8.4, P8.5, in progress): `sideman-notation` quantises a take's notes into a score (straight 16ths or
  8th-note triplets per beat, swing written straight, ties at bar lines and beats, rests, chords and a second
  voice, octave clefs for bass and guitar, a grand staff for keys, spelling by key) and writes the notes JSON
  (`notes.schema.json`), Standard MIDI Files (as played or quantised, with pitch bends) and MusicXML 4.0 scores;
  `tools/ci/validate_musicxml.py` and `check_smf.py` check every file the tests write (ADR-062).
- Transcriber (P8.1, P8.2, P8.3 in progress): the engine embeds the transcription model's weights and runs it
  natively (constant-Q front end, harmonic stack, the three convolutional branches), matching the reference stage by
  stage, about 30 times faster than real time on one core, with windows in parallel and cancellable (ADR-063).
- Notes of a take (P8.3, P8.6): note events with tuned profiles per instrument (pitch range, thresholds, single-line
  cleanup of bass lines), the key from the notes when the project has none, and `audio.transcribe`, which writes
  `<take>.notes.json` (played notes, quantised notation, statistics) beside a take (ADR-064).
- Notes in the window (P8.7): each pitched take's ♪ chip shows its notes being written out, then shows them as a
  piano roll with the playhead (click or N) and drags them into the DAW as MIDI. The take menu exports MIDI and
  MusicXML scores, writes the notes out again and, in REAPER, places them on a new track below. Settings → Notes
  chooses automatic notes, MIDI timing (as played or quantised) and pitch bends. Projects keep each take's notes;
  older projects are migrated (ADR-065).
- Under Quality, Generate shows how long a take of the song takes on this computer ("About 3 min per take"), or
  "Timing appears after the first take" before one was measured: `GET /v1/estimate` (P7.5).
- Settings (P7.7, in progress): a slide-over from the header with the sound engine's folder and components (status,
  Download, Repair, total on disk), the device, default quality and memory budget, *Hear the first take
  automatically*, *Embed takes in this project* (a project opens complete on another computer), theme (dark,
  light, match system), Reduce motion & effects, the version, the licence notices and *Copy diagnostics*. New
  windows start with this computer's quality and number of takes; computers with little memory are held to
  60-second parts with the reason shown.
- Release workflow and installers (P9.1–P9.4, in progress): a version tag builds and tests everything, then
  publishes a Windows installer (Inno Setup; the uninstaller asks before removing the sound engine's files and kept
  takes), a macOS package (VST3, AU and CLAP, with the quarantine instructions), a Linux archive with `install.sh`
  (this user or every user, uninstall, glibc check), checksums, the licence notices and the notes from this file;
  run by hand it rehearses without publishing.
- UI kit (P6.5, in progress): Sideman's own look in a dark and a light theme with the Inter typeface and Sideman's
  icons, the balance dots, buttons, description check line, description chips, segmented controls, toggles, sliders, song chips, instrument tiles, suggestion cards, the progress ring, the phase list and banners
  (screen readers hear whether chips, toggles and segments are on); effects step down by themselves when the
  computer cannot draw them quickly enough; a component gallery for design review (a development tool, not part of
  the product).
- Take cards follow the approved design: number, instrument, quality and length over a mini waveform, the ⋯ menu,
  the ♪ chip, and badges and progress on the waveform; the tray scrolls sideways when the takes don't fit (P7.6).
- Settings → Sound engine can delete a downloaded component (after a confirmation; files another component uses stay)
  to free disk space; Sideman downloads it again when it's needed (P7.7, ADR-067).
- Documentation (P11.1): a user guide, a DAW setup guide with the sidechain routing of each host and a troubleshooting
  page, installed with the plugin and opened from Settings → Help → *User guide* and from the Listen hint's *How to set
  it up*; architecture and API overviews for developers.
- A nightly smoke test opens and exports every score the notation tests write with MuseScore Studio (P8.5).
- Fuzzing (P10.3): libFuzzer targets for saved states, notes files (and the MIDI and scores written from them), WAV
  files, API request bodies and the transcriber's weights; a nightly workflow runs them with the transcription accuracy
  test (ADR-066).
- The description editor shows its phrases as chips (click to turn one off or on, × to remove it, right-click for
  alternatives), underlines them and the words a hint is about; "+ Sound", "+ Playing", "+ Feel" and "+ Style" open
  searchable menus of the instrument's phrases (also from an empty balance dot and the "Add…" hint); Variations
  (Ctrl/Cmd+D) offers three versions of the description; undo and redo cover typing, chips, suggestions, fixes and
  variations; ‹ › page through the suggestions and ↻ shows a new set; choosing an instrument loads its top suggestion
  into an empty or unchanged description. The description check also returns the chips (P7.4).
- Generate shows its shortcut (Ctrl+Enter, ⌘↩ on macOS) and Ctrl/Cmd+Enter generates from anywhere in the window;
  Quality, Takes and Length show their labels when the row has room; *More options* has its icon and chevron; the
  reason Generate is waiting is shown under Quality (P7.5).
- *How to describe a part* (ⓘ beside the Describe heading, or Settings → Help): a slide-over for the selected
  instrument with an instrument switcher, the four dimensions with examples, what works well and what to avoid, and
  examples that load into the description with one click (P7.4).
- The header shows the Sideman mark. The Takes tray uses the window's width as designed: "Takes" with the count and
  the playback controls above the cards, and under them "Press Play in your DAW to hear Take n with your song." until
  the DAW first plays, with *Place on track* or the drag hint (P7.6).
- The song card shows the section's time in the project ("0:12–0:46") over its waveform and its place in the project
  under it; its tooltip gives the length and how the song was captured (P7.3).
- Keyboard: ←/→ choose the previous or next take from anywhere their keys are free, N shows or hides the selected
  take's notes, Esc closes the tour, the guide or Settings, and Ctrl/Cmd+C on a take card copies its description
  (UX_SPEC §10).
- Screen readers hear when the song's analysis ends, takes arrive, notes are ready, the sound engine's download is
  done, and a take is placed or deleted, at most one announcement every two seconds; the song card and the take cards
  read their details aloud (UX_SPEC §9.5, §11). *More options*' chevron points up while its popover is open.
- The tempo chip warns when the project's tempo is outside 30–300 BPM (Sideman plays at half or double and fits the
  part), and the time signature chip when Sideman plays the metre as another; their tooltips say how (UX_SPEC §6.5).
- In REAPER a caption under *Grab from project* says what it reads: the time selection, the loop, the first 4 minutes
  or the whole project, following changes in REAPER; the ▾ beside it opens *Tracks Sideman hears*, where the tracks
  Grab reads are ticked (muted ones left out until ticked), with *All* and *None*; the choice is kept with the project
  (UX_SPEC §6.2).
- *Replace* no longer drops the song at once: the ways in show while the song stays until a new one is captured,
  *Cancel* brings the song card back, and a new song says "New song ready. Your takes are kept." The style chip
  opens *What Sideman heard*, the full description from listening (UX_SPEC §6.5).
- The key chooser is a grid of the 12 keynotes in a Major and a Minor row with *Let Sideman decide* and the tip for
  modal songs; a key the user chose shows a pin, is kept with the project and is no longer replaced when the song's
  analysis finishes. When the song changes key the chip says "{key} · changes key" with the amber icon, and its
  tooltip lists the keys with their times in the project (UX_SPEC §6.5).
- The suggestion carousel works from the keyboard: ←/→ move between the cards and turn the page at either end, Home
  and End go to the first and last card; Home and End choose the first and last take in the tray.
- *Polish* (ADR-052): the button beside Variations rewrites the description for the chosen part, shows a spinner and
  "Polishing…" (typing cancels it), then shows the changes over the text (removed words struck through, added words
  underlined) with *Keep mine* and *Use this*; the balance dots and the check line show the polished version. The
  engine frames the description as a single part and drops the rewrite's phrases that name other instruments or
  vocals. A failure says so in the check line, with *Try again*.
- The window follows the host's scale factor from 75 % to 200 % and keeps within that range (UX_SPEC §3.1).
- While the sound engine is not ready, the suggestions show the last ones Sideman received for the instrument, or its
  built-in starting points (UX_SPEC §5.4); the engine's own replace them once it answers.
- A new Sideman chooses its instrument from its track's name (UX_SPEC §6.6, ADR-069) when the name holds exactly one
  instrument's keyword ("Bass DI", "Gtr 2", "Keys"); the keywords are part of the prompt vocabulary and built into the
  plugin, so this works before the sound engine starts. Otherwise the window waits for a choice: no tile selected,
  "Choose the instrument Sideman should play." in place of the suggestions, the description editor disabled and
  *Generate* disabled with "Choose an instrument first."

### Changed

- The sound engine builds for macOS 11 and later with Xcode 26 (ADR-061), the plugin's code builds with MSVC and
  GCC 13 again, and REAPER's tempo map is read without inserting at the front of a list. The cache's last-use time
  comes from its files, so it is the same on Windows, where a folder's time cannot be set.
- Deleting the active take stops it playing; quality, takes and the description are kept with the project also
  before a song is captured.

- The CLAP wrapper comes from the owner's fork of clap-juce-extensions (`c1e6aa1`: upstream `86d8ada` and an
  accessor for the plugin's CLAP host, offered upstream), which the REAPER features of the CLAP version need.

- Engines use ggml's own thread pool instead of OpenMP (measured equally fast, ADR-043): no OpenMP runtime is needed
  on users' computers.

- Development plan revision 6: the CLAP format alongside VST3 and AU (F-18, task P0.9, ADR-029).
- Development plan revision 8: the key estimator is accepted on the owner's labelled real recordings (at least 30,
  with the confidence threshold chosen by leave-one-out); the fixture songs, several of them labelled by their first
  chord, become a regression check (ADR-048).
- Development plan revision 7: the song's key comes from Sideman's own key estimator (F-19, §8.11, task P4.6, ADR-037);
  the model's listening provides only the caption. The UX specification and the prototype fill the key chip first.
  The estimator also reports a key timeline, so a song that changes key is marked on the key chip with advice to
  generate each part separately, and scores change key signature; the settings study (P5.6) measures what to send
  when the key is unsure or changes.
- The engine's log route for compute-library messages ends with the log, so messages written at process exit no longer
  reach a destroyed log.
- The engine starts on macOS: the plugin launches it with `posix_spawn`, so the kernel closes inherited descriptors
  (closing them one by one never ended once JUCE had raised the descriptor limit to unlimited).
- The engine reports ready at once and loads its compute backends in the background; `GET /v1/health` lists them once
  they are loaded (the Metal backend compiles its shaders while it registers, which can take many seconds).
- The fixture and manifest tools write LF line endings on every OS.
- `tools/design/generate_tokens.py` also writes the prototype's style sheet `design/prototype/tokens.css`, and its
  `--check` covers both files.
- UX specification §3.4: in short windows the Listen region drops to 100 px and the Describe region tightens its
  spacing, so the description editor keeps two lines.
- UX specification D22 and D23 (owner decisions after the prototype): the description check line has its own line under
  the guidance strip, and More options opens in a popover with segmented controls.
- JSON values compare numbers by value (`4` equals `4.0`), so the engine's schemas accept a fixed number written either
  way.

### Fixed

- Choosing a long take, or opening a project with one, no longer freezes the window while the take is prepared for
  playback: it loads in the background.
- A take plays at the right speed and pitch when the DAW changes its sample rate, or sets it only after the project
  has opened (the take is prepared again at the new rate).
- A damaged notes file can no longer upset the MIDI and score writers: the notes reader refuses values outside the
  ranges a notes file can hold (found by fuzzing).
- Short and narrow windows keep every control (UX_SPEC §3.4): below 600 px high the Listen region and the tray shrink,
  the tiles and suggestion cards get shorter, the check line moves into the guidance strip and the description keeps
  two lines; below 900 px wide the instrument tiles scroll sideways with fade edges and keep the chosen one in view.
  At the smallest size, 760 × 520, the description editor and its chips were hidden before.
- On Linux and macOS, the sound engine closing a connection while Sideman sends to it can no longer end the DAW: the
  request fails and Sideman carries on.
- A take keeps the instrument it was generated for when another instrument is chosen while it is written.
- A description written while the suggestions are still loading is no longer replaced by the top suggestion when
  they arrive.
- Variations is unavailable until an instrument is chosen.
- *Polish*'s changes read as stretches: the words struck through, then the words that replace them, kept apart by a
  space and marked without their surrounding spaces.
- The window opens faster after the first time (its typeface stays loaded), and a long, dense take's notes preview
  draws in under a millisecond.
- "between the beats", "on the beat" and "ahead of the beat" are timing, not drums: the check no longer says a bass
  description mentions another part for them.
- *Compare* is a toggle button with its icon, as designed. Popovers (key chooser, phrase menus, variations, take
  details, More options) close with the Sideman window that opened them, also when the plugin is removed (ADR-069).
- A take that waits for another Sideman's to finish says "Waiting for another Sideman to finish…" as its first phase
  (UX_SPEC §6.15).
- Removing Sideman from a track while it writes a take or its notes now stops that work in the sound engine, which
  other Sideman instances share; before, the engine went on for minutes for an instance that was gone.
- Typing in the description is no longer lost when Sideman updates something else at the same moment (for example
  while a take is being written): the editor took the session's older text for a change made elsewhere.
- The nightly MuseScore check runs MuseScore under a virtual display, which it needs even to convert scores.
- The plugin validators (pluginval, clap-validator) also stop a sound engine that was still starting when they
  finished, and wait until it lets go of its lock, so the Windows job no longer fails removing its temporary folder.
- The plugin window no longer crashes when it opens on a computer without a display server's monitor information (the
  suggestion carousel asked the monitor for the window's width before it was in the window).
- Starting the sound engine right after it stopped no longer waits 20 s and fails: the plugin starts it again once
  the stopping engine has let go of its lock.
