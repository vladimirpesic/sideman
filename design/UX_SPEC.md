# Sideman UX specification

Status: task P1.1 of the development plan. The open choices were decided by the owner on 2026-12-22 (§14), and two
layouts after the prototype (P1.3, D22 and D23); the specification as a whole is approved with the prototype in P1.4.

This document turns plan §5 (user experience), §6.8–§6.9 (description guidance) and Appendix J (guidance content) into
a complete specification of the plugin's screens, states, flows and copy. It also draws on plan §2 (product), §6.7
(how a request is built), §8.5 (data flow), §8.9 (storage) and §8.10 (notes). Where the plan leaves a choice open,
§14 records the owner's decision. The clickable prototype (P1.3) is built from
this document, and the plugin's UI tasks (P6.5, Phase 7, P8.7) implement it.

## 1. How to read this specification

### 1.1 Copy conventions

- Text shown in the *Copy* columns and in quotation marks is the **final copy**. `{braces}` are filled at run time.
  Copy follows plan §5.8: plain language, Sideman-only words, every error says what happened, why and what to do.
- **String IDs** name where the copy lives: `ui.<area>.<name>` for labels and buttons, `msg.<area>.<name>` for
  messages and toasts, `err.<name>` for errors, `phase.<name>` for progress phases, `a11y.<name>` for screen-reader
  announcements, `tip.<area>.<control>` for tooltips (plan §6.8 item 10) and `hint.<rule>` for description check hints.
  UI copy goes into `plugins/sideman/ui/Strings.h`; content-library text (templates, chips, guidance, the check hints)
  comes from `engine/prompts/*.json`.
- **Case:** sentence case everywhere (only the first word and names capitalised). Step headings are written "Listen",
  "Describe", "Generate" and rendered in the section-heading style (capitals at caption size with wide letter spacing;
  the font has no small capitals).
- **Ellipsis:** a label ends in "…" when the action asks for more input before it acts (*Export audio…*); a status
  ends in "…" while something is in progress ("Listening…").
- **Shortcuts** are written per OS: "Ctrl+Enter" on Windows and Linux, "⌘↩" on macOS. In this document they appear as
  "Ctrl/Cmd+Enter".
- **Numbers** are formatted for the user's locale. Sizes use decimal units with one decimal below 10 ("4.4 GB",
  "709 MB", "12.3 MB/s"). Song positions and lengths use minutes and seconds ("0:32", "3:05"). Tempo is a whole number
  ("96 BPM"). Keys use the musical symbols ♯ and ♭ ("F♯ minor", "B♭ major").
- **Estimated times:** under a minute: "Less than a minute"; 1 to 59 minutes: "About {n} min"; an hour or more:
  "About {h} h {m} min". Followed by "left" for work in progress and "per take" for estimates before generating.
- **Folder actions** are named per OS: "Show in Finder" (macOS), "Show in Explorer" (Windows), "Show in Files"
  (Linux). This document writes "Show in folder".
- **Instrument names** have a short label for the tiles and a full name for everything else:

| Track (request) | Tile label | Full name (`{Instrument}`) | Part phrase (`{part}`) | Notes written out |
| --- | --- | --- | --- | --- |
| drums | Drums | Drums | drum part | no |
| bass | Bass | Bass | bass part | yes |
| guitar | Guitar | Guitar | guitar part | yes |
| keyboard | Keys | Keys | keys part | yes |
| strings | Strings | Strings | string part | yes |
| synth | Synth | Synth | synth part | yes |
| brass | Brass | Brass | brass part | yes |
| woodwinds | Winds | Woodwinds | woodwind part | yes |
| percussion | Perc | Percussion | percussion part | no |
| fx | FX | FX | effects part | no |

`{instrument}` is the full name in lower case ("woodwinds"), except at the start of a sentence. An instrument whose
notes are switched off after the notes evaluation (P8.8) behaves like the instruments marked "no".

### 1.2 Conditional items

Some controls exist only if a later task confirms that they work. They are marked in this document:

- **Conditional (P5.6):** kept only if the generation settings study shows a reliable, audible effect (plan §6.11):
  *Follow description*, *Variation*, *Avoid*, the *+ Shape* menu and rule G8. Removed controls leave no gap: the
  remaining controls close up.
- **Conditional (P7.2):** the note about effects on *Grab from project* depends on whether REAPER's track reading
  includes effects.
- **REAPER:** shown only when Sideman runs in REAPER with access to REAPER's functions (VST3; CLAP once task P6.2 has
  added it; AU after verification in P6.2). Everywhere else these controls are absent, not disabled (§13).

## 2. Principles and voice

### 2.1 Principles

1. **Three steps, one screen:** Listen, Describe, Generate, top to bottom. Advanced settings stay out of the way.
2. **Never a blank page:** every state shows the next action; choosing an instrument fills in a description.
3. **Honest progress:** plain-language phases, a measured time estimate and *Cancel*. Closing the window never
   cancels work.
4. **Direct manipulation:** takes are objects to audition, compare, drag and place.
5. **Calm, premium look:** dark by default, restrained colour, depth from blur and soft shadow, motion that explains
   state changes.
