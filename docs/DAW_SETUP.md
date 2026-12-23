# Setting up Sideman in your DAW

Sideman goes on a track of its own as an audio effect. It plays its takes on that track and listens to your song
through its **Song input**, a sidechain. You only need the Song input for *Listen while playing*; dropping a bounce
onto the window works in every DAW without any routing, and in REAPER *Grab from project* reads your tracks directly.

## Which format to use

| DAW | Format | Notes |
| --- | --- | --- |
| REAPER 7 (Windows, macOS, Linux) | VST3 or CLAP | *Grab from project*, *Place on track* and *Place notes on new track* work in both. |
| Bitwig Studio | CLAP or VST3 | |
| Ableton Live | VST3 (AU on macOS) | |
| Cubase | VST3 | |
| Studio One | VST3 | |
| FL Studio | VST3 | |
| Logic Pro | AU | |

Put Sideman on an empty audio track (in Logic Pro, an audio or software instrument track used for Sideman only), so its
takes play on a track of their own.

## Sending your song to the Song input

The idea is the same everywhere: route the tracks Sideman should hear (usually a bus or group with your mix, without
Sideman's own track) to Sideman's sidechain. If Sideman says "Nothing is reaching Sideman's Song input yet" while you
play, the routing below is missing or the source is silent.

### REAPER

1. Make a folder or bus track that carries your mix (or pick the tracks to send).
2. On that track, open the routing window (the ROUTE button) and add a send to Sideman's track.
3. Set the send's destination to channels **3/4**; REAPER then gives Sideman's track four channels.

Easier still: use *Grab from project*, which reads the tracks without playing them and needs no routing.

### Logic Pro

1. Insert Sideman (Audio Units → bass1st → Sideman) on its track.
2. In the plugin window's header, open the **Side Chain** menu and choose the track or bus with your song.

### Ableton Live

1. Put Sideman on an audio track.
2. Open the device's **Sidechain** section (the triangle in the device title bar), switch it on and choose the track
   or group with your song under *Audio From*.

### Bitwig Studio

1. Add Sideman to a track.
2. In the device header, click the **sidechain** selector and choose the track or group with your song.

### Cubase

1. Insert Sideman on an audio track and switch on **Side-Chain** in the plugin window's header.
2. On the track or group with your song, add a send and choose Sideman's side-chain input as its destination.

### Studio One

1. Insert Sideman on a channel; the plugin window shows a **Sidechain** button.
2. On the channel or bus with your song, add a send and choose Sideman's sidechain input as its destination.

### FL Studio

1. Put Sideman on a mixer track of its own.
2. Select the mixer track with your song, right-click the arrow below Sideman's mixer track and choose **Sidechain to
   this track**.
3. In Sideman's wrapper settings (the cog in the plugin window, *Processing*), set the sidechain input to that mixer
   track.

## Placing takes and notes

- **Audio:** drag a take card onto any track. In REAPER, *Place on track* puts it on Sideman's track at the right
  position.
- **Notes:** drag the ♪ chip onto a MIDI or instrument track. In REAPER, *Place notes on new track* adds a MIDI track
  below Sideman's. Scores are exported from the take menu (*Export score (MusicXML)…*) because most DAWs don't accept
  score files dropped on them.
- **Tempo and key:** Sideman takes the tempo and time signature from your project at the song's start, and keeps takes
  locked to the project position when it plays them.
