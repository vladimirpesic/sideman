# Troubleshooting

When something goes wrong, Sideman says what happened and what to do in the window itself. This page collects the
common cases. For support, use Settings → About → *Copy diagnostics* and paste the result into your message.

## Installing

- **macOS refuses to open the installer:** the package is not notarised. Open System Settings → Privacy & Security
  and choose *Open Anyway*.
- **macOS: the DAW says a Sideman plugin is damaged:** remove the download quarantine from it in Terminal, for example
  `sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Sideman.vst3` (likewise for the `.component` and
  the `.clap`), then restart the DAW.
- **Windows SmartScreen stops the installer:** choose *More info*, then *Run anyway*.
- **The DAW doesn't list Sideman:** let the DAW rescan its plugins (VST3, AU or CLAP, see [DAW_SETUP.md](DAW_SETUP.md)).
  On Linux, `./install.sh` puts the plugins in `~/.vst3` and `~/.clap`; `--system` in `/usr/lib/vst3` and
  `/usr/lib/clap`.

## The sound engine

- **"Sound engine stopped":** click *Restart engine* in the header. If it stops again, *Copy diagnostics* and send
  them to support.
- **The download stops:** Sideman continues where it stopped when you resume; check your internet connection first.
  A damaged file is removed and downloaded again.
- **Not enough disk space:** the message says how much is free and how much is needed. Free up space on that disk,
  or keep the sound engine files on another disk (below), then try again.
- **Keeping the sound engine files elsewhere:** set the environment variable `SIDEMAN_MODELS_DIR` to a folder before
  starting your DAW; Sideman downloads its files there and uses them from there. Settings → Sound engine shows the
  folder in use.

## Generating

- **Generating is slow:** on a computer without a supported graphics card, takes are written on the processor, which
  takes minutes. Use *Draft* to try ideas, fewer takes per click, and shorter songs or time selections; render the idea
  you like in *Best* with *Refine this take*. Settings → Device shows where the sound engine runs.
- **A graphics card isn't used:** update its driver from the card maker's website, restart the DAW and check Settings →
  Device. Integrated graphics are marked "integrated, slower" and are only used when you choose them.
- **"This computer has too little memory for songs over 60 seconds":** capture a section of up to 60 seconds; the
  rest of the song can get its own takes the same way.

## Listening

- **"Nothing is reaching Sideman's Song input yet":** the sidechain isn't routed or the source is silent; follow your
  DAW's steps in [DAW_SETUP.md](DAW_SETUP.md). Dropping a bounce onto the window works without any routing.
- **"Sideman heard only silence":** the same cause; send your mix or a bus to Sideman's sidechain, then listen again.
- **The key is wrong or shows "Key ?":** click the key chip on the song card and choose the right key; your choice
  always wins.

## Takes and notes

- **"Audio missing" on a take:** its file was moved or deleted, for example when a project is opened on another
  computer. Turn on *Embed takes in this project* (Settings → Takes) before moving a project.
- **A take's notes failed:** choose *Write out notes again* in its menu; the audio take is fine either way.
- **Takes are silent:** the takes play only while your DAW plays. If the Takes region shows *Takes muted*, take
  playback is off (or automated off in your DAW); click the badge to turn it on.