6. **Respect the host:** shortcuts work only while Sideman has keyboard focus, and Sideman never takes Space (the
   DAW's transport key) except while typing in the description.
7. **Stable layout:** hints, progress and badges appear in reserved space. Nothing that appears moves the description
   editor, the *Generate* button or the takes.

### 2.2 Voice

- Short, concrete, second person, musical words a session player would use (plan §6.10).
- Sideman is the one who plays: "Sideman is writing the bass part", "Sideman heard D minor".
- Name things by what they do: *sound engine*, *listening*, *writing the part*, *writing out the notes*, *placing*.
  Engine parts are *Core*, *Arranger*, *Performer* and *Sketch performer*.
- Never name the models, libraries or techniques behind Sideman, model files, the download host or graphics
  interfaces (plan §5.8). Engine error text is never shown; errors map to the copy of §9.4.
- Examples describe genres and eras, never specific artists.

| Use | Avoid |
| --- | --- |
| take, part, song, description, suggestion | prompt (except in this document), output, sample |
| sound engine, engine files | model, weights, server |
| listening, writing the part, rendering audio, locking to the grid | analysing latents, inference, steps |
| writing out the notes | transcription |
| processor, graphics card (CPU, GPU in the compact status label) | backend names, graphics interface names |

## 3. Window and layout

### 3.1 Window

- Default size 960 × 640 at 100 % scale; resizable from 760 × 520 to 1600 × 1100. The size is stored with the
  project. Scale follows the host's scale factor, from 75 % to 200 %.
- Five regions, top to bottom, separated by hairlines. Heights at the default size:

| Region | Height at 960 × 640 | Contents |
| --- | --- | --- |
| Header | 48 | Sideman mark and name, engine status chip, Settings button |
| Listen | 120 | Step heading, Listen actions or song card |
| Describe | 268 | Step heading with ⓘ guide, instrument tiles, suggestion carousel, description editor, guidance strip (balance dots and dimension menus) and check line |
| Generate | 76 | Step heading, Quality, Takes, *More options*, *Generate*; progress replaces the controls while generating |
| Takes | 128 | Takes tray (empty-state text until the first takes exist) |

- The Describe region takes extra height when the window grows (the editor gets more lines); the other regions keep
  their heights. Extra width goes to the carousel (more cards) and the takes tray (more cards in view).

### 3.2 Regions

- **Header:** "Sideman" with the mark at the left; the engine status chip and the Settings button (gear icon) at the
  right. Clicking the status chip opens the engine popover (§6.1.5).
- **Listen:** before there is a song, the three ways in (*Grab from project* in REAPER, *Listen while playing*, and
  the drop hint "or drop a bounce"). With a song, the song card: waveform of the captured section, its position in the
  project, and the song chips (tempo, time signature, key, style). A small "Replace" text button at the right edge of
  the card returns to the three ways in without removing the current song until a new one is captured.
- **Describe:** the instrument tiles (one row of ten), the suggestion carousel (cards, ‹ ›, ↻), the description editor
  (text with chips and the *Polish* button), and under it the guidance strip: four balance dots on the left and the
  dimension menus ("+ Sound", "+ Playing", "+ Feel", "+ Style") at the right end. The check line has its own line under
  the strip (D22); in short windows it moves into the strip, between the dots and the menus (§3.4). The strip and the
  check line always have their height reserved.
- **Generate:** Quality (Draft, Good, Best), Takes (1, 2, 3), the *More options* toggle (it opens the More options
  popover, D23) and the *Generate* button with its shortcut. While generating, the controls cross-fade into the progress ring, the phase list, the time
  estimate and *Cancel*.
- **Takes:** the tray header ("Takes" with a count, *With song* / *Alone*, the take level slider, *Compare*, and the
  "Takes muted" badge when take playback is off) and a horizontally scrolling row of take cards. The tray footer holds *Place on track* (REAPER) or the drag hint (other
  hosts).

### 3.3 Overlays

| Overlay | Used for | Placement and behaviour |
| --- | --- | --- |
| Slide-over panel | Settings, *How to describe a part* guide | Slides in from the right edge (360 px wide, full height under the header); glass surface; Esc or the close button closes; focus moves into the panel and returns to the opening control afterwards. Only one slide-over at a time. |
| Popover | Engine status, key chooser, take details, variations, More options, Grab track picker, drop position | Anchored to its control with a small arrow; glass surface at elevation 2; closes on Esc, on outside click and when its control scrolls away. |
| Menu | Take card ⋯, chip alternatives, dimension menus | Like a popover; arrow keys move, Enter chooses, typing filters menus with a search field. |
| Banner | Errors and warnings that need an action | Inline at the top of the region the problem belongs to (header for engine problems); pushes nothing: it overlays the region's top edge inside reserved space and has a fix button and ×. |
| Toast | Confirmations with an optional action (*Undo*, *Show in folder*) | Bottom centre above the tray; 6 s (10 s when it carries *Undo*); hover pauses the timer; at most one at a time, a new one replaces the old one. |
| Tooltip | Every interactive control (§8) | Glass panel at elevation 2, at most 280 px wide; title, body, optional Tip line in the accent colour, shortcut at the right. |
| Coach mark | The first-session tour (§6.16) | Dims the window except the highlighted region; one sentence; *Next* and *Skip*. |
| Drag image | Take and ♪ chip drags | A translucent snapshot of the card or chip that follows the pointer. |

Stacking order, lowest first: regions, banners, popovers and menus, slide-overs, toasts, tooltips, coach marks, drag
image. A slide-over closes open popovers and menus. Tooltips never appear while a menu is open or while typing.

### 3.4 Resizing

- **Narrow (760–899 px):** the carousel shows two cards instead of four; the instrument tiles become a row that
  scrolls with fade edges and keeps the selected tile in view; Quality and Takes show their segments without the
  "Quality" and "Takes" labels (the labels remain the accessible names); the tray shows about three cards.
- **Short (520–599 px):** the description editor shows two lines and scrolls; the tray height drops to 112 px; the
  song card's waveform height drops from 40 to 28 px, so the Listen region drops from 120 to 100 px; the Describe
  region tightens its spacing, the suggestion cards show their title and description on one line, and the check line
  moves into the guidance strip (measured in the prototype, P1.3: without these the editor gets less than two lines at
  760 × 520).
- **Large (≥ 1280 px wide):** the carousel shows up to six cards; the tray shows more cards; nothing else grows.
- No region ever disappears; nothing reflows into a second column.

## 4. Components

Visual values (colours, radii, spacing, type sizes, motion durations) come from plan §5.5 and are finalised as
named values in `design/tokens.json` (P1.2). Component states are named below; every interactive component also has
a keyboard focus state (2 px accent focus ring outside the shape) and a disabled state (40 % opacity, no hover, a
tooltip that gives the reason).

| Component | Anatomy | States | Notes |
| --- | --- | --- | --- |
| Primary button | Accent fill, label, optional shortcut hint | default, hover, pressed, focused, disabled, busy (label replaced by a spinner) | One per region at most: *Download*, *Generate*, *Place on track*. |
| Secondary button | Surface-2 fill, hairline border | default, hover, pressed, focused, disabled | |
| Text button | Label in accent or secondary text | default, hover (underline), pressed, focused, disabled | Inline actions: "Replace", "Show in folder". |
| Icon button | 28 × 28 hit area, icon 16 px | default, hover, pressed, toggled, focused, disabled | Always has a tooltip and an accessible name. |
| Segmented control | 2–3 segments, sliding selection pill | default, hover per segment, focused, disabled | Quality, Takes, *With song* / *Alone*, the *More options* choices. Arrow keys move the selection. |
| Toggle | Track and thumb, label at the left | on, off, focused, disabled | Settings. |
| Slider | Track, thumb, value readout | default, dragging, focused, disabled | Memory budget, take level. Arrow keys step; Shift+arrow steps finer. |
| Song chip | Icon, value | default, hover, focused, warning (amber icon), loading (skeleton shimmer) | Tempo, time signature, key, style. Only the key chip opens a chooser; the others show their information in a tooltip. |
| Description chip | Label, × | on, off (dimmed, label struck through), hover, focused, menu open | Click toggles; × removes; right-click or the menu key opens alternatives. 120 ms morph between states. |
| Instrument tile | Icon, short label | default, hover, selected (accent fill), focused | One row of ten; arrow keys move, Enter selects. |
| Suggestion card | Title (one line), description (one line, ellipsis) | default, hover, loaded (accent outline: its description is in the editor), focused, skeleton | Cross-fades in place when suggestions are re-ranked. |
| Description editor | Multi-line text with highlighted chip phrases, chip row, *Polish*, character counter | empty (ghost text), editing, focused, polishing, showing changes (diff), disabled | §6.7. |
| Balance dots | Four labelled dots: Sound, Playing, Feel, Style | empty (outline), lit (fill, 200 ms) | Clicking an empty dot opens that dimension's menu. |
| Check line | Up to two hints; each: icon, text, fix button, × | warning (amber icon), tip (neutral icon), empty | Reserved height of one line; a second hint shares the line, truncated with its full text in the tooltip. |
| Progress ring | Circular progress with a percentage or an indeterminate sweep | determinate, indeterminate, done (tick), cancelled | Replaces *Generate* while generating; small version on the ♪ chip and on take cards that are being fitted. |
| Phase list | 3–5 lines; done (tick), current (bold, animated dots), upcoming (secondary text) | | Next to the ring. |
| Take card | Number, instrument icon, quality label, mini waveform, length, ♪ chip, ▶ (REAPER), badges, ⋯ | default, hover, selected (accent outline), playing (moving playhead), lifted (dragging), new (dot), tempo changed (badge), fitting (ring), missing file (placeholder waveform) | §6.9. |
| ♪ chip | Note icon on a small pill | writing (ring), ready, showing notes (inverted), failed (warning colour), off (hollow, when *Write out notes automatically* is off) | Click toggles the notes preview; drag starts a MIDI drag; absent for instruments without notes. |
| Notes preview | Piano roll in place of the card's waveform | | Pitch lanes with the lowest and highest note named; the playhead runs through it as through the waveform. |
| Waveform view | Peaks at the needed resolution | default, live (listening), skeleton | Song card, take cards. |
| Toast | Icon, one line, optional action | entering, shown, leaving | §3.3. |
| Banner | Icon, what and why, fix button, × | warning, error | §3.3. |
| Slide-over | Title, close button, scrolling body | | §3.3. |
| Popover and menu | Glass surface, arrow, items | | Items have icons only where they help recognition. |
| Tooltip | Title, body, Tip line, shortcut | | §8. |
| Coach mark | Highlight cut-out, bubble with one sentence, *Next*, *Skip*, step dots | | §6.16. |

## 5. States

Plan §5.4 lists the main states; this section gives each one its final copy and adds the states the flows of §6 need.
States of different regions combine (for example *Downloading* with *Ready* in Describe); §5.8 sets what wins where
they meet.

### 5.1 Sound engine status

The status chip in the header always shows one of these. The first three strings, and "Engine ready", already exist
in `Strings.h` (P0.5).

| Status | Chip copy | Dot | ID | Click |
| --- | --- | --- | --- | --- |
| Not started (window just opened) | Sound engine not started | grey | `ui.engine.notStarted` | engine popover |
| Starting | Starting the sound engine… | grey, pulsing | `ui.engine.starting` | engine popover |
| Restarting | Restarting the sound engine… | grey, pulsing | `ui.engine.restarting` | engine popover |
| Ready | Engine ready · {device} | green | `ui.engine.readyOn` | engine popover |
| Engine files needed | Engine files needed | amber | `ui.engine.filesNeeded` | Settings → Sound engine |
| Downloading | Downloading · {percent} | accent | `ui.engine.downloading` | Settings → Sound engine |
| Stopped | Sound engine stopped | red | `ui.engine.stopped` | engine popover with the error |

`{device}` is "CPU" when the engine runs on the processor and "GPU" when it runs on a graphics card (`ui.engine.cpu`,
`ui.engine.gpu`); the popover and the tooltip spell it out. The existing `ui.engine.ready` copy "Engine ready" is used
by the popover's status line.

### 5.2 Setup states

| State | What the user sees | Primary action |
| --- | --- | --- |
| First run, engine files missing | The welcome card (§6.1.1) over the Listen and Describe regions; the header chip says "Engine files needed". | *Download {size}* |
| Download postponed | The user chose "Not now": the full window is usable; the Listen region's top line shows the strip "The sound engine needs a one-time download ({size}). [Download]". *Generate* explains it is waiting for the download. | *Download* |
| Downloading | A strip at the top of the Listen region: "Downloading the sound engine · {percent} · {speed} · {eta} left" with *Pause*. Everything else is usable: choose an instrument, load suggestions, write a description, capture a song. | *Pause* |
| Paused | The strip: "Download paused at {percent}." with *Resume*. | *Resume* |
| Checking files | The strip: "Checking the downloaded files…" with an indeterminate bar. | none |
| Download stopped by an error | A banner in the Listen region with the error of §9.4 and its fix (*Resume*, *Open folder*). | the fix |
| Ready for the first time | The strip leaves; a toast: "The sound engine is ready: {size} in {path}. [Show in folder]"; the tour starts (§6.16). | none |

### 5.3 Song states

| State | What the user sees | Primary action |
| --- | --- | --- |
| No song yet | The three ways in, each with a short animated hint the first time the window opens: *Grab from project* (REAPER, primary), *Listen while playing*, "or drop a bounce". In other hosts *Listen while playing* is the primary button. | Grab / Listen / Drop |
| Reading tracks (REAPER) | *Grab from project* shows a determinate bar: "Reading your tracks…". Usually under two seconds. | *Cancel* |
| Waiting for Play | *Listen while playing* has turned into "Waiting for Play…" with a pulsing dot and *Cancel*; the hint under it: "Press Play in your DAW. Sideman listens until you stop, the loop ends or 4 minutes pass." | *Cancel* |
| Listening | A live waveform grows from the left; elapsed time "0:18"; when a loop is active, a loop-range marker; *Stop*. | *Stop* |
| Drop position | After a valid drop, a popover on the song card: "Where does this audio start?" [At the playhead ({position})] [At bar 1]. | a choice |
| Analysing | The song card with its waveform; the key chip fills within a second (or shows "Key ?"), the style chip shows skeleton shimmer; "Sideman is listening to the song…" under the chips; the carousel already shows general suggestions for the chosen instrument. Generate is available. | none (automatic) |
| Song ready | Chips filled (tempo, time signature, key, style); suggestions re-ranked for the song; a screen-reader announcement (§9.5). | — |
| Listening failed | The chips show "–" for key and style; a banner: the error of §9.4 (for example *analysis failed*) with *Try again*; suggestions stay general; Generate still works. | *Try again* |
| Too short | The capture or file is shorter than 10 seconds: the song is not kept; a banner explains it (§9.4) with the way to capture again (*Listen again*, *Grab again* or *Choose another file*). | the fix |

### 5.4 Describe states

| State | What the user sees |
| --- | --- |
| No instrument chosen | Tiles unselected; carousel area: "Choose the instrument Sideman should play."; editor disabled with the ghost text "Choose an instrument first." Generate disabled with that reason. Only in a new Sideman whose track name names no instrument (§6.6); afterwards the last instrument stays selected. |
| Instrument chosen, no song | General suggestions for the instrument; the top suggestion is in the editor; balance dots and check line active. |
| Suggestions refreshing | After analysis or ↻: cards cross-fade in place; the focused card keeps its position. |
| Editing | Check line recomputed 300 ms after typing stops; balance dots light as dimensions are covered; counter from 300 characters ("312 / 400"). |
| At the character limit | The counter turns amber at 400; further typing is not accepted; tooltip on the counter: "Descriptions can be up to 400 characters." |
| Polishing | *Polish* shows a spinner and "Polishing…"; the editor stays editable; typing cancels the polish. |
| Showing polished changes | Inline changes in the editor (removed words struck through, added words underlined) with [Use this] [Keep mine]; the check line shows the polished description's coverage. |
| Engine not ready | Suggestions and the check line work from the last data Sideman received; when there is none, the carousel shows the instrument's built-in starting points and the check line is empty. *Polish* is disabled with the reason. |

### 5.5 Generate states

| State | What the user sees | Primary action |
| --- | --- | --- |
| Ready to generate | Quality, Takes, *More options*, *Generate* with the shortcut. Under Quality: "{eta} per take" (`msg.generate.etaPerTake`), or before Sideman has measured this computer "Timing appears after the first take" (`msg.generate.etaUnknown`). | *Generate* |
| Cannot generate | *Generate* is disabled and a one-line reason replaces the time estimate (copy in §9.1): engine files missing, engine not ready, no instrument, empty description, song shorter than 10 seconds, song longer than 60 seconds on a computer with little memory. | the reason's action, if any |
| Starting | The button morphs into the progress ring (200 ms); the phase list appears with its first line. | *Cancel* |
| Waiting for another Sideman | First phase line: "Waiting for another Sideman to finish…" (another instance on this computer is generating; the engine works on one generation at a time). | *Cancel* |
| Generating | Ring with percentage; phase list (§9.2); "Take {n} of {count}"; "{eta} left". | *Cancel* (Esc while the progress or *Cancel* has focus) |
| Cancelling | "Stopping…"; within a second the controls return. Finished takes stay in the tray. | none |
| Generation failed | Controls return; banner in the Generate region with the error (§9.4) and *Try again*. Finished takes stay. | *Try again* |

### 5.6 Takes states

| State | What the user sees |
| --- | --- |
| No takes yet | The tray shows "Your takes appear here." in secondary text. |
| Takes ready | The new cards slide up into the tray (320 ms, 30 ms stagger) at the left; the first new take becomes the selected take when *Hear the first take automatically* is on (default). New cards carry a dot until selected or until the window closes. Screen reader: "{count} takes ready." |
| Selected take | Accent outline; it is the take Sideman plays while the DAW plays. |
| Playing | While the DAW plays inside the take's range, a playhead moves across the selected card. |
| DAW stopped | The tray footer, once per session after the first takes: "Press Play in your DAW to hear Take {n} with your song." (`msg.takes.pressPlay`). |
| Compare on | The two compared cards carry "A" and "B" badges. |
| Tempo changed | Badge "Tempo changed" on cards made at another tempo than the project tempo at the take's start; the badge is the *Fit to new tempo* button. |
| Fitting to the new tempo | Small ring on the card and "Fitting to {bpm} BPM…"; the take keeps playing the old version until the new one is ready. |
| Audio missing | After a project moved to another computer: the card shows a flat placeholder waveform and "Audio missing" (§9.4) with *Remove* in its menu. |
| Deleted | Card leaves (200 ms); toast "Take {n} deleted. [Undo]" for 10 s. |

### 5.7 Notes states

Only for takes of instruments with notes (§1.1).

| State | ♪ chip | Copy |
| --- | --- | --- |
| Writing out notes | Small progress ring | Tooltip: "Writing out the notes…" (`tip.takes.notesWriting`); the audio take is already usable. |
| Notes ready | Scales in (200 ms) | Tooltip of §8; preview, drag and the notes exports are enabled. |
| Notes failed | Warning colour | Tooltip: "Sideman couldn't write out the notes for this take." with *Write out notes again* in the tooltip's Tip line and in the card menu. |
| Automatic notes off | Hollow chip | Tooltip: "Write out the notes for this take." Click starts writing them out. |
| Instrument without notes | No chip | The card menu's notes items are disabled with the tooltip "Notes are written out for pitched instruments." (`tip.takes.notesUnavailable`). |

### 5.8 Precedence

- An error banner in a region outranks every hint in that region; the check line hides while a Describe banner is
  shown.
- The welcome card outranks everything below the header until the user chooses *Download* or *Not now*.
- While generating, Describe stays editable; changes apply to the next *Generate*. The description used is stored
  with each take.
- The tour never starts while a banner, slide-over or popover is open; it waits for them to close.
- When the engine stops during a generation, the Generate region's banner (`err.engineStoppedDuringJob`, §9.4) takes
  the place of the header popover; *Restart engine* is its fix.

## 6. Flows

### 6.1 First run and the sound engine

#### 6.1.1 Welcome card

Shown when the engine reports that the files for this computer's tier are missing (plan §8.7). The card sits over the
Listen and Describe regions (glass surface, Describe dimmed beneath it); the header stays usable.

| Element | Copy | ID |
| --- | --- | --- |
| Title | Welcome to Sideman | `ui.welcome.title` |
| What Sideman does | Sideman listens to your song and plays a new part for this track: drums, bass, guitar, keys and more, in time and in key. | `ui.welcome.body` |
| Download line | Sideman needs a one-time download to start playing. | `ui.welcome.downloadNeeded` |
| Chosen setup | Chosen for this computer: runs on the {device}, default quality {quality}. | `ui.welcome.tier` |
| Size and folder | Download size: {size}. Saved to {path} | `ui.welcome.sizeAndFolder` |
| Free space, enough | {free} free on this disk. | `ui.welcome.freeSpace` |
| Free space, not enough (warning) | Not enough space: {free} free, {needed} needed. Free up space on this disk, then download. [Open folder] | `ui.welcome.notEnoughSpace` |
| Low memory (warning, RAM under 12 GB) | This computer has {memory} of memory, so Sideman works with songs up to 60 seconds and quality Draft. | `ui.welcome.lowMemory` |
| Details toggle | What's included | `ui.welcome.included` |
| Details rows | {component} · {size} (one row per component: Core, Arranger, Performer) | `ui.welcome.componentRow` |
| Details note | The Sketch performer ({size}) is downloaded later, the first time you generate without a song. | `ui.welcome.sketchLater` |
| Keep-working note | You can keep working while it downloads. | `ui.welcome.keepWorking` |
| Primary button | Download {size} | `ui.welcome.download` |
| Secondary | Not now | `ui.welcome.notNow` |

`{device}` is "processor" or "graphics card ({name})"; `{quality}` is Draft, Good or Best. When there is not enough
space, *Download* is disabled with the reason as its tooltip.

#### 6.1.2 Download

- *Download* starts the download of the tier's components (plan §8.7) through the engine. The card collapses into the
  Listen strip of §5.2 (320 ms) and the whole window becomes usable.
- The strip shows the overall percentage, speed and remaining time. *Pause* stops the transfer; *Resume* continues
  from where it stopped, also after closing the DAW.
- Every Sideman window on the computer shows the same strip; pausing in one pauses it for all (one engine).
- After the transfer, the strip shows "Checking the downloaded files…" while every file's checksum is verified.

#### 6.1.3 Download complete

- Toast: "The sound engine is ready: {size} in {path}. [Show in folder]" (`msg.engine.downloadDone`).
- The header chip changes to "Engine ready · {device}"; *Generate* becomes available as soon as a description exists.
- The tour (§6.16) starts after the toast, once.

#### 6.1.4 Download problems

Each problem shows a banner in the Listen region with the copy of §9.4 (`err.download*`, `err.diskFull`,
`err.folderReadOnly`, `err.fileDamaged`). Completed files are kept; *Resume* or *Download again* continues with what
is missing.

#### 6.1.5 Engine popover

Opened from the header chip.

| Element | Copy | ID |
| --- | --- | --- |
| Title | Sound engine | `ui.engine.statusTitle` (exists) |
| Status line | Engine ready / Starting the sound engine… / Sound engine stopped | the status strings of §5.1 |
| Device line | Runs on this computer's processor ({name}). / Runs on this computer's graphics card ({name}). | `ui.engine.runsOnCpu`, `ui.engine.runsOnGpu` |
| Error (when stopped) | the error's copy (§9.4) | `err.*` |
| Button | Restart engine | `ui.engine.restart` (exists) |
| Text button | Sound engine settings | `ui.engine.openSettings` |

*Restart engine* asks the running engine to stop (unfinished work is cancelled and reported as cancelled) and starts it
again; the chip shows "Restarting the sound engine…".

### 6.2 Listen: Grab from project (REAPER)

1. The Listen region shows *Grab from project* as the primary button, with a ▾ button for the track picker and a
   caption under it that says what will be read:
   - "Uses the time selection ({start}–{end})." (`ui.grab.usesSelection`)
   - "Uses the loop ({start}–{end})." (`ui.grab.usesLoop`)
   - "Uses the first 4 minutes." (`ui.grab.usesFirstMinutes`) or, for a shorter project, "Uses the whole project
     ({length})." (`ui.grab.usesProject`)
2. The track picker (popover titled "Tracks Sideman hears", `ui.grab.pickerTitle`) lists the project's tracks with
   checkboxes, except Sideman's own track. Muted tracks are unchecked and marked "(muted)" (`ui.grab.muted`). Text
   buttons "All" and "None" (`ui.grab.all`, `ui.grab.none`). The choice is stored with the project.
   Conditional (P7.2): the picker's footer says "Uses your tracks' recordings without their effects. To include
   effects, use Listen while playing." (`ui.grab.noEffects`).
3. *Grab from project* reads the tracks without playing them ("Reading your tracks…", determinate bar, *Cancel*).
4. The song card appears with the waveform and position; analysis starts (§6.5).
5. Problems: nothing to hear (`err.grabNothing`), section shorter than 10 seconds (`err.songTooShort`), REAPER did not
   hand over the audio (`err.grabFailed`). Copy in §9.4.

### 6.3 Listen: Listen while playing

1. *Listen while playing* turns into "Waiting for Play…" (`ui.listen.waiting`) with *Cancel*, and the hint "Press Play
   in your DAW. Sideman listens until you stop, the loop ends or 4 minutes pass." (`ui.listen.waitingHint`).
2. When the DAW starts playing, Sideman records its Song input (the sidechain) from that position. If the DAW is
   already playing when the user clicks, listening starts at once, or at the next loop start when a loop is active.
3. While listening: live waveform, elapsed time, loop marker, *Stop* (`ui.listen.stop`).
4. Listening ends when the DAW stops, at the loop end (one pass) or after 4 minutes. At the 4-minute limit a note
   under the card says "Sideman listened to the first 4 minutes." (`msg.listen.limit`).
5. If nothing reaches the Song input during the first 3 seconds of playback, the hint changes to "Nothing is reaching
   Sideman's Song input yet. [How to set it up]" (`ui.listen.silentHint`); listening continues. The link opens the
   DAW setup guide.
6. When the host has not connected the Song input at all (the sidechain bus is disabled), the same hint shows before
   listening starts.
7. Problems: completely silent capture (`err.listenSilent`), shorter than 10 seconds (`err.songTooShort`).

### 6.4 Listen: Drop a bounce

1. Dragging an audio file over the window highlights the Listen region (accent border in 120 ms) and shows "Drop to
   use as the song" (`ui.drop.valid`). A file that cannot be used shows a red outline and the reason
   (`ui.drop.invalidFormat`: "{type} files can't be used. Use WAV, AIFF, FLAC, MP3 or OGG.").
2. After the drop, the position popover asks "Where does this audio start?" (`ui.drop.positionTitle`) with "At the
   playhead ({position})" (`ui.drop.atPlayhead`) and "At bar 1" (`ui.drop.atBarOne`). `{position}` is the playhead as
   bar and beat ("bar 17") when the host reports musical position, otherwise as time ("1:04").
3. Long or compressed files show "Reading the file…" while they are decoded. Files longer than 4 minutes are cut to
   their first 4 minutes, with the note "Sideman uses the first 4 minutes." (`msg.drop.limit`).
4. Dropping a file on an existing song card replaces the song in the same way.
5. Problems: unreadable file (`err.dropUnreadable`), too short (`err.songTooShort`).

### 6.5 Song card and analysis

- **Waveform and position:** the captured section's waveform and its place in the project, "{start}–{end}" in project
  time (`ui.song.range`). The tooltip adds the length and how it was captured ("Grabbed from 6 tracks", "Listened
  while playing", "Dropped file {name}").
- **Tempo chip** "♩ {bpm}": the host tempo at the song's start. Warnings (amber icon, the copy in the chip's tooltip):
  - the tempo changes inside the section: "The tempo changes in this section. Sideman plays at {bpm} BPM, the tempo
    where the song starts." (`tip.song.tempoChanges`)
  - the tempo is outside 30–300 BPM: "Your project runs at {bpm} BPM. Sideman plays the part at {generated} BPM and
    fits it to your tempo." (`tip.song.tempoMapped`)
- **Time signature chip** "{metre}": from the host. For time signatures other than 2/4, 3/4, 4/4 and 6/8 (plan §6.8
  item 6; the mapping to what Sideman plays is in plan §6.7) an amber icon and: "Sideman plays {metre} as {played},
  which may not match your bars exactly. 2/4, 3/4, 4/4 and 6/8 work best." (`tip.song.metreMapped`)
- **Key chip** "{key}": what Sideman heard (its key estimator, plan §8.11); "Key ?" while unknown and when Sideman is
  not sure. When the song changes key, the chip shows the main key with the key-change mark, "{key} · changes key"
  (`ui.song.keyChanges`), and an amber icon; its tooltip adds: "The song changes key: {keys}. Sideman plays the part in
  {key}. For a part of the song in another key, select it in your DAW and generate it on its own."
  (`tip.song.keyChanges`). `{keys}` lists the keys with their positions ("D minor 0:00–1:04, F major 1:04–1:36"). Clicking opens the key chooser: a grid of the 12
  keynotes (C, C♯, D, E♭, E, F, F♯, G, A♭, A, B♭, B) in two rows, Major and Minor, plus "Let Sideman decide"
  (`ui.song.keyAuto`: no key is sent; the take shows the key it was played in). Tip in the popover: "For modal songs,
  choose the closest major or minor key." (`ui.song.keyModalTip`). A key the user chose shows a small pin icon; a new
  analysis does not override it.
- **Style chip** "{words}…": the first style words Sideman heard. Clicking opens "What Sideman heard"
  (`ui.song.heardTitle`): the full description from listening, read-only, and the note "These words shape the
  suggestions." (`ui.song.heardNote`).
- **Analysis** starts automatically after every capture. The key is known first, within a second; while the rest runs
  the style chip shows skeleton shimmer and the line "Sideman is listening to the song…" (`phase.listening`).
  Generation never waits for it.
- **Replace** returns the Listen region to the three ways in; the current song stays until a new one is captured;
  *Cancel* (`ui.song.cancelReplace`) brings the card back. A new song keeps the existing takes (toast: "New song
  ready. Your takes are kept.", `msg.song.replaced`).

### 6.6 Describe: instrument and suggestions

**Starting instrument:** a new Sideman reads its track's name from the host (VST3, AU and CLAP report it; in REAPER
also through REAPER's functions). When the name contains exactly one instrument's keyword as a whole word, ignoring
case, that instrument is selected and its top suggestion loaded. Keywords come from the content library
(`vocabulary.json`, P5.1); the starting set:

| Instrument | Track-name keywords |
| --- | --- |
| Drums | drum, drums, kit, dr |
| Bass | bass, bs |
| Guitar | guitar, guitars, gtr, gt |
| Keys | keys, key, piano, pno, keyboard, organ, rhodes, ep, clav |
| Strings | strings, string, str, violin, viola, cello, orchestra |
| Synth | synth, synths, syn, pad, lead |
| Brass | brass, horns, horn, trumpet, tpt, trombone, tbn |
| Woodwinds | winds, woodwinds, sax, saxophone, flute, clarinet, ww |
| Percussion | perc, percussion, conga, congas, shaker, bongos |
| FX | fx, sfx, effects, risers |

A name with no keyword, or with keywords of two instruments ("synth bass"), selects nothing. Renaming the track later
changes nothing; the user's choice is stored with the project.

- **Choosing an instrument:** the tile fills (120 ms). If the editor is empty, or still holds a suggestion the user has
  not changed, the instrument's top suggestion replaces it. If the user has written or changed the description, the
  text stays and the check line may suggest switching (rule G3). *Undo* (Ctrl/Cmd+Z) restores the previous
  description.
- **Suggestion carousel:** cards with a title and one line of description, from the content library (P5.1). Before
  analysis the cards are general suggestions for the instrument; after analysis they are re-ranked for the song and
  cross-fade in place (the focused card keeps its position). ‹ and › page through the set; ↻ asks for the next set.
  Clicking a card (or Enter on it) loads its description into the editor; the card then shows the *loaded* outline.
- **Ranking** favours parts the song does not have yet (plan §6.3); the suggestion card tooltip's Tip says so.
- **Two clicks to Generate:** choose an instrument (the top suggestion loads), then *Generate* (plan §5.9).

### 6.7 Describe: the description editor

- **The text is the description.** Chips are a view on phrases in it: each chip's phrase is highlighted in the text
  (subtle accent underline) and listed in the chip row under it.
  - Clicking a chip turns it off (its phrase leaves the text, the chip stays dimmed) or on again (the phrase returns
    to its place).
  - × removes the chip and its phrase.
  - Right-click (or the menu key) on a chip lists its alternatives; choosing one replaces the phrase.
  - Typing inside a chip's phrase turns that chip into plain text: the chip leaves the row, the words stay. Chips are
    never lost silently.
- **Dimension menus:** "+ Sound", "+ Playing", "+ Feel", "+ Style" (and "+ Shape", conditional (P5.6)) open searchable
  menus of instrument-specific phrases (§7.2). Choosing one appends it to the description as a new chip.
- **Ghost text** in the empty editor (§7.3).
- **Length:** up to 400 characters; the counter appears at 300.
- **What is sent:** the text, trimmed, with repeated spaces collapsed and repeated phrases removed (plan §6.7). Sideman
  adds nothing visible.
- **Polish:** rewrites the description in the phrasing Sideman understands best (plan §6.3).
  1. *Polish* shows a spinner and "Polishing…" (`phase.polishing`).
  2. The result appears as changes in the editor: removed words struck through, added words underlined, with "Use
     this" (`ui.describe.polishUse`) and "Keep mine" (`ui.describe.polishKeep`). The balance dots and check line show
     the polished version while it is on screen.
  3. *Use this* replaces the description (Ctrl/Cmd+Z restores the original). *Keep mine* discards the result.
  4. Typing while polishing cancels it. A failure leaves the text unchanged and shows `err.polishFailed` in the check
     line's place.
  *Polish* is disabled with a reason when the description is empty or the engine is not ready.
- **Variations** (Ctrl/Cmd+D, `ui.describe.variations`): a popover with three variations of the current description,
  each differing in one or two chips (the differences highlighted). Choosing one loads it; Ctrl/Cmd+Z restores the
  previous one. When the description has no chips, the popover says "Variations need a description with chips. Pick a
  suggestion first." (`ui.describe.variationsNeedChips`).
- **Undo and redo:** Ctrl/Cmd+Z and Shift+Ctrl/Cmd+Z cover typing, chip changes, loaded suggestions, applied fixes,
  polished text and variations.

### 6.8 Generate

- **Quality:** Draft, Good, Best. The default comes from the tier (plan §8.7); the choice is stored with the project.
  The time estimate under it ("{eta} per take") comes from measurements on this computer.
- **Takes:** 1, 2 or 3. Default 1 when the engine runs on the processor, 2 on a graphics card; stored with the
  project. Each take is a different performance of the same description.
- **More options:** the toggle "More options" (`ui.generate.moreOptions`) opens a popover above it (D23); the values
  are stored with the project. Contents (§7.7): *Follow description* (conditional (P5.6)), *Variation* (conditional
  (P5.6)), *Performance* (New each time or Keep), *Avoid* (conditional (P5.6)), *Reset to defaults*.
- **Generate** (Ctrl/Cmd+Enter): checks the reasons of §5.5, then submits one generation with the chosen number of
  takes. The button morphs into the progress ring and the phase list (§9.2). Take cards appear in the tray as each take
  finishes.
- **Cancel** (the button, or Esc while the progress ring or *Cancel* has keyboard focus) stops the generation; Esc
  elsewhere only closes tooltips, menus, popovers and panels. Finished takes stay; toast
  "Generation cancelled. Finished takes are kept." (`msg.generate.cancelled`).
- **Closing the window** never stops a generation. Reopening shows the progress where it is, or the finished takes
  with their "new" dots.
- **Without a song:** when no song is captured, *Generate* still works: Sideman plays the part on its own at the
  project tempo, and the line under Quality says "No song yet: Sideman plays the part on its own."
  - When the DAW has a time selection (REAPER) or a loop between 10 seconds and 4 minutes long, the part covers it:
    the Generate row shows "Length: time selection, {length} (bars {first}–{last})" or "Length: loop, {length} (bars
    {first}–{last})" (`ui.generate.lengthFromSelection`, `ui.generate.lengthFromLoop`), and the take starts at its
    start.
  - Otherwise a *Length* control appears in the Generate row (15 s, 30 s, 1 min, 2 min; default 30 s;
    `ui.generate.length`), and the take starts at the beginning of the bar where the playhead is.
  - The first time, a popover asks for the extra component: "To play without a song, Sideman needs the Sketch
    performer: {size}." [Download and generate] [Cancel] (`ui.generate.sketchNeeded`,
    `ui.generate.downloadAndGenerate`).
