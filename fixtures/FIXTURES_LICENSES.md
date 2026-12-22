# Fixture licences

## Composed songs (`songs/`)

The 24 songs in `songs/` (MIDI, ground truth and audio) are original work of the Sideman project, composed by
`tools/fixtures/compose_fixtures.py` and rendered by `tools/fixtures/render_fixtures.py`. They are covered by the
repository's proprietary licence ([LICENSE](../LICENSE)).

The audio was rendered with the FluidR3_GM SoundFont (Debian/Ubuntu package `fluid-soundfont-gm` 3.1) by FluidSynth;
the renderer version and the SoundFont's SHA-256 are recorded in `songs/render_info.json`. FluidSynth (LGPL-2.1) is used
as a tool only and is not part of the repository. The SoundFont's licence:

> Copyright © 2000-2002, 2008 Frank Wen
> Copyright © 2008 Toby Smithe
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
> documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
> rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
> persons to whom the Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions of
> the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
> WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
> COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
> OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Recorded captions (`captions/`)

What acestep.cpp's `ace-understand` reports for each composed song (`tools/fixtures/record_captions.py`, see
[captions/README.md](captions/README.md)): output of the model sets listed in `engine/models/manifest.json` (MIT
repository licence) about the project's own songs, kept under the repository's licence like the songs.

## Corpus layout

| File | Content |
| --- | --- |
| `songs/<id>/song.mid` | Standard MIDI File type 1, 960 ticks per quarter: conductor track (tempo, time signature, key signature) and one track per instrument |
| `songs/<id>/truth.json` | Ground truth: family, tempo (`bpm` in quarter notes per minute, also for 6/8), time signature, key, swing, start position, bars, chords per bar, and the notes of every instrument (`pitch`, `onset` and `offset` in seconds from the start of the audio, `velocity`) |
| `songs/<id>/mix.wav` | 48 kHz, 16-bit, stereo; exactly `duration_s` long; peak −1 dBFS |
| `songs/<id>/stems/<track>.wav` | 48 kHz, 16-bit, mono, one per instrument track; the mid signal of the mix equals their sum up to rounding |
| `songs/render_info.json` | Renderer, SoundFont SHA-256, settings and gain per song |
| `captions/<arranger>/<id>.json` | What `ace-understand` heard in the song with that Arranger set, with the song's known values and how it was recorded |

Regenerate with `python3 tools/fixtures/compose_fixtures.py && python3 tools/fixtures/render_fixtures.py`; check with
`python3 tools/fixtures/verify_fixtures.py` (also run by `ctest -L unit`).
