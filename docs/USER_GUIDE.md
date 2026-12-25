# Sideman user guide

Sideman listens to your song and plays a new part for it: a bass line, drums, keys, strings or any of ten instruments.
Each part arrives as audio takes you can audition, place in your project and, for pitched instruments, as notes you
can drag into your DAW as MIDI or open as a score.

Sideman works in three steps, top to bottom in its window: **Listen**, **Describe**, **Generate**. Your takes collect
at the bottom.

## Before the first take

The first time you open Sideman it offers to download its sound engine (a one-time download; you can pause it and
keep working). *Not now* lets you look around first; the download starts whenever you choose it. Settings → Sound
engine shows the parts, their sizes and their state, and repairs a damaged one.

## 1. Listen

Sideman needs to hear the part of your song it will play along with: 10 seconds to 4 minutes.

- **Listen while playing:** click it, then press Play in your DAW. Sideman records what reaches its Song input (the
  sidechain) until you stop, the loop ends or 4 minutes pass. Send your mix or a bus to Sideman's sidechain first;
  [DAW_SETUP.md](DAW_SETUP.md) shows how in each DAW.
- **Drop a bounce:** drag a WAV, AIFF, FLAC, MP3 or OGG file onto the window and say where it starts: at the playhead
  or at bar 1. Longer files are cut to their first 4 minutes.
- **Grab from project** (REAPER): reads your other tracks instantly, without playing them, over the time selection,
  else the loop, else up to 4 minutes from the start; the line under the button says which. It reads every unmuted
  track; the ▾ beside it lets you tick the tracks Sideman hears instead (kept with the project). It uses the
  recordings without their effects.

The song card then shows the waveform with its place in your project, and the tempo, time signature and key. Tempo and
time signature come from your project; an amber mark means Sideman plays them differently (its tooltip says how). The
key comes from Sideman listening to the song; when it isn't sure the chip says "Key ?", and "changes key" when the
song moves between keys. Click the key chip to choose a major or minor key yourself, or *Let Sideman decide*; your
choice shows a pin. The style chip shows everything Sideman heard. *Replace* lets you capture another song; the current
one stays until the new one arrives (*Cancel* keeps it), and your takes stay.

## 2. Describe

Choose the instrument, then describe the part. A new Sideman chooses the instrument itself when its track's name says
it ("Bass", "Gtr 2", "Keys"); a name like "Synth Bass" or "Audio 3" leaves the choice to you.

- **Suggestions** are starting points picked for your song. Click one to load it, then make it yours; ‹ › show more,
  ↻ a new set. Choosing an instrument loads its top suggestion when the description is empty or unchanged.
- **Chips** under the text are its phrases: click one to leave it out or bring it back, × removes it, right-click for
  alternatives. *+ Sound*, *+ Playing*, *+ Feel* and *+ Style* add phrases from searchable lists; the shuffle button
  (Ctrl/Cmd+D) offers three variations. Ctrl/Cmd+Z undoes any change to the description.
- **The description** works best when it covers four things, shown by the dots under it:
  - *Sound*: the instrument and its tone ("warm fingerstyle electric bass").
  - *Playing*: what it does ("locked to the kick", "muted funk chops").
  - *Feel*: the energy ("laid-back", "driving").
  - *Style*: the genre or era ("70s soul", "modern R&B").
- **Works well:** be specific; combine all four; use texture words like warm, crisp, airy or punchy; to change over
  time, say so ("starts sparse, gets busier").
- **Avoid:** tempo, key or time signature in the text (Sideman takes them from your project and song); vocal or
  lyric words (Sideman plays instrumental parts); several other instruments (each take holds one instrument);
  opposite words together, like "dark" and "bright".
- **Polish** rewrites the description for this part alone. The changes show over your text, with the words taken out
  struck through and the words added underlined: *Use this* takes them, *Keep mine* keeps your text. Typing while it
  works stops it.
- **The check line** under the text points out what to change, with a one-click fix. The ⓘ guide lists more examples
  for each instrument, for instance "warm electric piano, gentle comping, laid-back, neo-soul" instead of "nice keys".

## 3. Generate

- **Quality:** *Draft* is quickest for trying ideas; *Good* is the everyday choice; *Best* takes longest. Under the
  buttons Sideman shows how long a take takes on this computer once it has made one.