- **Low memory** (tier with less than 12 GB): songs longer than 60 seconds cannot be generated; the reason replaces the
  time estimate (`ui.generate.reasonLowMemory`).

### 6.9 Takes: audition, compare, organise

- **Selecting** a card (click, or ←/→ in the tray) makes it the selected take: the one Sideman plays while the DAW
  plays, starting at the take's position in the project (plan §8.5).
- **▶ Play from the take's start (REAPER):** each card has a ▶ button that selects the take, moves REAPER's play cursor
  to the take's start and starts playback (or jumps there when REAPER is already playing). In other hosts there is no
  ▶; Sideman never starts or stops their transport.
- **With song / Alone** (tray header, the *Song monitor* parameter): with song, the DAW's audio on this track passes
  through with the take; alone, only the take is heard.
- **Take level** (tray header slider, the *Take gain* parameter, −60 to +12 dB, default 0 dB).
- **Take playback** (the *Take playback* parameter) has no control of its own: it is for host automation. While it is
  off, the tray header shows a "Takes muted" badge (`ui.takes.mutedBadge`); clicking it turns take playback on
  (automation in the DAW may turn it off again).
- **Compare:** the *Compare* toggle marks the selected take as A; the next card clicked becomes B. ←/→ or clicking A
  or B switches between them at the same song position (5 ms crossfade). Turning *Compare* off keeps the take last
  heard selected.
