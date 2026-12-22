# Sideman clickable prototype (P1.3)

A browser prototype of Sideman's window, built from `design/UX_SPEC.md` and `design/tokens.json` for the owner's
review (P1.4) and as the reference for the UI tasks (P6.5, Phase 7). It is not shipped.

## Run it

From the repository root:

```sh
python3 -m http.server 8000
```

Open <http://localhost:8000/design/prototype/> in a current Chrome, Edge, Firefox or Safari. The prototype reads the
specification, the design values, the model manifest and the fixture songs from the repository at run time, so it needs
the repository root as the server's folder. Click once anywhere to allow audio.

## What it shows

Sideman's window at 960 × 640 inside a small simulated DAW, with every region, state and flow of the specification:

- Header: engine status chip with its popover, Settings.
- First run: welcome card, download strip (download, pause, resume, check, errors), first-ready toast and the
  three-step tour.
- Listen: *Grab from project* with the track picker, *Listen while playing* (waits for the DAW's Play, listens live,
  stops with the DAW or the loop), dropping a bounce (the harness offers one, or drop any audio file of your own), the
  song card with the tempo, time signature, key and style chips, the key chooser and "What Sideman heard".
- Describe: the instrument tiles, the suggestion carousel (re-ranked when listening finishes), the description editor
  with chips (toggle, remove, alternatives on right-click), the balance dots, the check line with rules G1–G8 and their
  fixes, the dimension menus with search and phrase tooltips, *Polish* with inline changes, *Variations* (⌘D or
  Ctrl+D), the guide, undo and redo.
- Generate: Quality, Takes, Length without a song (or the loop or time selection), More options, the progress ring
  with the phase list and time left, *Cancel*, the Sketch performer question, the reasons when Sideman cannot generate,
  and the errors.
- Takes: take cards with the ♪ chip and the notes preview, selection, *Compare* (A/B), *With song / Alone*, take level,
  the "Takes muted" badge, ▶ *Play from the take's start* (REAPER), dragging to reorder, to the trash zone and out onto
  the DAW's tracks (audio and MIDI), *Place on track*, *Fit to new tempo*, the card menu and the details popover.
- Settings, tooltips on every control (with the delays of §8), toasts, banners, keyboard shortcuts (§10), screen-reader
  announcements (§9.5), Reduce motion & effects, both themes, the narrow, short and large window sizes, and host
  scales from 75 % to 200 %.

## Where its content comes from

| Content | Source |
| --- | --- |
| Every word of Sideman's UI | `design/UX_SPEC.md`, read at run time by `js/spec.js`: tables with an ID column and copy defined inline as "Copy" (`id`). A missing ID stops the prototype with an error, so the prototype cannot drift from the specification. |
| Instruments, track-name keywords, seed vocabulary, phrase tooltips, ghost text, guide examples | The specification's tables (§1.1, §6.6, §7.2, §7.3, §7.5) |
| Colours, sizes, type, motion, timing, icons | `design/tokens.json`: `tokens.css` is generated from it by `tools/design/generate_tokens.py` (checked in CI); the icons and the Inter font come from `design/icons/` and `design/fonts/` |
| Component sizes on the welcome card and in Settings | `engine/models/manifest.json` |
| The project, the song and the takes | The fixture songs (`fixtures/songs/`): the DAW's tracks are a song's stems; the stem of the instrument Sideman plays is left out of them and stands in for the takes. An instrument the song does not have borrows the stem of the song with the closest tempo; the host action log says so. |
| What Sideman heard (style chip, "What Sideman heard", the ranking of suggestions) | `fixtures/captions/`, recorded with `ace-understand`: the 1.7B Arranger's captions on the graphics-card computer, the 0.6B Arranger's on the others (plan §8.7) |
| The key chip | The song's known key from `truth.json`, shown within a second like the key phase of the analysis (plan §8.11); a dropped file of your own gets "Key ?". The key estimator itself is task P4.6. |
| Suggestion cards | `content/suggestions.json`: six to eight per instrument, written from the specification's vocabulary and examples; each passes the description check with no hint and covers all four dimensions. The real template library is task P5.1. |
| Word lists of the description check, style words, genre families | `content/lexicon.json`; the engine's `guidance.json` and `vocabulary.json` replace them in P5.1 |

