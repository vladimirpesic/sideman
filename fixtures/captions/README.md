# What the model hears in the fixture songs

The caption, tempo, key and time signature that acestep.cpp's `ace-understand` reports for each fixture song's
`mix.wav` (plan §10.3, task P1.3), with each Arranger set Sideman uses (plan §8.7):

| Folder | Arranger | Used by |
| --- | --- | --- |
| `ace-lm-0.6B/` | 0.6B | the processor tiers and graphics cards with less than 12 GB |
| `ace-lm-1.7B/` | 1.7B | graphics cards with at least 12 GB |

The clickable prototype (`design/prototype/`) shows them as "what Sideman heard" (the 1.7B captions on its
graphics-card computer); later the engine's `audio.analyze` job (P3.3) is compared with them.

## Format

```json
{
  "format": 1,
  "song": "pop_01",
  "heard": { "caption": "…", "bpm": 120, "keyscale": "A minor", "timesignature": "4", "duration": 14.0, "vocal_language": "unknown" },
  "truth": { "bpm": 116, "keyscale": "C major", "time_signature": "4/4", "duration_s": 16.551712 },
  "recorded_with": {
    "tool": "ace-understand", "acestep_cpp": "dea01b4", "arranger": "ace-lm-1.7B", "performer": "ace-dit-base-Q8_0",
    "models": ["…"], "device": "CPU", "seed": 42, "seconds": 33.4
  }
}
```

`heard` is the tool's output unchanged (`timesignature` is the numerator only; keys use `#` or the symbols ♯ and ♭);
`truth` repeats the song's known values from `truth.json`; `models` lists the files the tool was given.

## Recording

```sh
cmake --preset dev-linux-release -DSIDEMAN_BUILD_ACESTEP_TOOLS=ON && cmake --build --preset dev-linux-release
python3 tools/models/fetch_models.py --set ace-core --set ace-lm-0.6B --set ace-lm-1.7B --set ace-dit-base-Q8_0
python3 tools/fixtures/record_captions.py --understand build/dev-linux-release/ace-understand --arranger ace-lm-0.6B
python3 tools/fixtures/record_captions.py --understand build/dev-linux-release/ace-understand --arranger ace-lm-1.7B
```

The files here were recorded on 2026-12-22 with acestep.cpp `dea01b4`, the Core set and the Q8_0 Performer, on the
processor (12 threads), seed 42: about 26 s per song with the 0.6B Arranger and 36 s with the 1.7B (one song took
129 s). The 0.6B set was recorded twice and both runs gave the same result for every song.

## Accuracy on these songs

The fixture songs are rendered with a General MIDI SoundFont, and both Arrangers often hear them as something else:

| Measure (songs of 24) | 0.6B | 1.7B |
| --- | --- | --- |
| Tempo within 3 % of the truth | 10 (3 more at half or double) | 9 (2 more at half or double) |
| Key exactly right | 3 (2 more as the relative key) | 4 (2 more as the relative key) |
| Time signature numerator right | 11 (4/4 often heard as 2) | 14 |
| Caption calls it video-game, chiptune or 8-bit music | 10 | 9 |
| Caption hears a voice in an instrumental song | 3 | 1 |

The larger Arranger is not clearly better on these songs. Sideman takes the tempo and time signature from the DAW, not
from listening, so only the key and the style words come from here; the key chip lets the user correct the key
(UX_SPEC §6.5). How well listening works on real recordings is measured when the engine's analysis is built (P3.3).