- **Reorder** by dragging a card along the tray (spring animation). While a card is dragged, a trash zone appears at
  the right end of the tray ("Drop here to delete", `ui.takes.trashZone`).
- **Delete** (trash zone, card menu or Delete key): the card leaves; toast "Take {n} deleted. [Undo]" for 10 s.
- **Details** (click the take number or the menu's *Details*): a popover with the description used, quality, options,
  performance number (the seed, shown as "#{seed}"), tempo and key it was made at, and when it was made
  (`ui.takes.details*`).
- **Card menu** (⋯), in this order: *Refine this take*; *Copy description*; *Details*; *Fit to new tempo* (only when
  the badge shows); a separator; *Export audio…*; *Export MIDI…*; *Export score (MusicXML)…*; *Show in folder*; a
  separator; *Write out notes again*; *Place notes on new track* (REAPER); a separator; *Delete*. Notes items are
  disabled with reasons for instruments without notes and while notes are being written out.
- **Refine this take** loads the take's description and quality into Describe and Generate and sets *Performance* to
  Keep with the take's number, so only the words change; it is also how a Draft idea is rendered in Best.
- **Copy description** copies the description used to the clipboard (toast "Description copied.",
  `msg.takes.copied`).

### 6.10 Place, drag and export

- **Place on track (REAPER):** the tray footer button acts on the selected take. The take's audio is copied into the
  project's media folder and inserted on Sideman's track at the take's start, in one undo step (plan §5.6). The card
  animates toward the tray's left edge with "Placed ✓"; toast "Take {n} placed on this track. Undo in REAPER with
  Ctrl/Cmd+Z." (`msg.takes.placed`). Problems: `err.placeFailed`.
- **Other hosts:** the footer shows "Drag a take onto any track to place it." (`ui.takes.dragHint`).
- **Drag out:** after 6 px of movement the card lifts (scale 1.03, elevation 2) and a translucent copy follows the
  pointer; leaving the window starts the system file drag. The file is a WAV at the host's sample rate, 24-bit, named
  "Sideman {Instrument} {bpm}bpm {key} take{n}.wav" and written to the exports folder (plan §8.9). The file starts where
  the take starts, so dropping it at that position in the DAW lines it up.
- **Export audio…** opens the system save dialog in the exports folder with the same file name. Toast after saving:
  "Saved {file name}. [Show in folder]" (`msg.export.saved`).
- **Show in folder** opens the system file browser with the take's file selected.

### 6.11 Fit to new tempo

- A take whose tempo differs from the project tempo at the take's start (by more than 0.5 %) shows the "Tempo
  changed" badge. The badge, the card menu item and, when two or more takes carry the badge, the tray header's text
  button "Fit all to {bpm} BPM" (`ui.takes.fitAll`) start fitting.
- While fitting, the card shows a small ring and "Fitting to {bpm} BPM…" (`phase.fitting`) and keeps playing the
  old version; the fitted take replaces it when ready, and its notes are written out again.
- Problems: `err.fitFailed`.

### 6.12 Notes

- After each new take of an instrument with notes, Sideman writes out its notes automatically (setting, default on;
  plan §8.10). The ♪ chip shows its writing state, then scales in when ready (§5.7).
- **Preview:** clicking the ♪ chip (or N for the selected take) swaps the card's waveform for the notes preview (200 ms
  cross-fade); the playhead runs through it. Clicking again or N returns to the waveform.
- **MIDI drag:** dragging the ♪ chip lifts it like a card and starts a system file drag of "Sideman {Instrument}
  {bpm}bpm {key} take{n}.mid", written to the exports folder, timed per the *MIDI timing* setting, with time 0 at the
  take's start.
- **Export MIDI…** and **Export score (MusicXML)…** save the notes through the system save dialog (default names as
  above with `.mid` and `.musicxml`). Scores are exported from the menu only, because most DAWs do not accept score
  files dropped on them.
- **Place notes on new track (REAPER):** inserts a track directly below Sideman's track named "{Instrument} notes
  (Sideman)" with a MIDI item at the take's start, in one undo step; toast "Notes placed. Add an instrument to the new
  track to hear them." (`msg.notes.placed`).
- **Write out notes again** (menu): writes out the take's notes once more, for example after a failure.
- The *MIDI timing* and *Include pitch bends* settings apply to every drag and export from the moment they change,
  because Sideman writes the files when they are needed.

### 6.13 Settings

A slide-over from the header's Settings button. Sections in this order; every control has a tooltip (§8).

| Section | Control | Values (default first) | Copy | ID |
| --- | --- | --- | --- | --- |
| Sound engine | Folder | the models folder path, selectable text | Folder: {path} [Show in folder] | `ui.settings.folder` |
| Sound engine | Components | one row per component: name, size, status (Ready, Not downloaded, Downloading {percent}, Paused, Checking…, Damaged) | Core · {size} · Ready | `ui.settings.componentRow` |
| Sound engine | Component action | *Download ({size})* for a missing one, *Repair* for a damaged one, *Delete* for a ready one | Delete {component} ({size})? Sideman downloads it again when it's needed. [Delete] [Cancel] | `ui.settings.deleteConfirm` |
| Sound engine | Total | | Total on disk: {size} | `ui.settings.total` |
| Performance | Device | Automatic (recommended); This computer's processor; {graphics card name} (one per card; integrated cards marked "integrated, slower") | Device | `ui.settings.device` |
| Performance | Default quality | the tier's quality ("recommended for this computer"); Draft; Good; Best | Default quality | `ui.settings.defaultQuality` |
| Performance | Memory budget | Automatic; or a slider in GB | Memory budget | `ui.settings.memory` |
| Notes | Write out notes automatically | on; off | Write out notes automatically | `ui.settings.notesAuto` |
| Notes | MIDI timing | As played; Quantised | MIDI timing | `ui.settings.midiTiming` |
| Notes | Include pitch bends | off; on | Include pitch bends (single-line instruments) | `ui.settings.pitchBends` |
| Takes | Hear the first take automatically | on; off | Hear the first take automatically | `ui.settings.autoSelect` |
| Takes | Embed takes in this project | off; on (this project only) | Embed takes in this project | `ui.settings.embed` |
| Appearance | Theme | Dark; Light; Match system | Theme | `ui.settings.theme` |
| Appearance | Reduce motion & effects | Match system; On; Off | Reduce motion & effects | `ui.settings.reduceMotion` |
| Help | Show tips and hints | on; off | Show tips and hints | `ui.settings.tips` |
| Help | How to describe a part | opens the guide for the selected instrument | How to describe a part | `ui.settings.guide` |
| Help | Show the tour again | starts the tour after the panel closes | Show the tour again | `ui.settings.tour` |
| Help | User guide | opens the user guide installed with Sideman in the system's viewer | User guide | `ui.settings.userGuide` |
| About | Version | | Sideman {version} | `ui.settings.version` |
| About | Open-source licences | opens the licence notices in the system's text viewer | Open-source licences | `ui.settings.licences` |
| About | Copy diagnostics | copies technical details; toast "Diagnostics copied. Paste them into your message to support." | Copy diagnostics | `ui.settings.diagnostics` |
| About | Verbose logging | off; on | Verbose logging | `ui.settings.verbose` |

- *Embed takes in project*, when turned on with more than 50 MB of takes: "This project's takes use {size}. Storing
  them in the project makes the project file about this much larger." (`ui.settings.embedWarning`).
- *Verbose logging* has the description "Writes more detail to Sideman's log, including your descriptions. Turn it on
  only when support asks." (`ui.settings.verboseNote`).
- *Embed takes in this project* is stored with the project and carries a "This project" label
  (`ui.settings.thisProject`); all other settings are stored for the user and apply to every project.

### 6.14 Reopening a project

- The window opens with what was there: the song card (from the stored capture) with its chips, the instrument, the
  description, Quality, Takes, the *More options* values, the takes in their order and the selected take. Suggestions are fetched
  again when the engine is ready.
- Takes kept with the project are found in Sideman's kept-takes folder (plan §8.9); missing ones show "Audio missing"
  (§5.6). Embedded takes are restored from the project, and their notes are written out again.
- The engine starts when the window opens; until it is ready, takes still play (playback does not need the engine).

### 6.15 Several Sideman instances

- All instances share one sound engine and one download. Each instance has its own song, description and takes.
- Generations from different instances run one after another; an instance whose generation waits shows "Waiting for
  another Sideman to finish…" as its first phase.

### 6.16 First-session tour

Three coach marks, shown once after the engine is ready for the first time (and again only from *Show the tour
again*). Each highlights one region; *Next* (`ui.tour.next`), *Skip* (`ui.tour.skip`), and *Done* (`ui.tour.done`) on
the last. Esc skips. With *Reduce motion* on, marks switch without animation. With *Show tips and hints* off, the tour
does not start.

| Step | Highlighted | Copy | ID |
| --- | --- | --- | --- |
| 1 | Listen | Start here: let Sideman hear your song. Grab it from your project, listen while it plays, or drop a bounce. | `ui.tour.listenReaper` |
| 1 (other hosts) | Listen | Start here: let Sideman hear your song. Listen while it plays, or drop a bounce. | `ui.tour.listen` |
| 2 | Describe | Pick the instrument and a suggestion, or describe the part in your own words. | `ui.tour.describe` |
| 3 | Generate and Takes | Generate takes, hear them with your song, and place the best one on this track. | `ui.tour.generateReaper` |
| 3 (other hosts) | Generate and Takes | Generate takes, hear them with your song, and drag the best one onto a track. | `ui.tour.generate` |

## 7. Description guidance

Plan §6.8–§6.9 in final form. Guidance appears where the user types, shows at most two hints at a time, never blocks
*Generate*, never moves the editor or the *Generate* button, and can always be dismissed. *Show tips and hints*
(Settings → Help, default on) controls the optional layer: with it off, Tip lines, tip-level hints and the tour are
hidden; tooltip titles and bodies and warning-level hints remain.

The content of §7.2, §7.3 and §7.5 is served by the engine from `engine/prompts/guidance.json` and
`vocabulary.json` (plan §6.4); the copy here is its starting point, and P5.1 finalises the vocabulary.

### 7.1 Balance dots

- Four dots labelled **Sound**, **Playing**, **Feel**, **Style** (`ui.guide.sound`, `ui.guide.playing`,
  `ui.guide.feel`, `ui.guide.style`) sit at the left of the guidance strip. A dot fills (200 ms) when the description
  covers that dimension, as reported by the description check (plan §6.4).

| Dimension | Covers |
| --- | --- |
| Sound | the instrument variant, its tone and texture |
| Playing | technique and role, including relations such as "locked to the kick" |
| Feel | rhythm, groove and energy |
| Style | genre, era and production |

- The dots' tooltip lists what is covered and what could be added: "Covered: {covered}. Could add: {missing}."
  (`tip.describe.balanceState`), after the catalogue text of §8.
- Clicking an empty dot opens that dimension's menu (§7.2). Clicking a lit dot does nothing beyond its tooltip.
- Screen readers hear the coverage when it changes, at most every 2 seconds: "Description covers {covered}."
  (`a11y.coverage`).

### 7.2 Dimension menus

"+ Sound", "+ Playing", "+ Feel", "+ Style" and, conditional (P5.6), "+ Shape" (how the part develops, for example
"sparse at first, fuller later"). Each opens a menu with a search field ("Search ideas", `ui.guide.search`) and 8–16
phrases for the selected instrument. Choosing one appends it as a chip. Phrases already in the description are shown
with a tick and remove themselves when chosen again.

Seed phrases (plan Appendix J.2):

| Instrument | Sound | Playing | Feel | Style |
| --- | --- | --- | --- | --- |
| Drums | acoustic kit, tight snare, roomy, punchy, vintage, brushes, 808 kit | backbeat, four-on-the-floor, ghost notes, ride cymbal, hi-hat 16ths, fills into choruses | laid-back, driving, half-time feel, shuffle, steady | 70s funk, boom bap, modern pop, live recording, lo-fi |
| Bass | fingerstyle electric bass, upright bass, synth bass, 808 sub, warm, round, growly | locked to the kick, walking, root notes, slap, melodic fills, octave jumps | laid-back, driving, syncopated, steady eighths | 70s soul, Motown, modern R&B, punk, studio-polished |
| Guitar | clean electric guitar, crunchy, distorted, steel-string acoustic, nylon-string, twangy | muted funk chops, strummed, arpeggiated, power chords, riff, lead lines, fingerpicked | tight, loose, driving, dreamy | disco, 90s grunge, indie rock, surf, country |
| Keys | grand piano, electric piano, organ, clavinet, upright piano, warm, bright | comping, block chords, arpeggios, stabs, sustained chords | gentle, bouncy, driving | gospel, jazz, 70s soft rock, neo-soul, lo-fi |
| Strings | string section, solo cello, string quartet, lush, intimate | legato swells, pizzicato, staccato, tremolo, counter-melody | slow-building, soaring, tense | cinematic, disco strings, chamber, orchestral |
| Synth | analog pad, saw lead, pluck, bell-like, warm, glassy, gritty | arpeggiated, sustained chords, sequenced 16ths, filter sweeps | pulsing, evolving, hypnotic | 80s synth-pop, synthwave, house, ambient |
| Brass | horn section, trumpet, trombone, muted trumpet, bright, mellow | stabs, swells, unison lines, call and response | punchy, tight, triumphant | funk horns, big band, ska, soul |
| Woodwinds | tenor saxophone, alto saxophone, flute, clarinet, breathy, smoky | melodic lead, riffs, long tones, runs, answering phrases | relaxed, soulful, playful | smooth jazz, soul, bossa nova, folk |
| Percussion | congas, bongos, shaker, tambourine, cowbell, cajón | steady shaker 16ths, conga pattern, tambourine on 2 and 4, fills | groovy, driving, loose | latin, afrobeat, disco, acoustic folk |
| FX | risers, impacts, ambient textures, vinyl crackle, reverse swells, noise sweeps | builds into sections, sparse hits, atmospheric bed | tense, dreamy, airy | cinematic, EDM, lo-fi, ambient |

Phrases that need explaining carry a one-line tooltip in the menu (`tooltip` field of the phrase):