## The harness

The panel on the left is the prototype's own, not part of Sideman:

- **Project:** any of the 24 fixture songs and the name of Sideman's track (which picks the starting instrument, D18).
- **Host and computer:** REAPER with its functions or any other host; macOS, Windows or Linux (shortcuts and folder
  names); four computers by hardware tier (plan §8.7), which set the device, default quality, takes, download size and
  time per take.
- **Appearance and layout:** theme, the system's dark mode and reduced-motion settings, *Show tips and hints*, the
  controls that depend on P5.6 and P7.2, window sizes and host scale.
- **Simulation:** speed of simulated engine work (× 1, × 10, × 30), the Song input's state, failures to provoke, another
  Sideman generating, little disk space, a tempo change inside the song, the *Take playback* parameter.
- **Jump to a state:** 74 buttons that put Sideman straight into each state of §5 and each overlay.
- **Logs:** screen-reader announcements as they would be spoken, and the host and system actions the prototype cannot
  perform (opening folders, the setup guide, REAPER calls, save dialogs, file drags).

The bar above the window is the DAW: transport (Space plays and stops it, as in a DAW), tempo, time signature, loop and
time selection, and the bounces to drag onto Sideman. The tracks below the window receive dragged takes and notes.

## Owner decisions from the prototype

The prototype proposed two layouts that differ from the first version of the specification; the owner kept both on
2026-12-22, and `UX_SPEC.md` now describes them:

1. **The check line has its own line** under the guidance strip (D22). In the strip it had about 250 px at 960 px wide,
   and two hints shrank to a few letters each. In short windows there is no room for the extra line, so it sits in the
   strip there.
2. **More options opens in a popover** from its toggle, with segmented controls (D23). The row under the controls left
   the description editor less than two lines at 640 px.

Short windows also needed the Listen region to drop to 100 px and tighter spacing in Describe (§3.4). The mark in the
header (an accent tile with three bars) is drawn for the prototype; the plan names no logo. What Sideman heard on the
fixture songs is often wrong (`fixtures/captions/README.md`): the style chip and the suggestion ranking show this real
behaviour. The key comes from Sideman's own key estimator instead (plan §8.11, ADR-037).

## Reference screenshots

`python3 tools/design/export_reference.py` opens the prototype in headless Chrome and saves Sideman's window in every
state of "Jump to a state" to `design/reference/` (P1.4). It uses the page's URL parameters: `?list` writes the states
as JSON, and `?state=<label>&view=window&theme=dark&size=960x640` jumps to one state and shows only the window; the
page sets `data-ready` on its body when the state is in place.

## What is simulated

The engine's work runs on timers at the chosen speed: download, analysis, generation (phases and time left from the
chosen computer's time per take), notes, fitting and Polish. Polish reorders the phrases as sound, playing, feel and
style, drops vague words and words Sideman takes from elsewhere, and adds a phrase for each missing dimension; the
engine's Polish (P5.4) replaces it. Takes reuse the fixture stems, so their audio is a rendered part, not a generated
one. Exports, folders and the clipboard are logged, not performed.

## Files

| File | Content |
| --- | --- |
| `index.html`, `prototype.css`, `harness.css` | The page; Sideman's styles (from `tokens.css`); the harness's plain styles |
| `tokens.css` | Generated from `design/tokens.json`; do not edit |
| `js/spec.js` | Reads `UX_SPEC.md` and serves copy by ID, tooltips, per-OS wording and content tables |
| `js/content.js`, `js/guidance.js` | Instruments, vocabulary, suggestions and ranking; the description check, Polish and Variations |
| `js/audio.js` | Fixture loading, waveform peaks, the simulated DAW and Sideman's take playback |
| `js/app.js` | Sideman's state and every flow |
| `js/overlays.js`, `js/components.js`, `js/dom.js` | Tooltips, popovers, menus, toasts, slide-overs, announcements; shared components; helpers |
| `js/regions/*.js`, `js/panels/*.js` | The five regions; Settings, the guide, the welcome card and the tour |
| `js/harness.js`, `js/main.js` | The DAW and the review panel; start-up |
| `content/` | Suggestion cards and the word lists of the description check |
