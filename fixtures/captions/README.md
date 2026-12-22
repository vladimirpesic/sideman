# What the model hears in the fixture songs

One file per fixture song: the caption, tempo, key and time signature that acestep.cpp's `ace-understand` reports for
the song's `mix.wav` (plan §10.3, task P1.3). The clickable prototype (`design/prototype/`) shows them as "what Sideman
heard"; later the engine's `audio.analyze` job (P3.3) is compared with them.

## Format

```json
{
  "format": 1,
  "song": "pop_01",
  "heard": { "caption": "…", "bpm": 115, "keyscale": "A minor", "timesignature": "2", "duration": 16.0, "vocal_language": "hi" },
  "truth": { "bpm": 116, "keyscale": "C major", "time_signature": "4/4", "duration_s": 16.551712 },
  "recorded_with": { "tool": "ace-understand", "acestep_cpp": "dea01b4", "models": ["…"], "device": "CPU", "seed": 42, "seconds": 26.1 }
}
```

`heard` is the tool's output unchanged (`timesignature` is the numerator only; keys use `#` or the symbols ♯ and ♭);
`truth` repeats the song's known values from `truth.json`.

## Recording

```sh
cmake --preset dev-linux-release -DSIDEMAN_BUILD_ACESTEP_TOOLS=ON && cmake --build --preset dev-linux-release
python3 tools/models/fetch_models.py --set ace-core --set ace-lm-0.6B --set ace-dit-base-Q8_0
python3 tools/fixtures/record_captions.py --understand build/dev-linux-release/ace-understand
```

The files here were recorded on 2026-12-22 with acestep.cpp `dea01b4`, the Core set, the 0.6B Arranger and the Q8_0
Performer, on the processor, seed 42 (about 26 s per song). A second run of `pop_01` with the same seed and models
gave the same result.

## Accuracy on these songs

The fixture songs are rendered with a General MIDI SoundFont, and the model often hears them as something else:

| Measure | Songs (of 24) |
| --- | --- |
| Tempo within 3 % of the truth | 10, and 3 more at half or double the tempo |
| Key exactly right | 3, and 2 more as the relative major or minor |
| Time signature numerator right | 11 (4/4 is often heard as 2) |
| Caption mentions "video game", "chiptune" or "8-bit" | 10 |
| Caption mentions vocals in an instrumental song | 3 |

Sideman takes the tempo and time signature from the DAW, not from listening, so only the key and the style words come
from here; the key chip lets the user correct the key (UX_SPEC §6.5). How well listening works on real recordings, and
with the 1.7B Arranger of the graphics-card tiers, is measured when the engine's analysis is built (P3.3).