| Phrase | Tooltip |
| --- | --- |
| ghost notes | Quiet in-between hits that add groove. |
| backbeat | Snare on beats 2 and 4. |
| four-on-the-floor | A kick drum on every beat. |
| half-time feel | The beat feels half as fast while the tempo stays the same. |
| shuffle | A swung, skipping rhythm. |
| boom bap | Hard-hitting, sample-style hip-hop drums of the 90s. |
| brushes | Soft, swishing strokes instead of sticks. |
| 808 kit, 808 sub | The deep, booming electronic drums and bass of hip-hop and trap. |
| locked to the kick | Bass notes land together with the kick drum. |
| walking | One note per beat, moving through the chords. |
| slap | Bright, percussive playing with the thumb and popped strings. |
| octave jumps | Notes that leap between a low and a high octave. |
| muted funk chops | Short, muted strums on the off-beats. |
| power chords | Two-note chords that sound big with distortion. |
| fingerpicked | Strings plucked one at a time with the fingers. |
| comping | Chords that support the song without taking the lead. |
| stabs | Short, punchy chords or hits. |
| clavinet | A funky, percussive electric keyboard. |
| pizzicato | Strings plucked instead of bowed. |
| legato swells | Smooth notes that grow and fade. |
| tremolo | Fast repeated bow strokes that shimmer. |
| counter-melody | A second tune that weaves around the main one. |
| arpeggiated | The notes of a chord played one after another. |
| sequenced 16ths | A repeating pattern of fast, even notes. |
| filter sweeps | The tone opens and closes gradually. |
| call and response | Phrases that answer another part. |
| unison lines | Several horns playing the same line together. |
| cajón | A box drum played with the hands. |
| interlocking pattern | Parts that fill each other's gaps. |
| risers | Rising sounds that build into the next section. |
| impacts | Big hits that mark a new section. |
| reverse swells | Sounds played backwards that swell into a hit. |
| hi-hat rolls | Fast rolls and stutters on the hi-hat. |
| rim clicks | The stick laid across the snare's rim for a soft click. |
| one drop | Kick and snare together on the third beat, the reggae way. |
| train beat | A driving snare pattern of steady sixteenths, the country way. |
| tumbao | The syncopated Afro-Cuban bass pattern that anticipates the beat. |
| rasgueado | A fast flamenco strum that fans the fingers across the strings. |
| offbeat chops | Short chords on the offbeats, the reggae way. |
| montuno | A repeating syncopated piano pattern of salsa. |
| ostinato | A short pattern repeated over and over. |

### 7.3 Ghost text

