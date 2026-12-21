#!/usr/bin/env python3
"""Compose Sideman's synthetic fixture songs as MIDI files with exact ground truth (plan §10.3, task P0.6).

For every song this writes, below the output folder:
  <id>/song.mid    Standard MIDI File type 1: a conductor track (tempo, time signature, key signature) and one
                   track per instrument, 960 ticks per quarter note
  <id>/truth.json  tempo, metre, key, start position, instruments and the exact notes of every instrument
render_fixtures.py turns the MIDI into a mix and one stem per instrument.

The output is deterministic on every machine and Python version: randomness comes only from
random.Random(<integer>).random(), whose sequence Python guarantees not to change.

Usage:
  compose_fixtures.py [--out DIR]      write the corpus (default: fixtures/songs in the repository)
  compose_fixtures.py --check DIR      compose into a temporary folder and compare with DIR byte for byte

Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import dataclasses
import filecmp
import hashlib
import json
import pathlib
import random
import re
import struct
import sys
import tempfile
from collections.abc import Callable, Sequence

PPQ = 960
TRUTH_FORMAT = 1
DEFAULT_OUT = pathlib.Path(__file__).resolve().parents[2] / "fixtures" / "songs"

# Sideman's instrument tracks with the pitch ranges of plan §8.10.4 (MIDI note numbers). Drums and percussion use the
# General MIDI percussion key map on channel 10.
PITCH_RANGES = {
    "bass": (23, 72),
    "guitar": (40, 88),
    "keyboard": (21, 108),
    "strings": (28, 103),
    "synth": (21, 108),
    "brass": (34, 84),
    "woodwinds": (46, 96),
}
UNPITCHED_TRACKS = ("drums", "percussion")
DRUM_CHANNEL = 9  # 0-based; MIDI channel 10

FAMILIES = (
    "pop",
    "rock",
    "indie_alt",
    "funk_soul_rnb",
    "hiphop_trap",
    "electronic",
    "ambient_cinematic",
    "jazz",
    "blues",
    "latin",
    "folk_acoustic",
    "metal",
)


# --- Randomness ---------------------------------------------------------------------------------------------------------


class Rng:
    """Deterministic choices built only on random.Random.random()."""

    def __init__(self, seed: str) -> None:
        self._random = random.Random(int.from_bytes(hashlib.sha256(seed.encode()).digest()[:8], "big"))

    def unit(self) -> float:
        return self._random.random()

    def below(self, count: int) -> int:
        return min(int(self.unit() * count), count - 1)

    def chance(self, probability: float) -> bool:
        return self.unit() < probability

    def velocity(self, base: int, spread: int = 6) -> int:
        return max(1, min(127, base + self.below(2 * spread + 1) - spread))


# --- Music theory -------------------------------------------------------------------------------------------------------

PITCH_CLASS = {"C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3, "E": 4, "F": 5, "F#": 6, "Gb": 6, "G": 7,
               "G#": 8, "Ab": 8, "A": 9, "A#": 10, "Bb": 10, "B": 11}
MAJOR_SHARPS = {"C": 0, "G": 1, "D": 2, "A": 3, "E": 4, "B": 5, "F#": 6, "C#": 7,
                "F": -1, "Bb": -2, "Eb": -3, "Ab": -4, "Db": -5, "Gb": -6}
MINOR_SHARPS = {"A": 0, "E": 1, "B": 2, "F#": 3, "C#": 4, "G#": 5, "D#": 6,
                "D": -1, "G": -2, "C": -3, "F": -4, "Bb": -5, "Eb": -6}
SCALES = {"major": (0, 2, 4, 5, 7, 9, 11), "minor": (0, 2, 3, 5, 7, 8, 10)}
CHORD_INTERVALS = {"maj": (0, 4, 7), "min": (0, 3, 7), "dom7": (0, 4, 7, 10), "maj7": (0, 4, 7, 11),
                   "min7": (0, 3, 7, 10), "power": (0, 7)}
ROMAN_OFFSETS = {"I": 0, "II": 2, "III": 4, "IV": 5, "V": 7, "VI": 9, "VII": 11}
ROMAN = re.compile(r"^(b|#)?(VII|VI|V|IV|III|II|I|vii|vi|v|iv|iii|ii|i)(maj7|7|5)?$")


@dataclasses.dataclass(frozen=True)
class Key:
    tonic: str
    mode: str  # "major" or "minor"

    @property
    def keyscale(self) -> str:
        return f"{self.tonic} {self.mode}"

    def pitch_classes(self) -> tuple[int, ...]:
        return tuple((PITCH_CLASS[self.tonic] + step) % 12 for step in SCALES[self.mode])

    def signature(self) -> tuple[int, int]:
        """MIDI key signature: (sharps, or negative flats; 0 = major, 1 = minor)."""
        table = MAJOR_SHARPS if self.mode == "major" else MINOR_SHARPS
        return table[self.tonic], 0 if self.mode == "major" else 1


@dataclasses.dataclass(frozen=True)
class Chord:
    root: int  # pitch class
    quality: str

    @property
    def pitch_classes(self) -> tuple[int, ...]:
        return tuple((self.root + interval) % 12 for interval in CHORD_INTERVALS[self.quality])


def parse_chord(numeral: str, key: Key) -> Chord:
    match = ROMAN.match(numeral)
    if match is None:
        raise ValueError(f"not a Roman numeral chord: {numeral}")
    accidental, degree, suffix = match.groups()
    offset = ROMAN_OFFSETS[degree.upper()] + {"b": -1, "#": 1, None: 0}[accidental]
    upper = degree.isupper()
    if suffix == "5":
        quality = "power"
    elif suffix == "maj7":
        quality = "maj7"
    elif suffix == "7":
        quality = "dom7" if upper else "min7"
    else:
        quality = "maj" if upper else "min"
    return Chord((PITCH_CLASS[key.tonic] + offset) % 12, quality)


def lowest_at_or_above(pitch_class: int, floor: int) -> int:
    return floor + (pitch_class - floor) % 12


def stack(chord: Chord, anchor: int, count: int, low: int, high: int) -> list[int]:
    """`count` chord tones stacked upwards from the chord tone nearest at or above `anchor`, kept inside [low, high]."""
    tones = chord.pitch_classes
    pitch = anchor
    while pitch % 12 not in tones:
        pitch += 1
    pitches = [pitch]
    while len(pitches) < count:
        pitch += 1
        while pitch % 12 not in tones:
            pitch += 1
        pitches.append(pitch)
    while pitches[-1] > high:
        pitches = [p - 12 for p in pitches]
    while pitches[0] < low:
        pitches = [p + 12 for p in pitches]
    return [p for p in pitches if low <= p <= high]


def root_position(chord: Chord, floor: int, count: int, low: int, high: int) -> list[int]:
    """Root in the lowest voice (at or above `floor`), then the other chord tones above it."""
    return stack(chord, lowest_at_or_above(chord.root, floor), count, low, high)


# --- Song description ---------------------------------------------------------------------------------------------------


@dataclasses.dataclass(frozen=True)
class Metre:
    numerator: int
    denominator: int

    @property
    def compound(self) -> bool:
        return self.denominator == 8 and self.numerator % 3 == 0

    @property
    def ticks_per_bar(self) -> int:
        return PPQ * 4 * self.numerator // self.denominator

    @property
    def eighths_per_bar(self) -> int:
        return self.ticks_per_bar // (PPQ // 2)

    def __str__(self) -> str:
        return f"{self.numerator}/{self.denominator}"


@dataclasses.dataclass(frozen=True)
class Part:
    track: str     # Sideman instrument track
    name: str      # instrument name written to the MIDI track
    program: int   # General MIDI program, 0-based (ignored for drums and percussion)
    style: str     # generator, see GENERATORS


@dataclasses.dataclass(frozen=True)
class SongSpec:
    id: str
    family: str
    title: str
    bpm: int
    metre: Metre
    key: Key
    bars: int
    progression: tuple[str, ...]  # one Roman numeral chord per bar, repeated as needed
    parts: tuple[Part, ...]
    swing: bool = False
    start_beat_offset: int = 0  # the audio starts this many beats (quarters) into bar 1


@dataclasses.dataclass(frozen=True)
class Note:
    start: int  # ticks from the start of bar 1
    length: int
    pitch: int
    velocity: int


class Context:
    """What generators need to know about a song."""

    def __init__(self, spec: SongSpec) -> None:
        self.spec = spec
        self.metre = spec.metre
        self.key = spec.key
        self.bars = spec.bars
        self.chords = [parse_chord(spec.progression[bar % len(spec.progression)], spec.key) for bar in range(spec.bars)]

    def bar_tick(self, bar: int) -> int:
        return bar * self.metre.ticks_per_bar

    def eighth(self, index: int) -> int:
        """Tick of the `index`-th eighth note of a bar; with swing, off-beat eighths fall on the third triplet."""
        if self.spec.swing and not self.metre.compound and index % 2 == 1:
            return (index // 2) * PPQ + 2 * PPQ // 3
        return index * PPQ // 2

    def sixteenth(self, index: int) -> int:
        """Tick of the `index`-th sixteenth note of a bar; with swing, sixteenths split the swung eighths evenly."""
        if not self.spec.swing:
            return index * PPQ // 4
        first = self.eighth(index // 2)
        if index % 2 == 0:
            return first
        return (first + self.eighth(index // 2 + 1)) // 2

    def scale_pitches(self, low: int, high: int) -> list[int]:
        classes = self.key.pitch_classes()
        return [p for p in range(low, high + 1) if p % 12 in classes]


Generator = Callable[[Context, Part, Rng], list[Note]]


# --- Drums and percussion -----------------------------------------------------------------------------------------------

KICK, RIM, SNARE, CLAP, CLOSED_HAT, PEDAL_HAT, OPEN_HAT = 36, 37, 38, 39, 42, 44, 46
LOW_FLOOR_TOM, LOW_TOM, MID_TOM, HIGH_TOM, CRASH, RIDE, RIDE_BELL, TAMBOURINE = 41, 45, 47, 50, 49, 51, 53, 54
COWBELL, HIGH_BONGO, LOW_BONGO, MUTE_CONGA, OPEN_CONGA, LOW_CONGA = 56, 60, 61, 62, 63, 64
CABASA, MARACAS, CLAVES, SHAKER = 69, 70, 75, 82
VELOCITY = {"X": 112, "x": 92, "o": 70, "g": 40}

# Patterns: one character per grid step of a bar (16 steps in 4/4, 12 in 3/4 and 6/8); X accent, x normal, o soft,
# g ghost, . rest.
DRUM_PATTERNS: dict[str, dict[int, str]] = {
    "pop": {KICK: "x.......x.x.....", SNARE: "....x.......x...", CLOSED_HAT: "x.x.x.x.x.x.x.x."},
    "rock": {KICK: "X.....x.X.x.....", SNARE: "....X.......X...", CLOSED_HAT: "x.x.x.x.x.x.x.x."},
    "indie": {KICK: "x..x....x.x.....", SNARE: "....x.......x..g", CLOSED_HAT: "xoxoxoxoxoxoxoxo"},
    "funk": {KICK: "x..x..x...x..x..", SNARE: "..g.X..g.g..X.g.", CLOSED_HAT: "xoxoxoxoxoxoxoxo"},
    "rnb": {KICK: "x......x..x.....", SNARE: "....x.......x...", CLOSED_HAT: "x.x.x.x.x.x.x.x.", RIM: "......g.......g."},
    "boombap": {KICK: "x.....x...x.....", SNARE: "....X.......X...", CLOSED_HAT: "x.x.x.x.x.x.x.x."},
    "trap": {KICK: "x.......x..x....", CLAP: "........X.......", CLOSED_HAT: "x.x.x.xox.x.x.xo"},
    "house": {KICK: "X...X...X...X...", CLAP: "....x.......x...", OPEN_HAT: "..x...x...x...x."},
    "techno": {KICK: "X...X...X...X...", CLOSED_HAT: "oxoxoxoxoxoxoxox", RIM: "......x.......x."},
    "jazz": {RIDE: "x...x.x.x...x.x.", PEDAL_HAT: "....x.......x...", KICK: "o...............", SNARE: "..........g....."},
    "shuffle": {KICK: "x.......x.......", SNARE: "....x.......x...", RIDE: "x.x.x.x.x.x.x.x."},
    "blues": {KICK: "x.....x.x.......", SNARE: "....x.......x...", CLOSED_HAT: "x.x.x.x.x.x.x.x."},
    "bossa": {KICK: "x..x..x.x..x..x.", RIM: "x..x..x...x..x..", CLOSED_HAT: "xoxoxoxoxoxoxoxo"},
    "metal": {KICK: "xxxxxxxxxxxxxxxx", SNARE: "....X.......X...", CRASH: "x...x...x...x..."},
    "halftime": {KICK: "X.....x.x.......", SNARE: "........X.......", CRASH: "x.......x......."},
}
DRUM_PATTERNS_TRIPLE: dict[str, dict[int, str]] = {
    "folk68": {KICK: "x...........", SNARE: "......x.....", CLOSED_HAT: "x.x.x.x.x.x."},
}
PERCUSSION_PATTERNS: dict[str, dict[int, str]] = {
    "salsa": {COWBELL: "x.x.x.x.x.x.x.x.", MUTE_CONGA: "..x...x...x...x.", OPEN_CONGA: ".......x.......x",
              LOW_CONGA: "......x.......x.", CLAVES: "x..x..x...x.x...", MARACAS: "oooooooooooooooo"},
    "cinematic": {LOW_FLOOR_TOM: "X.....X.....", KICK: "X...........", LOW_TOM: "......x...x.",
                  TAMBOURINE: "....o.......", CABASA: "o.o.o.o.o.o."},
}
FILL = (HIGH_TOM, MID_TOM, LOW_TOM, LOW_FLOOR_TOM)  # one per sixteenth of the last beat


def grid_tick(ctx: Context, step: int, steps: int) -> int:
    if steps == 16:
        return ctx.sixteenth(step)
    return step * ctx.metre.ticks_per_bar // steps


def pattern_notes(ctx: Context, rng: Rng, patterns: dict[int, str], fills: bool, crashes: bool) -> list[Note]:
    """Plays one-bar grid patterns; with `fills`, the last beat of every fourth bar becomes a tom fill (4/4 only)."""
    notes: list[Note] = []
    for bar in range(ctx.bars):
        fill = fills and bar % 4 == 3 and bar != ctx.bars - 1
        for drum, pattern in patterns.items():
            steps = len(pattern)
            for step, mark in enumerate(pattern):
                if mark == "." or (fill and step >= 12 and drum not in (KICK, CRASH)):
                    continue
                tick = ctx.bar_tick(bar) + grid_tick(ctx, step, steps)
                notes.append(Note(tick, PPQ // 8, drum, rng.velocity(VELOCITY[mark])))
        if fill:
            for index, tom in enumerate(FILL):
                notes.append(Note(ctx.bar_tick(bar) + ctx.sixteenth(12 + index), PPQ // 8, tom,
                                  rng.velocity(88 + index * 4)))
        if crashes and bar % 4 == 0 and bar > 0:
            notes.append(Note(ctx.bar_tick(bar), PPQ // 2, CRASH, rng.velocity(104)))
    return notes


def drums(ctx: Context, part: Part, rng: Rng) -> list[Note]:
    style = part.style.removeprefix("drums_")
    patterns = DRUM_PATTERNS_TRIPLE[style] if style in DRUM_PATTERNS_TRIPLE else DRUM_PATTERNS[style]
    return pattern_notes(ctx, rng, patterns, fills=style in ("pop", "rock", "indie", "funk", "metal", "blues"),
                         crashes=style in ("pop", "rock", "indie", "metal", "halftime"))


def percussion(ctx: Context, part: Part, rng: Rng) -> list[Note]:
    return pattern_notes(ctx, rng, PERCUSSION_PATTERNS[part.style.removeprefix("perc_")], fills=False, crashes=False)


# --- Bass ---------------------------------------------------------------------------------------------------------------


def bass_root(chord: Chord) -> int:
    return lowest_at_or_above(chord.root, 28)  # E1…D#2


def bass(ctx: Context, part: Part, rng: Rng) -> list[Note]:
    style = part.style.removeprefix("bass_")
    notes: list[Note] = []
    eighth = PPQ // 2
    for bar in range(ctx.bars):
        chord = ctx.chords[bar]
        root = bass_root(chord)
        fifth = root + 7
        octave = root + 12
        bar_start = ctx.bar_tick(bar)
        next_root = bass_root(ctx.chords[(bar + 1) % ctx.bars])

        def add(position: int, length: int, pitch: int, velocity: int = 92) -> None:
            notes.append(Note(bar_start + position, length, pitch, rng.velocity(velocity)))

        if style == "eighths":
            for index in range(8):
                add(ctx.eighth(index), eighth - 60, octave if index in (3, 7) and rng.chance(0.3) else root, 96)
        elif style == "pop":
            for position, length, pitch in ((0, 3 * eighth, root), (3 * eighth, eighth, root),
                                            (4 * eighth, 2 * eighth, fifth), (6 * eighth, 2 * eighth, root)):
                add(position, length - 40, pitch)
        elif style == "funk":
            for step, pitch, velocity in ((0, root, 108), (3, octave, 80), (6, root, 96), (7, fifth, 70),
                                          (10, root, 100), (12, octave, 84), (14, fifth, 90)):
                add(ctx.sixteenth(step), PPQ // 4 - 30, pitch, velocity)
        elif style == "walking":
            beats = ctx.metre.numerator
            tones = [root, root + (chord.pitch_classes[1] - chord.root) % 12, fifth,
                     root + (chord.pitch_classes[-1] - chord.root) % 12 if len(chord.pitch_classes) > 3 else octave]
            for beat in range(beats):
                pitch = tones[beat] if beat < beats - 1 else next_root + (1 if rng.chance(0.5) else -1)
                add(beat * PPQ, PPQ - 60, pitch, 88)
        elif style == "shuffle":
            sixth = root + 9
            for index, pitch in enumerate((root, root + 4, fifth, sixth, octave - 2, sixth, fifth, root + 4)):
                add(ctx.eighth(index), (ctx.eighth(index + 1) if index < 7 else 4 * PPQ) - ctx.eighth(index) - 40,
                    pitch, 94)
        elif style == "offbeat":
            for index in range(1, 8, 2):
                add(ctx.eighth(index), eighth - 80, root + 12, 100)
        elif style == "sub":
            add(0, 2 * PPQ - 40, root, 110)
            add(int(2.5 * PPQ), PPQ + PPQ // 2 - 40, root if rng.chance(0.6) else fifth - 12, 104)
        elif style == "techno":
            for step in range(16):
                if step % 4 != 0:
                    add(ctx.sixteenth(step), PPQ // 4 - 50, root + 12 if step % 4 == 2 else root, 90)
        elif style == "tumbao":
            add(int(1.5 * PPQ), 2 * PPQ - 40, fifth)
            add(3 * PPQ, PPQ - 40, root + 12)
        elif style == "bossa":
            add(0, int(1.5 * PPQ) - 40, root)
            add(int(1.5 * PPQ), PPQ // 2 - 40, fifth - 12 if fifth - 12 >= 28 else fifth)
            add(2 * PPQ, int(1.5 * PPQ) - 40, fifth)
            add(int(3.5 * PPQ), PPQ // 2 - 40, root)
        elif style == "metal":
            for step in range(16):
                add(ctx.sixteenth(step), PPQ // 4 - 40, root, 104 if step % 4 == 0 else 86)
        elif style == "waltz":
            add(0, PPQ - 40, root, 90)
            add(PPQ, PPQ - 40, fifth, 80)
            add(2 * PPQ, PPQ - 40, octave if rng.chance(0.5) else fifth, 80)
        elif style == "compound":
            add(0, int(1.5 * PPQ) - 40, root, 92)
            add(int(1.5 * PPQ), int(1.5 * PPQ) - 40, fifth, 84)
        elif style == "long":
            add(0, ctx.metre.ticks_per_bar - 60, root, 90)
        else:
            raise ValueError(f"unknown bass style {style}")
    return notes


# --- Chord instruments --------------------------------------------------------------------------------------------------


def chords_part(ctx: Context, part: Part, rng: Rng) -> list[Note]:
    """Keyboards, guitars, strings, synth pads and brass sections playing the harmony."""
    style = part.style.split("_", 1)[1]
    low, high = PITCH_RANGES[part.track]
    notes: list[Note] = []
    eighth = PPQ // 2
    bar_ticks = ctx.metre.ticks_per_bar
    for bar in range(ctx.bars):
        chord = ctx.chords[bar]
        start = ctx.bar_tick(bar)

        def hit(position: int, length: int, pitches: Sequence[int], velocity: int) -> None:
            for offset, pitch in enumerate(pitches):
                if low <= pitch <= high:
                    notes.append(Note(start + position + offset * strum, length, pitch, rng.velocity(velocity)))

        strum = 0
        if style == "pad":
            hit(0, bar_ticks - 30, stack(chord, 55, 4, low, high), 74)
        elif style == "lowpad":
            hit(0, bar_ticks - 30, stack(chord, 43, 4, low, high), 70)
        elif style == "comp":
            voicing = stack(chord, 57, 4, low, high)
            for beat in range(1, ctx.metre.numerator, 2):
                hit(beat * PPQ, PPQ - 80, voicing, 84)
        elif style == "arp":
            voicing = stack(chord, 55, 4, low, high)
            sequence = voicing + voicing[-2:0:-1]
            for index in range(ctx.metre.eighths_per_bar):
                hit(ctx.eighth(index), eighth - 40, [sequence[index % len(sequence)]], 78)
        elif style == "ballad":
            voicing = stack(chord, 60, 3, low, high)
            hit(0, bar_ticks - 30, [lowest_at_or_above(chord.root, 36)], 70)
            for index in range(0, ctx.metre.eighths_per_bar, 2):
                hit(ctx.eighth(index) + eighth, eighth * 2 - 40, [voicing[(index // 2) % len(voicing)]], 66)
        elif style == "jazzcomp":
            shell = [lowest_at_or_above(chord.pitch_classes[1], 52), lowest_at_or_above(chord.pitch_classes[-1], 56)]
            hit(0, PPQ - 120, shell, 74)
            hit(ctx.eighth(3), PPQ // 2, shell, 80)
            if rng.chance(0.5):
                hit(ctx.eighth(6), PPQ // 3, shell, 70)
        elif style == "waltzcomp":
            shell = stack(chord, 55, 3, low, high)
            hit(PPQ, PPQ - 100, shell, 72)
            hit(2 * PPQ, PPQ - 100, shell, 68)
        elif style == "organ":
            hit(0, bar_ticks - 30, stack(chord, 60, 4, low, high), 70)
        elif style == "clav":
            voicing = stack(chord, 60, 3, low, high)
            for step in (2, 5, 8, 10, 13):
                hit(ctx.sixteenth(step), PPQ // 4 - 40, voicing, 90)
        elif style == "montuno":
            voicing = stack(chord, 64, 3, low, high)
            for index in (0, 1, 3, 4, 6):
                hit(ctx.eighth(index), eighth - 60, voicing if index % 3 else voicing[:1] + [voicing[0] + 12], 88)
        elif style == "stabs":
            voicing = stack(chord, 57, 4, low, high)
            for index in (1, 3, 5, 7):
                hit(ctx.eighth(index), eighth - 120, voicing, 96)
        elif style == "boombap":
            voicing = stack(chord, 60, 4, low, high)
            hit(0, 2 * PPQ - 60, voicing, 80)
            hit(ctx.eighth(5), int(1.5 * PPQ) - 60, voicing[1:], 72)
        elif style == "strum":
            strum = 12
            voicing = root_position(chord, 40, 6, low, high)
            for index, velocity in ((0, 96), (2, 80), (3, 72), (5, 76), (6, 84), (7, 70)):
                hit(ctx.eighth(index), eighth * 2 - 60, voicing if index % 2 == 0 else voicing[::-1][:4], velocity)
        elif style == "power":
            voicing = [lowest_at_or_above(chord.root, 40), lowest_at_or_above(chord.root, 40) + 7,
                       lowest_at_or_above(chord.root, 40) + 12]
            for index in range(8):
                hit(ctx.eighth(index), eighth - 50, voicing, 104 if index % 2 == 0 else 90)
        elif style == "picked":
            voicing = root_position(chord, 45, 5, low, high)
            order = (0, 2, 1, 3, 4, 3, 1, 2)
            for index in range(ctx.metre.eighths_per_bar):
                hit(ctx.eighth(index), eighth * 2 - 40, [voicing[order[index % 8] % len(voicing)]], 80)
        elif style == "chops":
            voicing = stack(chord, 62, 3, low, high)
            for step in range(16):
                if step % 2 == 1 or step in (4, 12):
                    hit(ctx.sixteenth(step), PPQ // 8, voicing, 92 if step in (4, 12) else 64)
        elif style == "nylon":
            voicing = stack(chord, 52, 4, low, high)
            hit(0, PPQ // 2, [lowest_at_or_above(chord.root, 40)], 80)
            for index in (1, 3, 4, 6):
                hit(ctx.eighth(index), eighth - 40, voicing, 72)
        elif style == "riff":
            root = lowest_at_or_above(chord.root, 40)
            for index, offset in enumerate((0, 0, 7, 0, 9, 0, 7, 0)):
                hit(ctx.eighth(index), ctx.eighth(index + 1) - ctx.eighth(index) - 40 if index < 7 else eighth - 40,
                    [root + offset, root + offset + 7], 94)
        elif style == "chug":
            root = lowest_at_or_above(chord.root, 40)
            for step in range(16):
                accent = step in (0, 6, 12)
                hit(ctx.sixteenth(step), PPQ // 4 - 50, [root, root + 7, root + 12] if accent else [root], 110 if accent else 84)
        elif style == "compound":
            voicing = root_position(chord, 43, 5, low, high)
            for index, tone in enumerate((0, 2, 3, 4, 3, 2)):
                hit(index * eighth, eighth * 2 - 40, [voicing[tone % len(voicing)]], 78)
        elif style == "waltzstrum":
            strum = 10
            voicing = root_position(chord, 40, 6, low, high)
            hit(0, PPQ - 60, voicing[:2], 90)
            hit(PPQ, PPQ - 80, voicing[2:], 76)
            hit(2 * PPQ, PPQ - 80, voicing[2:], 72)
        elif style == "ostinato":
            root = lowest_at_or_above(chord.root, 43)
            for index in range(ctx.metre.eighths_per_bar):
                hit(index * eighth, eighth - 40, [root if index % 2 == 0 else root + 12], 84)
        elif style == "swell":
            hit(0, bar_ticks - 30, stack(chord, 50, 3, low, high), 82)
        elif style == "seq":
            root = lowest_at_or_above(chord.root, 57)
            for step in range(16):
                hit(ctx.sixteenth(step), PPQ // 4 - 60, [root + (0, 12, 7, 12)[step % 4]], 82)
        else:
            raise ValueError(f"unknown chord style {style}")
    return notes


# --- Melodies -----------------------------------------------------------------------------------------------------------

# Rhythms in eighth notes: (start, length) inside one bar.
RHYTHMS = {
    8: (((0, 2), (2, 1), (3, 1), (4, 3)), ((0, 1), (1, 1), (2, 2), (5, 1), (6, 2)), ((1, 1), (2, 1), (3, 2), (6, 2)),
        ((0, 3), (3, 1), (4, 2), (6, 1), (7, 1)), ((0, 4), (5, 3))),
    6: (((0, 2), (2, 1), (3, 3)), ((0, 1), (1, 1), (2, 1), (3, 2), (5, 1)), ((0, 3), (3, 3)), ((1, 2), (3, 2), (5, 1))),
}


def melody(ctx: Context, part: Part, rng: Rng) -> list[Note]:
    """A singable lead line: chord tones on strong eighths, stepwise motion, a breath every fourth bar."""
    low, high = PITCH_RANGES[part.track]
    register = {"woodwinds": (60, 86), "brass": (58, 79), "strings": (62, 88), "synth": (60, 84), "keyboard": (64, 86)}
    low, high = max(low, register[part.track][0]), min(high, register[part.track][1])
    scale = ctx.scale_pitches(low, high)
    previous = scale[len(scale) // 2]
    notes: list[Note] = []
    rhythms = RHYTHMS[ctx.metre.eighths_per_bar]
    for bar in range(ctx.bars):
        chord = ctx.chords[bar]
        rhythm = rhythms[rng.below(len(rhythms))]
        if bar % 4 == 3:
            rhythm = rhythm[: max(1, len(rhythm) // 2)]
        for start, length in rhythm:
            strong = start % 2 == 0
            nearby = [p for p in scale if abs(p - previous) <= 4]
            chord_tones = [p for p in nearby if p % 12 in chord.pitch_classes]
            candidates = chord_tones if strong and chord_tones else nearby
            candidates = [p for p in candidates if p != previous] or candidates
            pitch = candidates[rng.below(len(candidates))]
            begin = ctx.eighth(start)
            end = ctx.eighth(start + length) if start + length < ctx.metre.eighths_per_bar else ctx.metre.ticks_per_bar
            notes.append(Note(ctx.bar_tick(bar) + begin, end - begin - 40, pitch, rng.velocity(88)))
            previous = pitch
    return notes


def sparse_melody(ctx: Context, part: Part, rng: Rng) -> list[Note]:
    """A few long notes per bar (ambient piano or bells)."""
    low, high = 62, 88
    scale = ctx.scale_pitches(low, high)
    notes: list[Note] = []
    for bar in range(ctx.bars):
        chord = ctx.chords[bar]
        tones = [p for p in scale if p % 12 in chord.pitch_classes]
        for index, start in enumerate((0, 3, 5) if bar % 2 == 0 else (1, 4)):
            begin = ctx.eighth(start)
            pitch = tones[rng.below(len(tones))]
            notes.append(Note(ctx.bar_tick(bar) + begin, 3 * PPQ // 2 - 60, pitch, rng.velocity(64 + index * 4)))
    return notes


def generate(ctx: Context, part: Part, rng: Rng) -> list[Note]:
    family = part.style.split("_", 1)[0]
    generators: dict[str, Generator] = {"drums": drums, "perc": percussion, "bass": bass, "chords": chords_part,
                                        "melody": melody, "sparse": sparse_melody}
    return generators[family](ctx, part, rng)


# --- The corpus ---------------------------------------------------------------------------------------------------------

D = Part("drums", "Drums", 0, "")
FOUR = Metre(4, 4)
THREE = Metre(3, 4)
SIX = Metre(6, 8)


def drums_part(style: str) -> Part:
    return dataclasses.replace(D, style=f"drums_{style}")


SONGS: tuple[SongSpec, ...] = (
    SongSpec("pop_01", "pop", "Bright Corners", 116, FOUR, Key("C", "major"), 8, ("I", "V", "vi", "IV"), (
        drums_part("pop"), Part("bass", "Finger bass", 33, "bass_pop"),
        Part("keyboard", "Piano", 0, "chords_arp"), Part("guitar", "Steel-string guitar", 25, "chords_strum"))),
    SongSpec("pop_02", "pop", "Late Letters", 92, FOUR, Key("A", "major"), 6, ("I", "vi", "IV", "V"), (
        Part("keyboard", "Piano", 0, "chords_ballad"), Part("strings", "String ensemble", 48, "chords_pad"),
        Part("bass", "Finger bass", 33, "bass_long")), start_beat_offset=2),
    SongSpec("rock_01", "rock", "Gravel Road", 136, FOUR, Key("E", "minor"), 8, ("i", "bVI", "bIII", "bVII"), (
        drums_part("rock"), Part("bass", "Pick bass", 34, "bass_eighths"),
        Part("guitar", "Overdriven guitar", 29, "chords_power"), Part("keyboard", "Drawbar organ", 16, "chords_organ"))),
    SongSpec("rock_02", "rock", "Open Window", 104, FOUR, Key("D", "major"), 8, ("I", "IV", "I", "V"), (
        drums_part("rock"), Part("bass", "Finger bass", 33, "bass_pop"),
        Part("guitar", "Clean guitar", 27, "chords_picked"))),
    SongSpec("indie_01", "indie_alt", "Paper Satellites", 124, FOUR, Key("F#", "minor"), 8,
             ("i", "bVI", "bIII", "bVII"), (
        drums_part("indie"), Part("bass", "Pick bass", 34, "bass_eighths"),
        Part("guitar", "Clean guitar", 27, "chords_picked"), Part("synth", "Warm pad", 89, "chords_pad"))),
    SongSpec("indie_02", "indie_alt", "Porch Light", 84, FOUR, Key("G", "major"), 6, ("I", "iii", "IV", "I"), (
        Part("guitar", "Clean guitar", 27, "chords_strum"), Part("bass", "Finger bass", 33, "bass_pop"))),
    SongSpec("funk_01", "funk_soul_rnb", "Pocket Change", 100, FOUR, Key("E", "minor"), 6, ("i7", "IV7"), (
        drums_part("funk"), Part("bass", "Slap bass", 36, "bass_funk"),
        Part("guitar", "Clean guitar", 27, "chords_chops"), Part("keyboard", "Clavinet", 7, "chords_clav"),
        Part("brass", "Brass section", 61, "chords_stabs"))),
    SongSpec("funk_02", "funk_soul_rnb", "Velvet Hour", 76, FOUR, Key("Bb", "major"), 4,
             ("Imaj7", "vi7", "ii7", "V7"), (
        drums_part("rnb"), Part("bass", "Finger bass", 33, "bass_pop"),
        Part("keyboard", "Electric piano", 4, "chords_comp"), Part("strings", "Slow strings", 49, "chords_pad"))),
    SongSpec("hiphop_01", "hiphop_trap", "Corner Store", 90, FOUR, Key("C", "minor"), 6, ("i", "bVI", "iv", "v"), (
        drums_part("boombap"), Part("bass", "Finger bass", 33, "bass_sub"),
        Part("keyboard", "Piano", 0, "chords_boombap"))),
    SongSpec("hiphop_02", "hiphop_trap", "Night Shift", 140, FOUR, Key("F", "minor"), 8,
             ("i", "bVI", "bIII", "bVII"), (
        drums_part("trap"), Part("bass", "Synth bass", 38, "bass_sub"),
        Part("synth", "Saw lead", 81, "melody"))),
    SongSpec("electronic_01", "electronic", "Glass Floor", 124, FOUR, Key("A", "minor"), 8,
             ("i7", "bVII", "bVImaj7", "bVII"), (
        drums_part("house"), Part("bass", "Synth bass", 38, "bass_offbeat"),
        Part("keyboard", "Piano", 0, "chords_stabs"), Part("synth", "Warm pad", 89, "chords_pad"))),
    SongSpec("electronic_02", "electronic", "Signal Path", 130, FOUR, Key("D", "minor"), 8,
             ("i", "i", "bVI", "bVII"), (
        drums_part("techno"), Part("bass", "Synth bass", 38, "bass_techno"),
        Part("synth", "Polysynth", 90, "chords_seq"))),
    SongSpec("ambient_01", "ambient_cinematic", "Low Tide", 70, FOUR, Key("D", "major"), 4,
             ("Imaj7", "IVmaj7", "vi7", "IVmaj7"), (
        Part("keyboard", "Piano", 0, "sparse"), Part("strings", "Slow strings", 49, "chords_pad"),
        Part("synth", "Warm pad", 89, "chords_lowpad"))),
    SongSpec("ambient_02", "ambient_cinematic", "Long March", 90, THREE, Key("C", "minor"), 8,
             ("i", "bVI", "bIII", "bVII"), (
        Part("strings", "String ensemble", 48, "chords_ostinato"), Part("brass", "Brass section", 61, "chords_swell"),
        Part("percussion", "Orchestral percussion", 0, "perc_cinematic"))),
    SongSpec("jazz_01", "jazz", "Twelve Lights", 160, FOUR, Key("F", "major"), 12,
             ("I7", "IV7", "I7", "I7", "IV7", "IV7", "I7", "VI7", "ii7", "V7", "I7", "V7"), (
        drums_part("jazz"), Part("bass", "Acoustic bass", 32, "bass_walking"),
        Part("keyboard", "Piano", 0, "chords_jazzcomp"), Part("woodwinds", "Tenor sax", 66, "melody")), swing=True),
    SongSpec("jazz_02", "jazz", "Waltz for Two", 132, THREE, Key("G", "major"), 12, ("ii7", "V7", "Imaj7", "vi7"), (
        Part("keyboard", "Piano", 0, "chords_waltzcomp"), Part("bass", "Acoustic bass", 32, "bass_waltz"))),
    SongSpec("blues_01", "blues", "Dry County", 144, FOUR, Key("A", "major"), 12,
             ("I7", "IV7", "I7", "I7", "IV7", "IV7", "I7", "I7", "V7", "IV7", "I7", "V7"), (
        drums_part("shuffle"), Part("bass", "Finger bass", 33, "bass_shuffle"),
        Part("guitar", "Overdriven guitar", 29, "chords_riff"), Part("keyboard", "Drawbar organ", 16, "chords_organ")),
        swing=True),
    SongSpec("blues_02", "blues", "Slow Burn", 96, FOUR, Key("E", "minor"), 6, ("i7", "iv7", "i7", "V7"), (
        drums_part("blues"), Part("bass", "Finger bass", 33, "bass_pop"),
        Part("guitar", "Clean guitar", 27, "chords_comp"))),
    SongSpec("latin_01", "latin", "Coastline", 132, FOUR, Key("D", "minor"), 8, ("i7", "iv7", "bVImaj7", "V7"), (
        drums_part("bossa"), Part("bass", "Acoustic bass", 32, "bass_bossa"),
        Part("guitar", "Nylon guitar", 24, "chords_nylon"), Part("woodwinds", "Flute", 73, "melody"))),
    SongSpec("latin_02", "latin", "Fiesta Brava", 180, FOUR, Key("G", "minor"), 12, ("i", "iv", "V7", "i"), (
        Part("percussion", "Latin percussion", 0, "perc_salsa"), Part("bass", "Finger bass", 33, "bass_tumbao"),
        Part("keyboard", "Piano", 0, "chords_montuno"), Part("brass", "Trumpet", 56, "melody"))),
    SongSpec("folk_01", "folk_acoustic", "Hollow Pines", 96, SIX, Key("G", "major"), 8, ("I", "IV", "I", "V"), (
        Part("guitar", "Steel-string guitar", 25, "chords_compound"), Part("woodwinds", "Clarinet", 71, "melody"),
        Part("bass", "Acoustic bass", 32, "bass_compound"))),
    SongSpec("folk_02", "folk_acoustic", "River Waltz", 108, THREE, Key("D", "major"), 8,
             ("I", "IV", "V", "I", "I", "vi", "IV", "V"), (
        Part("guitar", "Steel-string guitar", 25, "chords_waltzstrum"), Part("strings", "Violin", 40, "melody"))),
    SongSpec("metal_01", "metal", "Iron Lung", 160, FOUR, Key("E", "minor"), 10, ("i5", "bII5", "i5", "bVI5", "bVII5"), (
        drums_part("metal"), Part("bass", "Pick bass", 34, "bass_metal"),
        Part("guitar", "Distortion guitar", 30, "chords_chug"))),
    SongSpec("metal_02", "metal", "Weight of Stone", 100, FOUR, Key("D", "minor"), 6, ("i5", "bVI5", "bIII5", "bVII5"), (
        drums_part("halftime"), Part("bass", "Pick bass", 34, "bass_long"),
        Part("guitar", "Distortion guitar", 30, "chords_power"), Part("strings", "String ensemble", 48, "chords_pad"))),
)


# --- Writing ------------------------------------------------------------------------------------------------------------


def clean(notes: list[Note], total: int) -> list[Note]:
    """Sorts notes, drops notes outside the song, trims notes at the end and stops same-pitch notes overlapping."""
    kept = sorted((n for n in notes if 0 <= n.start < total and n.length > 0), key=lambda n: (n.start, n.pitch))
    result: list[Note] = []
    last_by_pitch: dict[int, int] = {}
    for note in kept:
        length = min(note.length, total - note.start)
        previous = last_by_pitch.get(note.pitch)
        if previous is not None:
            earlier = result[previous]
            if earlier.start + earlier.length > note.start:
                trimmed = note.start - earlier.start - 1
                if trimmed <= 0:
                    continue
                result[previous] = dataclasses.replace(earlier, length=trimmed)
        last_by_pitch[note.pitch] = len(result)
        result.append(dataclasses.replace(note, length=length))
    return result


def variable_length(value: int) -> bytes:
    data = [value & 0x7F]
    value >>= 7
    while value:
        data.insert(0, (value & 0x7F) | 0x80)
        value >>= 7
    return bytes(data)


def track_chunk(events: list[tuple[int, int, bytes]]) -> bytes:
    """events: (tick, order, message); order sorts events at the same tick (note-offs before note-ons)."""
    data = bytearray()
    now = 0
    for tick, _, message in sorted(events, key=lambda e: (e[0], e[1])):
        data += variable_length(tick - now) + message
        now = tick
    data += variable_length(0) + b"\xff\x2f\x00"
    return b"MTrk" + struct.pack(">I", len(data)) + bytes(data)


def meta(kind: int, payload: bytes) -> bytes:
    return bytes((0xFF, kind)) + variable_length(len(payload)) + payload


def tempo_us(bpm: int) -> int:
    return round(60_000_000 / bpm)


def midi_file(spec: SongSpec, parts: list[tuple[Part, int, list[Note]]], total: int) -> bytes:
    sharps, minor = spec.key.signature()
    denominator_power = spec.metre.denominator.bit_length() - 1
    clocks = 36 if spec.metre.compound else 24
    conductor = [
        (0, 0, meta(0x03, spec.title.encode())),
        (0, 1, meta(0x51, tempo_us(spec.bpm).to_bytes(3, "big"))),
        (0, 2, meta(0x58, bytes((spec.metre.numerator, denominator_power, clocks, 8)))),
        (0, 3, meta(0x59, struct.pack(">bB", sharps, minor))),
    ]
    chunks = [track_chunk(conductor)]
    for part, channel, notes in parts:
        events: list[tuple[int, int, bytes]] = [(0, 0, meta(0x03, part.name.encode()))]
        if channel != DRUM_CHANNEL:
            events.append((0, 1, bytes((0xC0 | channel, part.program))))
        for note in notes:
            events.append((note.start, 3, bytes((0x90 | channel, note.pitch, note.velocity))))
            events.append((note.start + note.length, 2, bytes((0x80 | channel, note.pitch, 0))))
        events.append((total, 4, meta(0x01, b"end")))
        chunks.append(track_chunk(events))
    header = b"MThd" + struct.pack(">IHHH", 6, 1, len(chunks), PPQ)
    return header + b"".join(chunks)


def seconds(ticks: int, bpm: int) -> float:
    return round(ticks * tempo_us(bpm) / 1_000_000 / PPQ, 6)


def compose(spec: SongSpec) -> tuple[bytes, dict]:
    ctx = Context(spec)
    offset = spec.start_beat_offset * PPQ
    total = spec.bars * spec.metre.ticks_per_bar - offset
    channels = iter(c for c in range(16) if c != DRUM_CHANNEL)
    composed: list[tuple[Part, int, list[Note]]] = []
    for part in spec.parts:
        rng = Rng(f"{spec.id}/{part.track}")
        notes = [n for n in generate(ctx, part, rng) if n.start >= offset]
        notes = clean([dataclasses.replace(n, start=n.start - offset) for n in notes], total)
        channel = DRUM_CHANNEL if part.track in UNPITCHED_TRACKS else next(channels)
        composed.append((part, channel, notes))

    truth = {
        "format": TRUTH_FORMAT,
        "id": spec.id,
        "family": spec.family,
        "title": spec.title,
        "bpm": spec.bpm,
        "tempo_us_per_quarter": tempo_us(spec.bpm),
        "time_signature": str(spec.metre),
        "keyscale": spec.key.keyscale,
        "swing": spec.swing,
        "start_bar": 1,
        "start_beat_offset": float(spec.start_beat_offset),
        "bars": spec.bars,
        "duration_s": seconds(total, spec.bpm),
        "chords": [spec.progression[bar % len(spec.progression)] for bar in range(spec.bars)],
        "instruments": [
            {
                "track": part.track,
                "name": part.name,
                "program": None if part.track in UNPITCHED_TRACKS else part.program,
                "channel": channel + 1,
                "notes": [
                    {"pitch": n.pitch, "onset": seconds(n.start, spec.bpm),
                     "offset": seconds(n.start + n.length, spec.bpm), "velocity": n.velocity}
                    for n in notes
                ],
            }
            for part, channel, notes in composed
        ],
    }
    return midi_file(spec, composed, total), truth


NOTE_OBJECT = re.compile(r'\{\n\s+"pitch": (\d+),\n\s+"onset": ([\d.]+),\n\s+"offset": ([\d.]+),\n\s+"velocity": (\d+)\n\s+\}')


def truth_text(truth: dict) -> str:
    """Indented JSON with one note per line."""
    text = json.dumps(truth, indent=1)
    return NOTE_OBJECT.sub(r'{"pitch": \1, "onset": \2, "offset": \3, "velocity": \4}', text) + "\n"


def write_corpus(out: pathlib.Path) -> None:
    for spec in SONGS:
        midi, truth = compose(spec)
        folder = out / spec.id
        folder.mkdir(parents=True, exist_ok=True)
        (folder / "song.mid").write_bytes(midi)
        (folder / "truth.json").write_text(truth_text(truth), encoding="utf-8", newline="\n")


def check_corpus(committed: pathlib.Path) -> int:
    with tempfile.TemporaryDirectory(prefix="sideman-fixtures-") as temporary:
        fresh = pathlib.Path(temporary)
        write_corpus(fresh)
        problems = []
        for spec in SONGS:
            for name in ("song.mid", "truth.json"):
                ours, theirs = fresh / spec.id / name, committed / spec.id / name
                if not theirs.exists():
                    problems.append(f"{spec.id}/{name}: missing")
                elif not filecmp.cmp(ours, theirs, shallow=False):
                    problems.append(f"{spec.id}/{name}: differs from a fresh composition")
    for problem in problems:
        print(f"FAIL {problem}")
    print(f"compose_fixtures: {len(SONGS)} songs, {len(problems)} problem(s)")
    return 1 if problems else 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--out", type=pathlib.Path, default=DEFAULT_OUT, help="output folder")
    group.add_argument("--check", type=pathlib.Path, help="compare a fresh composition with this folder")
    args = parser.parse_args(argv)
    if args.check is not None:
        return check_corpus(args.check)
    write_corpus(args.out)
    print(f"compose_fixtures: wrote {len(SONGS)} songs to {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