- **Takes:** one to three per click, each a different performance of the same description.
- **Without a song,** Sideman plays the part on its own for the time selection (REAPER) or the loop when they are
  10 seconds to 4 minutes long, else for the length you choose (15 s to 2 min) from the bar at the playhead.
- **More options → Performance:** *New each time*, or *Keep* a performance so only your new words change the result.
- *Cancel* stops writing the part; finished takes are kept.
- **Ctrl/Cmd+Enter** generates from anywhere in Sideman's window.

## Takes

- **Choose a take** by clicking its card: you hear it with your song while your DAW plays, locked to the project
  position. *With song* or *Alone* chooses what the track plays besides the take; *Take level* sets its volume.
- **Compare:** switch on *Compare*, choose A and B, and switch between them with ←/→ at the same song position.
- **Place it:** drag a card onto any track (Sideman writes the WAV at your project's sample rate), or in REAPER use
  *Place on track*. In REAPER, ▶ on a card plays from the take's start.
- **Reorder** by dragging a card along the tray (Alt+←/→ with the keyboard); drop it on the trash zone, or press
  Delete, to delete it. *Undo* in the toast brings it back.
- **The take menu** (right-click): *Refine this take* (loads its description and keeps its performance, so only your
  changes are heard; also the way to render a Draft idea in Best), *Copy description*, *Details*, *Export audio…*,
  *Show in folder*, and the notes items below.
- **Fit to new tempo:** when your project's tempo changes after a take was made, its card says *Tempo changed*. Click
  the badge, or *Fit all to … BPM* above the tray, and Sideman stretches the take to the new tempo; the old version
  keeps playing until the new one is ready.
- **Projects keep their takes.** When you save, the takes move into Sideman's own folder for that project. *Embed
  takes in this project* (Settings → Takes) stores them inside the project too, so it opens complete on another
  computer.

## Notes

For pitched instruments (everything except drums, percussion and effects) Sideman writes out the notes of each take
as soon as the take is ready. The ♪ chip on the card shows their state: a small ring while Sideman writes them out,
the note icon when they are ready, the warning colour if they could not be written out.

- **See them:** click the ♪ chip, or press N, to swap the card's text for a piano roll with the playhead running
  through it.
- **Drag MIDI:** drag the ♪ chip onto a track. The file is named like the take ("Sideman Bass 120bpm A minor
  take1.mid") and starts at the take's start.
- **Export:** *Export MIDI…* and *Export score (MusicXML)…* in the take menu save the notes where you choose.
- **Place notes on new track** (REAPER): adds a MIDI track below Sideman's with the notes at the take's position, in one
  undo step. Add an instrument to the new track to hear them.
- **Write out notes again** (take menu) tries once more, for example after a failure or with automatic notes off.
- **Settings → Notes:** *Write out notes automatically* (on by default); *MIDI timing*: *As played* keeps the feel,
  *Quantised* snaps notes to the grid; *Include pitch bends* adds bends and slides to single-line parts like bass.
  The settings apply to every drag and export from the moment you change them.

### Scores in MuseScore Studio

Open the exported `.musicxml` file with *File → Open*. The score is in concert pitch, with your project's bar numbers,
tempo, time signature and key; bass and guitar use the octave clefs they are usually written in. Print it or save a
PDF with *File → Print* or *File → Export*.

### What written-out notes can and cannot do

Single-line parts (bass lines, lead and horn lines) come out closest to what you hear. Chordal parts (keys, guitar,
strings) are usable but may miss or add a chord tone; long sustained or pad sounds are the hardest. The audio take is
never changed by its notes. Drums, percussion and effects have no written-out notes: to turn a drum take into MIDI,
use your DAW's own audio-to-MIDI conversion (for example *Convert Drums to New MIDI Track* in Ableton Live, or Drum
Replacement in Logic Pro).

## Settings

The gear button opens Settings: the sound engine's folder and parts; *Device* (automatic, this computer's processor
or a graphics card), *Default quality* and *Memory budget*; Notes; Takes (*Hear the first take automatically*, *Embed
takes in this project*); Appearance (theme, *Reduce motion & effects*); Help (*Show tips and hints*, *Show the tour
again*); About (version, open-source licences, *Copy diagnostics* for support).

Problems and their fixes are in [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