Shown in the empty editor for the selected instrument (pattern "Describe the {instrument}: sound, playing, feel and
style, e.g. {example}", `ui.describe.ghost`).

| Instrument | Ghost text |
| --- | --- |
| Drums | Describe the drums: sound, playing, feel and style, e.g. tight acoustic kit, ghost notes on the snare, laid-back pocket, 70s soul, live recording |
| Bass | Describe the bass: sound, playing, feel and style, e.g. warm fingerstyle electric bass, locked to the kick, laid-back, 70s soul |
| Guitar | Describe the guitar: sound, playing, feel and style, e.g. clean electric guitar, muted funk chops, tight, disco |
| Keys | Describe the keys: sound, playing, feel and style, e.g. warm electric piano, gentle comping, laid-back, neo-soul |
| Strings | Describe the strings: sound, playing, feel and style, e.g. lush string section, long legato swells, slow-building, cinematic |
| Synth | Describe the synth: sound, playing, feel and style, e.g. warm analog pad, slow filter sweeps, evolving, 80s synthwave |
| Brass | Describe the brass: sound, playing, feel and style, e.g. bright horn section, short punchy stabs, tight, 70s funk |
| Woodwinds | Describe the woodwinds: sound, playing, feel and style, e.g. smoky tenor saxophone, soulful melodic lines, relaxed, late-night jazz |
| Percussion | Describe the percussion: sound, playing, feel and style, e.g. congas and shaker, interlocking pattern, groovy, afro-latin |
| FX | Describe the effects: sound, playing, feel and style, e.g. airy ambient textures, reverse swells into sections, dreamy, cinematic |

### 7.4 Description check line

Rules G1–G8 (plan §6.9), recomputed 300 ms after typing stops. Relation phrases ("locked to the kick", "following the
piano", "answering the vocal", "under the guitar") are recognised first and never trigger G2 or G3.

| Rule | Detects | Hint copy | Fix buttons | Level | ID |
| --- | --- | --- | --- | --- | --- |
| G1 | Tempo, key or time signature in the text ("120 bpm", "in D minor", "3/4") | Sideman takes the tempo and time signature from your project and the key from your song, so you can leave out “{match}”. | Remove | warning | `hint.g1` |
| G2 | Vocal or lyric words ("vocals", "singing", "rap", "lyrics") | Sideman plays instrumental parts, so “{match}” won't help. | Remove | warning | `hint.g2` |
| G3 | Another instrument as the subject ("drums and piano" in a bass description) | This mentions {other}. Sideman plays one {instrument} part; to play along with it, try “locked to the {other}”. | Replace | warning | `hint.g3` |
| G3, mostly another instrument | The text reads like another instrument's part | This reads like a {other} part. Switch to {Other}? | Switch to {Other} | warning | `hint.g3Switch` |
| G4 | Opposite words together (pairs in `guidance.json`: sparse/busy, dark/bright, soft/aggressive, clean/distorted, dry/washed-out, …) | “{a}” and “{b}” pull in opposite directions. Keep one, or describe a change: “starts {a}, gets {b}”. | Keep “{a}”, Keep “{b}” | warning | `hint.g4` |
| G5, slow | "slow" or a similar word at 140 BPM or more | Your project runs at {bpm} BPM. For a relaxed feel, try “half-time feel” instead of “{match}”. | Replace | tip | `hint.g5Slow` |
| G5, fast | "fast" or a similar word at 80 BPM or less | Your project runs at {bpm} BPM. For more drive, try “double-time feel” instead of “{match}”. | Replace | tip | `hint.g5Fast` |
| G6 | Fewer than two dimensions covered | Add how it should sound or be played, e.g. “{example}”. | Add… (opens the first uncovered dimension's menu) | tip | `hint.g6` |
| G7 | More than 12 phrases or 40 words | Long descriptions can pull the part in different directions. Keep the 4 to 8 ideas that matter most. | none | tip | `hint.g7` |
| G8, conditional (P5.6) | Negations ("no reverb", "without distortion") | Describe what you want instead, e.g. “dry” rather than “no reverb”. | none | tip | `hint.g8` |

- **Order:** warnings before tips, then by rule number; at most two hints. Each hint has an icon (amber triangle for
  warnings, neutral light bulb for tips), its text, its fix buttons and × ("Dismiss this tip").
- **Fixes** change the text in one undoable step; the hint leaves with a 120 ms fade. *Switch to {Other}* selects that
  instrument tile and keeps the text.
- **Dismissal** lasts for that rule and that description until the text changes.
- **Matched text** is underlined in the editor in the hint's colour while the hint is shown.
- **Screen readers** hear new warnings (not tips) once: "Tip about your description: {hint}." (`a11y.hint`).

### 7.5 The "How to describe a part" guide

Opened from ⓘ beside the Describe heading and from Settings → Help. A slide-over for the selected instrument, with the
instrument's name under the title and the instrument tiles as a compact switcher.

| Part | Copy | ID |
| --- | --- | --- |
| Title | How to describe a part | `ui.guide.title` |
| Intro | A good description covers four things. Each lit dot under the description shows one of them. | `ui.guide.intro` |
| Sound | Sound: the instrument and its tone, e.g. {examples}. | `ui.guide.soundLine` |
| Playing | Playing: technique and role, including how it fits other parts, e.g. {examples}. | `ui.guide.playingLine` |
| Feel | Feel: rhythm, groove and energy, e.g. {examples}. | `ui.guide.feelLine` |
| Style | Style: genre, era and production, e.g. {examples}. | `ui.guide.styleLine` |
| Works well heading | Works well | `ui.guide.worksWell` |
| Works well 1 | Be specific: “warm fingerstyle electric bass” says more than “nice bass”. | `ui.guide.works1` |
| Works well 2 | Combine all four: sound, playing, feel and style. | `ui.guide.works2` |
| Works well 3 | Use texture words like warm, crisp, airy or punchy to shape the tone. | `ui.guide.works3` |
| Works well 4 | To change over time, say so: “starts sparse, gets busier”. | `ui.guide.works4` |
| Avoid heading | Avoid | `ui.guide.avoid` |
| Avoid 1 | Tempo, key or time signature in the text: Sideman takes them from your project and your song. | `ui.guide.avoid1` |
| Avoid 2 | Vocal or lyric words: Sideman plays instrumental parts. | `ui.guide.avoid2` |
| Avoid 3 | Several other instruments: each take contains one instrument. | `ui.guide.avoid3` |
| Avoid 4 | Opposite words together, like “dark” and “bright”. | `ui.guide.avoid4` |
| Examples heading | From vague to specific | `ui.guide.examples` |
| Footer | Tempo and time signature come from your project, and the key from your song. | `ui.guide.footer` |

`{examples}` are three phrases of that dimension for the instrument (from §7.2). Each example pair is shown as the
vague text struck through, an arrow, and the specific text; clicking the specific text loads it into the editor
(undoable).

| Instrument | Vague → specific (pair 1) | Vague → specific (pair 2) |
| --- | --- | --- |
| Drums | nice drums → tight acoustic kit, ghost notes on the snare, laid-back pocket, 70s soul, live recording | energetic drums → punchy acoustic kit, four-on-the-floor with hi-hat 16ths, driving, modern pop |
| Bass | nice bass → warm fingerstyle electric bass, locked to the kick, laid-back, 70s soul | funky bass → growly electric bass, slap with octave jumps, syncopated, modern R&B |
| Guitar | nice guitar → clean electric guitar, muted funk chops, tight, disco | rock guitar → crunchy electric guitar, power chord riff, driving, 90s grunge |
| Keys | nice keys → warm electric piano, gentle comping, laid-back, neo-soul | happy piano → bright upright piano, bouncy block chords, gospel |
| Strings | nice strings → lush string section, long legato swells, slow-building, cinematic | dramatic strings → intimate string quartet, tense tremolo, slow-building, chamber |
| Synth | nice synth → warm analog pad, slow filter sweeps, evolving, 80s synthwave | electronic synth → glassy pluck, sequenced 16ths, pulsing, house |
| Brass | nice brass → bright horn section, short punchy stabs, tight, 70s funk | big horns → mellow horn section, long swells in unison, triumphant, big band |
| Woodwinds | nice woodwinds → smoky tenor saxophone, soulful melodic lines, relaxed, late-night jazz | flute melody → breathy flute, playful answering phrases, relaxed, bossa nova |
| Percussion | nice percussion → congas and shaker, interlocking pattern, groovy, afro-latin | party percussion → tambourine on 2 and 4 with a steady shaker, driving, disco |
| FX | nice effects → airy ambient textures, reverse swells into sections, dreamy, cinematic | build-up effects → noise sweeps and risers that build into sections, tense, EDM |

### 7.6 Song chip guidance

The tempo, time signature, key and style chips explain where their values come from (tooltips in §8, warnings in
§6.5). The key chooser offers only major and minor keys, with the modal tip; time signatures outside the reliable set
show the amber icon; a tempo outside 30–300 BPM shows how it is generated.

### 7.7 More options

| Control | Values (default first) | Copy | ID | Condition |
| --- | --- | --- | --- | --- |
| Follow description | Balanced; Loose; Strict | Follow description | `ui.options.follow` | Conditional (P5.6) |
| Variation | Balanced; Steady; Adventurous | Variation | `ui.options.variation` | Conditional (P5.6) |
| Performance | New each time; Keep | Performance; Keep #{seed} | `ui.options.performance`, `ui.options.keepSeed` | always |
| Avoid | empty text field, up to 100 characters; placeholder "e.g. distortion, reverb" | Avoid | `ui.options.avoid` | Conditional (P5.6) |
| Reset to defaults | text button | Reset to defaults | `ui.options.reset` | always |

- The popover (D23) has a title ("More options") and one control per line: its label at the left, a segmented control
  at the right (*Avoid*: a text field), and *Reset to defaults* at the bottom. Controls removed after P5.6 leave no
  gap.
- *Keep* reuses the performance number of the selected take, or of the last take when none is selected, and shows it
  ("Keep #48213"). With no takes yet, *Keep* picks a new number and keeps it.
- The values are stored with the project; the popover always opens from its toggle and closes like every popover.

### 7.8 Take details

The details popover (§6.9):

| Field | Copy | ID |
| --- | --- | --- |
| Title | Take {n} · {Instrument} | `ui.takes.detailsTitle` |
| Description used | Description: {description} | `ui.takes.detailsDescription` |
| Quality | Quality: {quality} | `ui.takes.detailsQuality` |
| Options | Follow description: {value} · Variation: {value} (only the options that exist) | `ui.takes.detailsOptions` |
| Performance | Performance: #{seed} | `ui.takes.detailsSeed` |
| Made at | Made at {bpm} BPM, {metre}, {key} | `ui.takes.detailsMadeAt` |
| When | Made {date and time} | `ui.takes.detailsWhen` |
| Buttons | Refine this take · Copy description | `ui.takes.refine`, `ui.takes.copyDescription` |

## 8. Tooltip catalogue

Every interactive control has an entry (plan §6.8 item 10, Appendix J.1). The tooltip shows the title in bold, then
the body, then the Tip line in the accent colour (hidden when *Show tips and hints* is off), with the shortcut at the
right. Title and body are also the control's accessible name and description (§11). Behaviour: 600 ms delay, 100 ms
when moving between controls within 1.5 s; shown on keyboard focus; hidden while typing; Esc closes; placed so it does
not cover the focused field. A disabled control's tooltip adds its reason (§9.1) as the last line of the body.

### 8.1 Header, engine and setup

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.header.engine` | Engine status chip | Sound engine | Shows whether Sideman is ready and where it runs: this computer's processor or graphics card. | Click for details and to restart it. | |
| `tip.header.settings` | Settings | Settings | Sound engine files, performance, notes, takes, appearance and help. | | |
| `tip.engine.restart` | Restart engine | Restart engine | Stops the sound engine and starts it again. Unfinished work is cancelled. | | |
| `tip.engine.settings` | Sound engine settings | Sound engine settings | Opens the sound engine section of Settings. | | |
| `tip.welcome.download` | Download (welcome card) | Download | Starts the one-time download of the sound engine. You can pause it and keep working. | | |
| `tip.welcome.notNow` | Not now | Not now | Look around first. You can start the download any time. | | |
| `tip.welcome.included` | What's included | What's included | The parts of the sound engine and their sizes. | | |
| `tip.download.pause` | Pause download | Pause download | Stops the download for now. | | |
| `tip.download.resume` | Resume download | Resume download | Continues where it stopped. | | |

### 8.2 Listen and song card

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.listen.grab` | Grab from project (REAPER) | Grab from project | Reads your other tracks instantly, without playing them. Uses the time selection, else the loop, else up to 4 minutes from the start. | Mute tracks you don't want Sideman to hear. | |
| `tip.listen.trackPicker` | Track picker ▾ (REAPER) | Tracks Sideman hears | Choose which tracks *Grab from project* reads. Muted tracks are left out unless you tick them. | | |
| `tip.listen.listen` | Listen while playing | Listen while playing | Records the song from Sideman's sidechain input the next time you press Play. | Send your mix or a bus to the sidechain first; the setup guide shows how for your DAW. | |
| `tip.listen.drop` | Drop area | Drop a bounce | Drop an audio file of your song: WAV, AIFF, FLAC, MP3 or OGG. | Use at least 10 seconds; 30 seconds or more gives the best fit. | |
| `tip.listen.cancel` | Cancel (waiting or reading) | Cancel | Stops without changing your song. | | Esc |
| `tip.listen.stop` | Stop listening | Stop listening | Keeps what Sideman has heard so far. | | |
| `tip.listen.setupGuide` | How to set it up | How to set it up | Opens the setup guide for sending your song to Sideman in your DAW. | | |
| `tip.drop.atPlayhead` | At the playhead | Start at the playhead | The audio begins where your playhead is. | | |
| `tip.drop.atBarOne` | At bar 1 | Start at bar 1 | The audio begins at the start of your project. | | |
| `tip.song.waveform` | Song waveform | Your song | {length} of your song, {source}. | | |
| `tip.song.replace` | Replace | Replace the song | Capture a different section of your song. Your takes are kept. | | |
| `tip.song.tempo` | Tempo chip | Tempo | From your project. The part is played at this tempo and locked to your grid. | No need to write the tempo in the description. | |
| `tip.song.metre` | Time signature chip | Time signature | From your project. | Sideman follows 2/4, 3/4, 4/4 and 6/8 most reliably. | |
| `tip.song.key` | Key chip | Key | What Sideman heard in your song. Click to change it. | For modal songs, choose the closest major or minor key. | |
| `tip.song.keyChoice` | A key in the key chooser | {key} | Sideman plays the part in {key}. | | |
| `tip.song.keyAuto` | Let Sideman decide | Let Sideman decide | No key is set; each take is played in the key that fits best and shows it. | | |
| `tip.song.style` | Style chip | What Sideman heard | Style words from listening to your song. They shape the suggestions. Click to read them all. | | |

### 8.3 Describe

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.describe.guide` | Guide (ⓘ) | How to describe a part | Tips and examples for {instrument}. | | |
| `tip.describe.instrument` | Instrument tile | {Instrument} | The part Sideman will play. Each take contains only this instrument. | | |
| `tip.describe.suggestion` | Suggestion card | {Title} | A starting point picked for your song. Click to load it into the description. | Suggestions favour parts your song doesn't have yet. | |
| `tip.describe.previous` | ‹ | Previous suggestions | | | |
| `tip.describe.next` | › | Next suggestions | | | |
| `tip.describe.more` | ↻ | More suggestions | Shows a new set of suggestions. | | |
| `tip.describe.editor` | Description editor | Description | Tell Sideman how the part should sound and be played. | Specific beats vague: “warm fingerstyle bass, laid-back” works better than “nice bass”. | |
| `tip.describe.counter` | Character counter | Description length | Descriptions can be up to 400 characters. | | |
| `tip.describe.chip` | Chip | {Chip} | Click to turn it on or off; right-click for alternatives. | | |
| `tip.describe.chipRemove` | Chip × | Remove “{chip}” | | | |
| `tip.describe.polish` | Polish | Polish | Rewrites your description in the phrasing Sideman understands best. You'll see the changes and can undo them. | Works best on short descriptions. | |
| `tip.describe.polishUse` | Use this | Use this | Replaces your description with the polished one. | | Ctrl/Cmd+Z undoes it |
| `tip.describe.polishKeep` | Keep mine | Keep mine | Discards the polished version. | | |
| `tip.describe.variations` | Variations | Variations | Three versions of your description, each changing one or two ideas. | Generate two variations to hear what a word changes. | Ctrl/Cmd+D |

### 8.4 Description guidance

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.describe.balance` | Balance dots | Description balance | Lit dots show what your description covers: Sound, Playing, Feel, Style. Click an empty dot for ideas. | Three or four lit dots usually give the most predictable takes. | |
| `tip.describe.addSound` | + Sound | Sound | The instrument's type and tone, e.g. “upright bass”, “warm”, “punchy”. | Texture words like warm, crisp or airy also shape the mix. | |
| `tip.describe.addPlaying` | + Playing | Playing | Technique and role, e.g. “walking”, “arpeggiated”, “locked to the kick”. | | |
| `tip.describe.addFeel` | + Feel | Feel | Rhythm, groove and energy, e.g. “laid-back”, “driving”, “half-time feel”. | | |
| `tip.describe.addStyle` | + Style | Style | Genre, era and production, e.g. “70s soul”, “modern trap”, “live recording”. | Describe eras and genres rather than specific artists. | |
| `tip.describe.addShape` | + Shape, conditional (P5.6) | Shape | How the part develops, e.g. “sparse at first, fuller later”. | | |
| `tip.describe.fix` | Hint fix button | {Fix label} | Applies the suggested change. | | Ctrl/Cmd+Z undoes it |
| `tip.describe.dismiss` | Hint × | Dismiss this tip | It stays hidden until you change the description. | | |
| `tip.guide.example` | Specific example in the guide | Use this example | Loads it into the description. | | |
| `tip.panel.close` | Slide-over close | Close | | | Esc |

### 8.5 Generate

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.generate.quality` | Quality | Quality | Draft is quickest for trying ideas; Best is the most detailed. About {eta} per take on this computer. | Find the right description in Draft, then use *Refine this take* to render it in Best. | |
| `tip.generate.takes` | Takes | Takes | How many versions to make. Each take is a different performance of the same description. | | |
| `tip.generate.length` | Length (no song) | Length | How long the part is while there's no song yet. | | |
| `tip.generate.generate` | Generate | Generate | Sideman writes the part in the background; you can keep working or close the window. | | Ctrl/Cmd+Enter |
| `tip.generate.cancel` | Cancel (progress) | Cancel | Stops writing the part. Finished takes are kept. | | Esc |
| `tip.generate.moreOptions` | More options | More options | Finer control over how Sideman follows your description. | | |
| `tip.generate.follow` | Follow description, conditional (P5.6) | Follow description | Strict sticks closely to your words; Loose leaves Sideman more freedom. | If takes ignore a detail, try Strict before rewriting. | |
| `tip.generate.variation` | Variation, conditional (P5.6) | Variation | How different takes are from each other. Steady keeps them close; Adventurous explores. | | |
| `tip.generate.performance` | Performance | Performance | “New each time” gives fresh takes; “Keep” reuses one performance so you hear exactly what a description change does. | | |
| `tip.generate.avoid` | Avoid, conditional (P5.6) | Avoid | Sounds you don't want, e.g. “distortion, reverb”. | | |
| `tip.generate.reset` | Reset to defaults | Reset options | Sets the options back to their defaults. | | |
| `tip.generate.downloadAndGenerate` | Download and generate | Download and generate | Downloads the Sketch performer ({size}), then writes the part. | | |

### 8.6 Takes and notes

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.takes.card` | Take card | Take {n} | Click to choose it; you hear it with your song while your DAW plays. Drag it onto a track to place the audio. | | ←/→ |
| `tip.takes.notes` | ♪ chip | Notes | Drag into your DAW as MIDI; click to show the notes. | | N |
| `tip.takes.notesWriting` | ♪ chip, writing | Writing out the notes… | The audio take is ready to use meanwhile. | | |
| `tip.takes.notesFailed` | ♪ chip, failed | Notes not written out | Sideman couldn't write out the notes for this take. | Use *Write out notes again* in the take's menu. | |
| `tip.takes.notesOff` | ♪ chip, automatic notes off | Write out the notes | Writes out the notes for this take. | | |
| `tip.takes.notesUnavailable` | Notes items, instruments without notes | Notes | Notes are written out for pitched instruments. | | |
| `tip.takes.monitor` | With song / Alone | With song or alone | Hear the take with the rest of the song on this track, or on its own. | | |
| `tip.takes.level` | Take level | Take level | How loud the takes play, from −60 to +12 dB. | | |
| `tip.takes.muted` | Takes muted badge | Takes muted | Take playback is off, so the takes are silent. Click to turn it on; if your DAW automates it, the automation decides. | | |
| `tip.takes.playFromStart` | ▶ on a take card (REAPER) | Play from the take's start | Moves REAPER's play cursor to where this take starts and plays it with your song. | | |
| `tip.takes.compare` | Compare | Compare | Switch between two takes in time with the song. | | ←/→ |
| `tip.takes.fitAll` | Fit all | Fit all to {bpm} BPM | Stretches every take marked *Tempo changed* to the project tempo. | | |
| `tip.takes.tempoBadge` | Tempo changed badge | Fit to new tempo | Your project tempo changed since this take was made; Sideman stretches it to match. | | |
| `tip.takes.details` | Take number | Details | The description, quality and performance this take was made with. | | |
| `tip.takes.menu` | ⋯ | More actions | | | |
| `tip.takes.place` | Place on track (REAPER) | Place on track | Puts the take on this track at the right position. | Undo in REAPER with Ctrl/Cmd+Z. | |
| `tip.takes.refine` | Refine this take | Refine this take | Loads this take's description and keeps its performance, so only your changes are heard. | Also the way to render a Draft idea in Best. | |
| `tip.takes.copyDescription` | Copy description | Copy description | Copies the description this take was made with. | | |
| `tip.takes.exportAudio` | Export audio… | Export audio | Saves the take as a WAV file. | | |
| `tip.takes.exportMidi` | Export MIDI… | Export MIDI | Saves the take's notes as a MIDI file. | | |
| `tip.takes.exportScore` | Export score (MusicXML)… | Export score | Saves the take's notes as a score for notation apps. | | |
| `tip.takes.showInFolder` | Show in folder | Show in folder | Opens the folder with this take's file. | | |
| `tip.takes.placeNotes` | Place notes on new track (REAPER) | Place notes on new track | Adds a MIDI track below with this take's notes. | Add an instrument to the new track to hear them. | |
| `tip.takes.writeNotesAgain` | Write out notes again | Write out notes again | Writes out this take's notes once more. | | |
| `tip.takes.delete` | Delete | Delete take | You can undo for 10 seconds. | | Delete |
| `tip.takes.trash` | Trash zone | Delete take | Drop the take here to delete it. You can undo for 10 seconds. | | |
| `tip.takes.remove` | Remove (audio missing) | Remove take | Removes this take from the tray; its file is already gone. | | |
| `tip.toast.undo` | Undo (toast) | Undo | | | Ctrl/Cmd+Z |

### 8.7 Settings

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.settings.engine` | Sound engine section | Sound engine files | Where Sideman keeps its engine and how much space it uses. | Deleted files are downloaded again when needed. | |
| `tip.settings.showFolder` | Show in folder | Show in folder | Opens the sound engine folder. | | |
| `tip.settings.download` | Download (component) | Download {component} | Downloads it now ({size}). | | |
| `tip.settings.repair` | Repair (component) | Repair {component} | Downloads a fresh copy of its damaged files. | | |
| `tip.settings.delete` | Delete (component) | Delete {component} | Frees {size}. Sideman downloads it again when it's needed. | | |
| `tip.settings.device` | Device | Device | Where the sound engine runs. A graphics card is faster when one is available. | | |
| `tip.settings.defaultQuality` | Default quality | Default quality | The quality new Sideman windows start with. | | |
| `tip.settings.memory` | Memory budget | Memory budget | How much memory the sound engine may use; lower values free memory sooner. | | |
| `tip.settings.notesAuto` | Write out notes automatically | Write out notes automatically | Notes for pitched takes are ready as soon as the take is. | | |
| `tip.settings.midiTiming` | MIDI timing | MIDI timing | As played keeps the feel; Quantised snaps notes to the grid. | | |
| `tip.settings.pitchBends` | Include pitch bends | Include pitch bends | Adds bends and slides to single-line parts. | | |
| `tip.settings.autoSelect` | Hear the first take automatically | Hear the first take automatically | When takes are ready, the first one becomes the take you hear while your DAW plays. | | |
| `tip.settings.embed` | Embed takes in this project | Embed takes in this project | Stores this project's takes inside the project, so it opens complete on another computer. Makes the project file larger. | | |
| `tip.settings.theme` | Theme | Theme | Dark, light, or the same as your system. | | |
| `tip.settings.reduceMotion` | Reduce motion & effects | Reduce motion & effects | Shortens or turns off animations and blur. | | |
| `tip.settings.tips` | Show tips and hints | Show tips and hints | Tip lines, description tips and the tour. Warnings always show. | | |
| `tip.settings.guide` | How to describe a part | How to describe a part | Tips and examples for the selected instrument. | | |
| `tip.settings.tour` | Show the tour again | Show the tour again | | | |
| `tip.settings.userGuide` | User guide | User guide | Opens the Sideman user guide. | | |
| `tip.settings.licences` | Open-source licences | Open-source licences | Opens the licence notices in your text viewer. | | |
| `tip.settings.diagnostics` | Copy diagnostics | Copy diagnostics | Copies technical details for support. | | |
| `tip.settings.verbose` | Verbose logging | Verbose logging | Writes more detail to Sideman's log, including your descriptions. Turn it on only when support asks. | | |

### 8.8 Tour

| ID | Control | Title | Body | Tip | Shortcut |
| --- | --- | --- | --- | --- | --- |
| `tip.tour.next` | Next | Next | | | Enter |
| `tip.tour.skip` | Skip | Skip the tour | You can see it again from Settings. | | Esc |

## 9. Message catalogue

Copy that §5–§7 did not already give, and a consolidated view of the rest. Plural forms follow the locale's rules
(shown here for English: "1 take", "2 takes").

### 9.1 Labels, buttons and reasons

| ID | Copy |
| --- | --- |
| `ui.app.name` | Sideman |
| `ui.step.listen`, `ui.step.describe`, `ui.step.generate` | Listen · Describe · Generate |
| `ui.listen.grab` | Grab from project |
| `ui.listen.listen` | Listen while playing |
| `ui.listen.drop` | or drop a bounce |
| `ui.listen.readingTracks` | Reading your tracks… |
| `ui.listen.readingFile` | Reading the file… |
| `ui.common.cancel` | Cancel |
| `ui.common.close` | Close |
| `ui.common.undo` | Undo |
| `ui.common.tryAgain` | Try again |
| `ui.common.showInFinder`, `ui.common.showInExplorer`, `ui.common.showInFiles` | Show in Finder · Show in Explorer · Show in Files |
| `ui.common.openFolder` | Open folder |
| `ui.song.replace` | Replace |
| `ui.song.keyUnknown` | Key ? |
| `ui.song.keyMajor`, `ui.song.keyMinor` | Major · Minor |
| `ui.describe.chooseInstrument` | Choose the instrument Sideman should play. |
| `ui.describe.ghostNoInstrument` | Choose an instrument first. |
| `ui.describe.polish` | Polish |
| `ui.describe.counter` | {count} / 400 |
| `ui.describe.addSound`, `ui.describe.addPlaying`, `ui.describe.addFeel`, `ui.describe.addStyle`, `ui.describe.addShape` | + Sound · + Playing · + Feel · + Style · + Shape |
| `ui.describe.reasonPolishEmpty` | Write a description first. |
| `ui.describe.reasonPolishEngine` | Waiting for the sound engine… |
| `ui.generate.quality` | Quality |
| `ui.generate.draft`, `ui.generate.good`, `ui.generate.best` | Draft · Good · Best |
| `ui.generate.takes` | Takes |
| `ui.generate.generate` | Generate |
| `ui.generate.stopping` | Stopping… |
| `ui.generate.takeOf` | Take {n} of {count} |
| `ui.generate.etaLeft` | {eta} left |
| `msg.generate.etaPerTake` | {eta} per take |
| `msg.generate.etaUnknown` | Timing appears after the first take |
| `ui.generate.noSong` | No song yet: Sideman plays the part on its own. |
| `ui.generate.length` | Length |
| `ui.generate.lengthFromSelection` | Length: time selection, {length} (bars {first}–{last}) |
| `ui.generate.lengthFromLoop` | Length: loop, {length} (bars {first}–{last}) |
| `ui.generate.reasonNoEngineFiles` | Download the sound engine to start. |
| `ui.generate.reasonEngineNotReady` | Waiting for the sound engine… |
| `ui.generate.reasonNoInstrument` | Choose an instrument first. |
| `ui.generate.reasonEmpty` | Describe the part, or pick a suggestion. |
| `ui.generate.reasonTooShort` | The song is shorter than 10 seconds. Capture a longer section. |
| `ui.generate.reasonLowMemory` | This computer has too little memory for songs over 60 seconds. Capture a shorter section. |
| `ui.options.balanced`, `ui.options.loose`, `ui.options.strict` | Balanced · Loose · Strict |
| `ui.options.steady`, `ui.options.adventurous` | Steady · Adventurous |
| `ui.options.newEachTime`, `ui.options.keep` | New each time · Keep |
| `ui.takes.title` | Takes |
| `ui.takes.empty` | Your takes appear here. |
| `ui.takes.take` | Take {n} |
| `ui.takes.withSong`, `ui.takes.alone` | With song · Alone |
| `ui.takes.compare` | Compare |
| `ui.takes.level` | Take level |
| `ui.takes.mutedBadge` | Takes muted |
| `ui.takes.playFromStart` | Play from the take's start |
| `ui.takes.place` | Place on track |
| `ui.takes.placedBadge` | Placed ✓ |
| `ui.takes.badgeTempo` | Tempo changed |
| `ui.takes.audioMissing` | Audio missing |
| `ui.takes.menuRefine`, `ui.takes.menuCopy`, `ui.takes.menuDetails`, `ui.takes.menuFit` | Refine this take · Copy description · Details · Fit to new tempo |
| `ui.takes.menuExportAudio`, `ui.takes.menuExportMidi`, `ui.takes.menuExportScore`, `ui.takes.menuShow` | Export audio… · Export MIDI… · Export score (MusicXML)… · Show in folder |
| `ui.takes.menuNotesAgain`, `ui.takes.menuPlaceNotes`, `ui.takes.menuDelete`, `ui.takes.menuRemove` | Write out notes again · Place notes on new track · Delete · Remove |
| `ui.takes.reasonNotesWriting` | Sideman is still writing out the notes. |
| `ui.takes.reasonNotesFailed` | The notes for this take aren't written out. Use *Write out notes again*. |
| `ui.takes.reasonNoSelection` | Choose a take first. |
| `ui.download.progress` | Downloading the sound engine · {percent} · {speed} · {eta} left |
| `ui.download.paused` | Download paused at {percent}. |
| `ui.download.checking` | Checking the downloaded files… |
| `ui.download.postponed` | The sound engine needs a one-time download ({size}). |
| `ui.download.pause`, `ui.download.resume`, `ui.download.start` | Pause · Resume · Download |
| `ui.settings.title` | Settings |
| `ui.settings.sectionEngine`, `ui.settings.sectionPerformance`, `ui.settings.sectionNotes`, `ui.settings.sectionTakes`, `ui.settings.sectionAppearance`, `ui.settings.sectionHelp`, `ui.settings.sectionAbout` | Sound engine · Performance · Notes · Takes · Appearance · Help · About |
| `ui.settings.statusReady`, `ui.settings.statusMissing`, `ui.settings.statusDownloading`, `ui.settings.statusPaused`, `ui.settings.statusChecking`, `ui.settings.statusDamaged` | Ready · Not downloaded · Downloading {percent} · Paused · Checking… · Damaged |
| `ui.settings.componentDownload`, `ui.settings.componentRepair`, `ui.settings.componentDelete` | Download ({size}) · Repair · Delete |
| `ui.settings.deviceAuto`, `ui.settings.deviceCpu`, `ui.settings.deviceIntegrated` | Automatic (recommended) · This computer's processor · {name} (integrated, slower) |
| `ui.settings.qualityRecommended` | {quality} (recommended for this computer) |
| `ui.settings.memoryAuto` | Automatic |
| `ui.settings.asPlayed`, `ui.settings.quantised` | As played · Quantised |
| `ui.settings.dark`, `ui.settings.light`, `ui.settings.matchSystem`, `ui.settings.on`, `ui.settings.off` | Dark · Light · Match system · On · Off |
| `ui.settings.thisProject` | This project |

### 9.2 Progress phases

| ID | Copy | Shown |
| --- | --- | --- |
| `phase.queued` | Waiting for another Sideman to finish… | first, when another instance is generating |
| `phase.preparing` | Getting the sound engine ready… | when the engine still has to load what it needs |
| `phase.reading` | Reading the song… | with a song |
| `phase.writing` | Writing the {part}… | always |
| `phase.rendering` | Rendering audio… | always |
| `phase.pickingOut` | Picking out the {instrument}… | without a song, after rendering |
| `phase.locking` | Locking to the grid… | always, last |
| `phase.listening` | Sideman is listening to the song… | analysis (song card) |
| `phase.notes` | Writing out the notes… | ♪ chip tooltip |
| `phase.fitting` | Fitting to {bpm} BPM… | take card |
| `phase.polishing` | Polishing… | *Polish* button |
| `phase.download` | Downloading the sound engine | download strip |
| `phase.checking` | Checking the downloaded files… | download strip |

The phase list shows the phases that apply, in this order, with ticks for finished ones; "Take {n} of {count}"
under it.

### 9.3 Toasts and confirmations

| ID | Copy | Action |
| --- | --- | --- |
| `msg.engine.downloadDone` | The sound engine is ready: {size} in {path}. | Show in folder |
| `msg.song.replaced` | New song ready. Your takes are kept. | |
| `msg.listen.limit` | Sideman listened to the first 4 minutes. | |
| `msg.drop.limit` | Sideman uses the first 4 minutes. | |
| `msg.generate.cancelled` | Generation cancelled. Finished takes are kept. | |
| `msg.takes.deleted` | Take {n} deleted. | Undo |
| `msg.takes.copied` | Description copied. | |
| `msg.takes.placed` | Take {n} placed on this track. Undo in REAPER with Ctrl/Cmd+Z. | |
| `msg.takes.pressPlay` | Press Play in your DAW to hear Take {n} with your song. | |
| `msg.export.saved` | Saved {file name}. | Show in folder |
| `msg.notes.placed` | Notes placed. Add an instrument to the new track to hear them. | |
| `msg.settings.diagnosticsCopied` | Diagnostics copied. Paste them into your message to support. | |
| `msg.settings.componentDeleted` | {component} deleted: {size} freed. | |

### 9.4 Errors

Every error says what happened, why, and what to do (plan §5.8). The plugin maps engine error codes to these entries;
engine text never reaches the screen and goes only to the log and *Copy diagnostics*. The first five strings exist in
`Strings.h` since P0.5 (shown with their current wording).

| ID | When (error code or condition) | Copy | Fix | Where |
| --- | --- | --- | --- | --- |
| `err.engineMissing` | `engine_missing` | The sound engine is missing: its files are not in this Sideman installation. Reinstall Sideman to restore them. | none | header popover, banner |
| `err.engineLaunchFailed` | `engine_launch_failed` | The sound engine couldn't start: your system refused to run it. Restart the engine, or restart your DAW if this keeps happening. | Restart engine | header popover |
| `err.engineStartTimeout` | `engine_start_timeout` | The sound engine didn't start in time: your computer may be busy. Restart the engine to try again. | Restart engine | header popover |
| `err.storageUnavailable` | storage folders cannot be resolved | The sound engine couldn't start: Sideman can't find your user folders. Check that your home folder exists and is writable, then restart the engine. | Restart engine | header popover |
| `err.engineUnreachable` | health check fails | The sound engine stopped responding: it may have closed unexpectedly. Restart the engine to continue. | Restart engine | header popover |
| `err.engineStoppedDuringJob` | the engine stops during a generation, analysis or fitting | Sideman stopped working on this: the sound engine closed unexpectedly. Restart the engine, then try again. | Restart engine | region banner |
| `err.downloadOffline` | download cannot reach the network | The download stopped: Sideman can't reach the download server. Check your internet connection, then resume; Sideman continues where it stopped. | Resume | Listen banner |
| `err.downloadServer` | download server errors | The download stopped: the download server didn't respond as expected. Try again in a few minutes. | Resume | Listen banner |
| `err.diskFull` | not enough free space (before or during a download, or when saving a take) | Not enough disk space: {free} free, {needed} needed. Free up space on this disk, then try again. | Open folder | region banner |
| `err.folderReadOnly` | the models, takes or exports folder cannot be written | Sideman can't save files in {path}: the folder is read-only. Check the folder's permissions, then try again. | Show in folder | region banner |
| `err.fileDamaged` | a downloaded file fails its checksum | A downloaded file was damaged, so Sideman removed it. Download it again to continue. | Download again | Listen banner |
| `err.engineFilesDamaged` | an installed component fails its check | Some sound engine files are damaged ({component}). Repair them to continue. | Repair | header popover, Settings |
| `err.songTooShort` | capture or file under 10 seconds | That's only {seconds} seconds of song. Sideman needs at least 10 seconds to play along. Capture a longer section. | Listen again, Grab again or Choose another file (the way it was captured) | Listen banner |
| `err.listenSilent` | capture with no signal | Sideman heard only silence: nothing reached its Song input. Send your mix or a bus to Sideman's sidechain, then listen again. | How to set it up; Listen again | Listen banner |
| `err.grabNothing` | no unmuted, ticked track | There's nothing for Sideman to hear: the other tracks are muted or left out. Choose the tracks to hear, then grab again. | Choose tracks | Listen banner |
| `err.grabFailed` | REAPER returns no audio | Sideman couldn't read your tracks: REAPER didn't hand over their audio. Try again, or use Listen while playing. | Try again | Listen banner |
| `err.dropUnreadable` | the file cannot be decoded | Sideman couldn't read {file name}: the file may be damaged or use an unusual format. Export it again as WAV and drop it here. | none | Listen banner |
| `err.analysisFailed` | `audio.analyze` fails | Sideman couldn't finish listening to the song: the sound engine reported a problem. Suggestions stay general, and you can still generate. | Try again | Listen banner |
| `err.polishFailed` | `prompt.polish` fails | Sideman couldn't polish this description: the sound engine is busy or reported a problem. Your text is unchanged. | Try again | check line |
| `err.generateFailed` | `audio.generate` fails (other causes) | Sideman couldn't finish the {part}: the sound engine reported a problem. Try again; if it keeps happening, copy the diagnostics for support. | Try again; Copy diagnostics | Generate banner |
| `err.outOfMemory` | the engine reports too little memory | Sideman ran out of memory while writing the {part}. Close other programs, or choose Draft or a shorter section, then try again. | Try again | Generate banner |
| `err.takeAudioMissing` | a take's file is gone | Audio missing: Sideman can't find this take's file. It may have been moved or deleted. | Remove | take card |
| `err.placeFailed` | REAPER rejects the new item | Sideman couldn't place the take: REAPER didn't accept the new item. Check that the project's media folder can be written to, then try again. | Try again | Takes banner |
| `err.exportFailed` | an export cannot be written | Sideman couldn't save {file name}: {reason}. Choose another folder, then try again. | Try again | Takes banner |
| `err.fitFailed` | `audio.fit_tempo` fails | Sideman couldn't fit Take {n} to {bpm} BPM: the sound engine reported a problem. The take still plays at its old tempo. | Try again | Takes banner |
| `err.notesFailed` | `audio.transcribe` fails | Sideman couldn't write out the notes for Take {n}. The audio take is fine. | Write out notes again | ♪ chip, Takes banner |
| `err.placeNotesFailed` | REAPER rejects the new track or item | Sideman couldn't place the notes: REAPER didn't accept the new track. Try again. | Try again | Takes banner |
| `err.deleteWhileWriting` | Delete is chosen while a part is being written | Sideman can delete {component} once it has finished writing the part. Try again then. | none | Settings |
| `err.deleteFailed` | a component cannot be deleted | Sideman couldn't delete {component}: its files are in use or read-only. Close other Sideman windows, then try again. | Try again | Settings |
| `err.fileMissingFromInstall` | the licence notices or user guide are missing | Sideman couldn't open {document}: the file is missing from this installation. Reinstall Sideman to restore it. | none | Settings |
| `err.unknown` | any other error | Something went wrong in the sound engine, and Sideman saved the details for support. Try again; if it keeps happening, copy the diagnostics. | Try again; Copy diagnostics | region banner |

`{reason}` in `err.exportFailed` is "the folder is read-only" or "the disk is full" (`err.reasonReadOnly`,
`err.reasonDiskFull`).

### 9.5 Screen-reader announcements

Polite announcements (they wait for the current speech to finish); never more than one every 2 seconds.

| ID | When | Copy |
| --- | --- | --- |
| `a11y.analysisDone` | analysis finished | Sideman finished listening: {bpm} BPM, {metre}, {key}. |
| `a11y.phase` | a new generation phase | {phase} |
| `a11y.takesReady` | takes arrive | {count} takes ready. / Take ready. |
| `a11y.notesReady` | notes ready for a take | Notes ready for Take {n}. |
| `a11y.coverage` | balance dots change | Description covers {covered}. |
| `a11y.hint` | a new warning-level hint | Tip about your description: {hint} |
| `a11y.downloadDone` | download complete | The sound engine is ready. |
| `a11y.placed` | take placed | Take {n} placed on this track. |
| `a11y.deleted` | take deleted | Take {n} deleted. Press Ctrl/Cmd+Z to undo. |
| `a11y.error` | any banner appears | the banner's copy |

## 10. Keyboard map

Shortcuts work only while Sideman's window has keyboard focus (plan §5.1). Space is never used by Sideman, so the DAW
keeps its transport key, except inside text fields, where it types a space.

| Keys | Where | Action |
| --- | --- | --- |
| Ctrl/Cmd+Enter | anywhere in Sideman | Generate |
| Esc | anywhere | Closes the topmost tooltip, menu, popover, slide-over or tour step |
| Esc | progress ring or *Cancel* focused | Cancels the running generation |
| ←/→ | takes tray, or any focus that does not use arrow keys | Selects the previous or next take; in *Compare*, switches between A and B |
| Ctrl/Cmd+D | anywhere | Variations of the current description (§6.7) |
| N | anywhere outside text fields | Shows or hides the selected take's notes |
| Tab, Shift+Tab | anywhere | Moves through the controls in visual order: header, Listen, Describe, Generate, Takes |
| Enter | focused control | Activates it (loads a suggestion, selects a tile, opens a chip's menu with the menu key) |
| Arrow keys | tiles, segments, carousel, menus, sliders | Move within the control |
| Home, End | carousel, tray, menus | First or last item |
| Menu key, Shift+F10 | chip, take card | Opens its menu |
| Delete, Backspace | focused take card | Deletes the take (undo toast) |
| Alt+←/→ | focused take card | Moves the take left or right in the tray (keyboard alternative to dragging) |
| Ctrl/Cmd+C | focused take card | Copies the take's description |
| Ctrl/Cmd+Z, Shift+Ctrl/Cmd+Z | description editor; after deleting a take | Undo and redo (§6.7); restores a deleted take while its toast shows |

## 11. Accessibility

- **Names and descriptions:** every control's accessible name is its tooltip title and its accessible description is
  the tooltip body (plus the Tip line when tips are on). Controls without visible text (icon buttons, dots, chips'
  ×) are named the same way.
- **Roles:** instrument tiles form a radio group named "Instrument"; segmented controls are radio groups; chips are
  toggle buttons; the carousel and the tray are lists; take cards are list items with actions; the ♪ chip is a button;
  the check line is a status region.
- **Values read aloud:** song card "Song from {start} to {end}, {bpm} BPM, {metre}, {key}"; take card "Take {n},
  {Instrument}, quality {quality}, {length}, {notes state}, {selected or not}"; notes preview "{count} notes from
  {lowest} to {highest}"; balance dots "Covers {covered}".
- **Focus:** a visible 2 px accent ring on every focusable control; focus moves into an opened overlay and returns to
  its control when the overlay closes; arriving takes, hints and toasts never take focus.
- **Announcements:** §9.5.
- **Contrast and colour:** text meets WCAG AA (4.5:1, 3:1 for large text and icons) in both themes; no state is shown
  by colour alone (warnings have an icon, A/B have letters, the selected take has an outline and a "selected" value).
- **Targets:** at least 28 × 28 px at 100 % scale.
- **Alternatives to dragging:** *Export audio…*, *Export MIDI…*, *Place on track* (REAPER), Alt+←/→ for reordering,
  the menu's *Delete* for the trash zone.
- **Motion:** *Reduce motion & effects* follows the system setting by default (§12); no information is conveyed only
  by animation.
- **Scaling:** the layout works from 75 % to 200 % scale (checked in P10.4).

## 12. Motion and effects

Durations and easings come from plan §5.5 (named in `design/tokens.json`, P1.2). Nothing lasts longer than 400 ms
except continuous indicators.

| Transition | Duration | Easing | With *Reduce motion & effects* |
| --- | --- | --- | --- |
| Hover, press | 120 ms | easeOutCubic | 0 ms |
| Chip on/off morph, tile selection, drag-over glow | 120 ms | easeOutCubic | 0 ms |
| Tooltip appear and hide | 120 ms fade after the delay | easeOutCubic | 80 ms fade |
| Popover and menu | 120 ms, scale 0.98 → 1 and fade | easeOutCubic | 80 ms fade |
| Balance dot fill | 200 ms | easeOutCubic | 0 ms |
| State changes within a region (controls ↔ progress, chips filled, ♪ chip scale-in, notes preview cross-fade, suggestion re-rank cross-fade, hint fade) | 200 ms | easeInOutCubic | 80 ms fade, no scale |
| Toast in and out | 200 ms, slide 8 px and fade | easeOutCubic | 80 ms fade |
| Slide-over, takes tray reveal, welcome card collapse, coach mark move, "Placed ✓" flight | 320 ms | easeOutCubic entering, easeInOutCubic moving | 80 ms fade |
| List reveals (new take cards, menu items) | 30 ms stagger | easeOutCubic | no stagger |
| Card lift on drag | 120 ms to scale 1.03 and elevation 2 | easeOutCubic | no scale; elevation only |
| Drag release, tray reorder | critically damped spring | spring | 0 ms |
| Skeleton shimmer | 1.2 s loop | linear | static tint |
| Progress ring | continuous sweep (indeterminate) or eased fill (determinate) | linear | static ring with percentage |
| Live listening waveform | follows the audio | | unchanged |

- **Effects:** glass surfaces blur a cached image of what is beneath, refreshed only when that changes (plan §5.2).
  With *Reduce motion & effects* on, or when the adaptive quality monitor sees more than 12 ms per frame for 30 frames
  in a row, glass becomes the opaque surface-1 colour, noise is off and shadows use the cached level-1 shadow only.
  Adaptive quality restores full effects the next time the window opens.
- **Animated hints** of the *No song yet* state play once per window opening, at most three times per project.

## 13. Host-specific variations

### 13.1 REAPER

With REAPER's functions available (VST3 now; CLAP after P6.2; AU after verification in P6.2):

- *Grab from project* is the primary Listen action, with the track picker and the selection/loop/project caption.
- *Place on track* in the tray footer; *Place notes on new track* in the card menu; ▶ *Play from the take's start* on
  every take card (§6.9).
- Positions use REAPER's tempo map; take placement and notes placement are single undo steps.
- The tour's first and last steps use the REAPER copy (§6.16).

### 13.2 REAPER without its functions, and every other host

- No *Grab from project*, *Place on track* or *Place notes on new track*: these controls are absent, and the tour and
  hints use the other-host copy.
- *Listen while playing* is the primary Listen action; the drop area stays available.
- The tray footer shows "Drag a take onto any track to place it."
- "How to set it up" opens the DAW setup guide (`docs/DAW_SETUP.md`, plan §14), which explains sidechain routing per
  host: Logic Pro (the plugin window's side-chain menu), Ableton Live, Bitwig Studio, Cubase, Studio One, FL Studio.
- Until P6.2 adds REAPER's functions to the CLAP version, Sideman in REAPER as CLAP looks like this.

### 13.3 Transport, rendering and positions

- Takes play only while the DAW plays, locked to the project position; the "Press Play" hint covers the stopped
  state (§5.6).
- Offline rendering (bouncing) plays the selected take exactly as playback does; nothing changes on screen.
- When the host reports no musical position, positions are shown as time instead of bars.
- A changed sample rate resamples the takes in the background; playback continues once the resampled take is ready.
- A changed project tempo marks affected takes with "Tempo changed" (§6.11).

## 14. Decisions

Choices the plan left open, decided by the owner on 2026-12-22 (D1–D21: each the recommended option of the decision
questionnaire; D22 and D23: the layouts the prototype proposed, P1.3). The sections named in the last column carry the
details.

| # | Topic | Decision | Plan reference | Details |
| --- | --- | --- | --- | --- |
| D1 | Auditioning a take | Takes play only while the DAW plays, from the take's project position. In REAPER each take card adds ▶ *Play from the take's start*, which moves REAPER's play cursor to the take and starts playback; this adds REAPER's cursor, play and play-state functions to plan Appendix B. No separate preview player. | §5.4, §8.5 step 5, Appendix B | §6.9, §13.1 |
| D2 | First take auto-auditions | *Hear the first take automatically* (default on): the first new take becomes the selected take at once, also while the DAW plays (5 ms crossfade). | §5.4 | §5.6, §6.13 |
| D3 | Settings without a section | A *Takes* section holds *Hear the first take automatically* (for the user) and *Embed takes in this project* (stored with the project); *Verbose logging* sits in *About*. | §5.3, §8.8, §8.9 | §6.13 |
| D4 | Duplicate as a variation | Ctrl/Cmd+D opens three variations of the description, each changing one or two chips; the user picks one (undoable). | §5.7, P7.4 | §6.7 |
| D5 | Compare (A/B) | A *Compare* toggle: the selected take is A, the next clicked is B; ←/→ switches between them at the same song position. | Appendix J.1 | §6.9 |
| D6 | Song monitor, take gain, take playback | The tray header shows *With song / Alone* and a take level slider; take playback stays a host parameter, with a "Takes muted" badge while it is off. | §8.2 (parameters) | §6.9 |
| D7 | Generating without a song | Allowed. The part covers the DAW's time selection or loop when one is set (10 s to 4 min); otherwise a *Length* control (15 s, 30 s, 1 min, 2 min; default 30 s) appears. The first time asks to download the Sketch performer. | §2.3, §8.5 step 3, §8.7 | §6.8 |
| D8 | Takes default | 1 take on the processor, 2 on a graphics card; stored with the project. | §5.3 | §6.8 |
| D9 | Listening while the DAW already plays | Starts at once, or at the next loop start when a loop is active. | §8.5 step 1 | §6.3 |
| D10 | Welcome card | Covers Listen and Describe until *Download* or *Not now*; *Not now* leaves a download strip and keeps the window usable. | §5.4 | §6.1 |
| D11 | Choosing an instrument after editing | A description the user wrote or changed is kept, and the check line offers fixes; an unchanged suggestion is replaced by the new instrument's top suggestion. | §5.1 principle 2, §6.5 | §6.6 |
| D12 | Replacing the song | Keeps the existing takes, with a toast saying so. | §5.4 | §6.5 |
| D13 | Instrument without notes after P8.8 | Behaves like drums (no ♪ chip, same copy). | §8.10.1, P8.8 | §1.1, §5.7 |
| D14 | User guide | Opens the guide installed with Sideman (no web address in the plugin). | §14 | §6.13 |
| D15 | Fitting to a new tempo | Per take from its badge, plus "Fit all to {bpm} BPM" in the tray header when two or more takes need it; never automatic. | §5.4, §8.5 step 7 | §6.11 |
| D16 | Copy corrections to the draft | The G1 hint and the guide footer say the key comes from the song (listening), not the project; tooltips are worded for DAW-driven playback. | §6.9, Appendix J | §7.4, §7.5, §8 |
| D17 | Narrow windows | Below 900 px wide the carousel shows two cards, the tiles scroll and Quality and Takes drop their labels; no region disappears. | §5.3 | §3.4 |
| D18 | Starting instrument | A new Sideman selects the instrument its track name names (exactly one keyword match), else none. | §5.1 principle 2, §5.9 | §6.6 |
| D19 | Esc while generating | Esc cancels a generation only while the progress ring or *Cancel* has keyboard focus; elsewhere it only closes tooltips, menus, popovers and panels. | §5.7 | §6.8, §10 |
| D20 | Engine chip wording | "Engine ready · CPU" or "· GPU"; the tooltip and popover spell out the processor or graphics card. | §5.3 | §5.1 |
| D21 | Smaller defaults | Newest takes enter at the left of the tray. Theme: Dark (default), Light, Match system. *Reduce motion & effects* follows the system by default. The empty Listen area's animated hints play at most three times per project; the tour runs once after the first download. Delete undo lasts 10 s, other toasts 6 s, paused while hovered. | §5.3, §5.5, §6.8 | §3.3, §5.6, §6.13, §6.16, §12 |
| D22 | Check line placement | The check line has its own reserved line under the guidance strip; in short windows it sits in the strip between the balance dots and the dimension menus. In the strip at 960 px it had about 250 px, and two hints shrank to a few letters. | §6.8 | §3.2, §3.4 |
| D23 | More options | A popover opened from the *More options* toggle, with segmented controls; the values are stored with the project. A row under the controls left the description editor less than two lines at 640 px. | §6.7 | §6.8, §7.7 |

## 15. Traceability

| Plan | This specification | Implemented in |
| --- | --- | --- |
| §5.1 Principles | §2.1 | all UI tasks |
| §5.3 Layout | §3 | P6.5, P7.3–P7.7 |
| §5.4 States | §5 | P7.1–P7.6, P8.7 |
| §5.5 Visual system | §4, §12 | P1.2, P6.5 |
| §5.6 Drag-and-drop | §6.4, §6.9, §6.10, §6.12 | P6.5, P7.2, P7.6, P8.7 |
| §5.7 Keyboard and accessibility | §10, §11 | P6.5, P7.9, P10.4 |
| §5.8 Copy rules | §1.1, §2.2, §9 | P7.9 (Strings.h), `check_ui_terms.py` |
| §6.3–§6.5 Suggestions and Polish | §6.6, §6.7 | P5.1–P5.4, P7.4 |
| §6.7 Request building | §6.8, §7.7 | P7.4 (Appendix D parameters) |
| §6.8 Guidance in the UI | §7, §8.4 | P7.4, P7.9 |
| §6.9 Check rules | §7.4 | P5.5, P7.4 |
| §8.5 Data flow | §6.2–§6.12 | P7.2–P7.6, P8.7 |
| §8.7 Hardware tiers | §6.1, §6.8 | P2.2, P7.1 |
| §8.9 Storage | §6.1, §6.10, §6.13 | P7.1, P7.7 |
| §8.10 Notes | §5.7, §6.12 | P8.7 |
| Appendix J.1 | §8 | P7.9 |
| Appendix J.2 | §7.2, §7.3, §7.5 | P5.1, P7.4 |
