# Key estimation: evaluation

Evaluation of Sideman's key estimator (plan §8.11, task P4.6, ADR-048), produced with
`tools/analysis/evaluate_keys.py --engine build/dev-linux-release/sideman-engine --fixtures` on the owner's i7-8700.
Labelled real recordings (§10.3, T3a) are not yet available; their evaluation is added when they are.

## Synthetic signals (T1, `KeyEstimatorTests.cpp`)

| Signals | Result | Target |
| --- | --- | --- |
| I–IV–V–I and i–iv–V–i (raised seventh) in all 24 keys, harmonic tones, in tune | 24 of 24 | 24 of 24 |
| The same, 40 cents sharp | 24 of 24 | 24 of 24 |
| The same, 40 cents flat, with drums | 24 of 24 | 24 of 24 |
| The same with drums and noise at 6 dB SNR | 24 of 24 | 24 of 24 |
| Tuning offsets −40 to +40 cents | within 5 cents | — |
| 8 bars in C major, then 8 bars a semitone, a fifth or a third higher (with drums) | both keys exact, boundary on the bar, two segments | boundary within 1 bar, no third segment |
| Silence, white noise | no key | no key |
| MIDI notes only (silent audio), and audio with notes | F# minor, source `audio+notes` | — |
| 60 s of song, one core (optimised build) | under 250 ms | ≤ 250 ms |

## Profile set and bass weight on the fixture songs

Exact keys and MIREX weighted score (1 exact, 0.5 fifth, 0.3 relative, 0.2 parallel) on the 24 fixture songs:

| Profiles | Bass weight | Exact | MIREX |
| --- | --- | --- | --- |
| krumhansl-kessler | 0 | 14 of 24 | 0.688 |
| krumhansl-kessler | 0.5 | 14 of 24 | 0.675 |
| krumhansl-kessler | 1 | 13 of 24 | 0.654 |
| krumhansl-kessler | 2 | 12 of 24 | 0.612 |
| temperley | 0 | 15 of 24 | 0.742 |
| temperley | 0.5 | 15 of 24 | 0.708 |
| temperley | 1 | 15 of 24 | 0.708 |
| temperley | 2 | 13 of 24 | 0.646 |
| albrecht-shanahan | 0 | 14 of 24 | 0.713 |
| albrecht-shanahan | 0.5 | 15 of 24 | 0.721 |
| albrecht-shanahan | 1 | 16 of 24 | 0.750 |
| albrecht-shanahan | 2 | 13 of 24 | 0.646 |

Albrecht–Shanahan profiles with bass weight 1.0 are chosen.

## Why the fixture target is not met

Plan §8.11 sets ≥ 22 of 24 exact keys and a MIREX score ≥ 0.90 on the fixture songs. The fixture compositions
(`tools/fixtures/compose_fixtures.py`) label several songs by their first chord only: rock_01, indie_01, hiphop_02 and
others repeat i–bVI–bIII–bVII with every chord for one bar, which sounds the same notes with the same weight as the
relative major's vi–IV–I–V. Scoring the songs' own ground-truth MIDI notes (all pitched instruments, duration ×
velocity, no audio involved) with the same three profile sets gives 15, 14 and 15 exact keys of 24; the estimator,
listening to the audio, finds 16. The remaining errors are the relative major (ambient_02, hiphop_02, indie_01, rock_01,
metal_02), the relative minor (ambient_01), the parallel major (metal_01) and two songs whose notes favour another
diatonic key (electronic_01, funk_01). The confidence of the relative-key errors is high, as the notes support them, so
no threshold `τ` can hold back only the errors on this corpus. The owner decides how the target is applied (ADR-048).

## Fixture songs (Albrecht–Shanahan, bass weight 1.0, τ = 0.30)

| Song | Label | Estimate | Confidence | Reported | MIREX | Segments |
| --- | --- | --- | --- | --- | --- | --- |
| ambient_01 | D major | B minor | 1.00 | yes | 0.3 | 1 |
| ambient_02 | C minor | Eb major | 1.00 | yes | 0.3 | 1 |
| blues_01 | A major | A major | 1.00 | yes | 1.0 | 1 |
| blues_02 | E minor | E minor | 0.67 | yes | 1.0 | 1 |
| electronic_01 | A minor | G major | 0.64 | yes | 0.0 | 1 |
| electronic_02 | D minor | D minor | 1.00 | yes | 1.0 | 1 |
| folk_01 | G major | G major | 1.00 | yes | 1.0 | 1 |
| folk_02 | D major | D major | 1.00 | yes | 1.0 | 1 |
| funk_01 | E minor | E minor | 0.17 | no | 1.0 | 1 |
| funk_02 | Bb major | Bb major | 1.00 | yes | 1.0 | 1 |
| hiphop_01 | C minor | C minor | 1.00 | yes | 1.0 | 1 |
| hiphop_02 | F minor | Ab major | 1.00 | yes | 0.3 | 1 |
| indie_01 | F# minor | A major | 1.00 | yes | 0.3 | 1 |
| indie_02 | G major | G major | 1.00 | yes | 1.0 | 1 |
| jazz_01 | F major | F major | 0.00 | no | 1.0 | 2 (changes key) |
| jazz_02 | G major | G major | 0.00 | no | 1.0 | 1 |
| latin_01 | D minor | D minor | 1.00 | yes | 1.0 | 1 |
| latin_02 | G minor | G minor | 1.00 | yes | 1.0 | 1 |
| metal_01 | E minor | E major | 0.11 | no | 0.2 | 1 |
| metal_02 | D minor | F major | 0.00 | no | 0.3 | 1 |
| pop_01 | C major | C major | 0.96 | yes | 1.0 | 1 |
| pop_02 | A major | A major | 1.00 | yes | 1.0 | 1 |
| rock_01 | E minor | G major | 1.00 | yes | 0.3 | 1 |
| rock_02 | D major | D major | 1.00 | yes | 1.0 | 1 |

- Exact keys: 16 of 24
- MIREX weighted score: 0.750
- Reported at τ = 0.30: 19 of 24 (79%), exact among them: 13 (68%)
- Reported as changing key: 1
