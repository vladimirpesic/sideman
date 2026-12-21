#!/usr/bin/env python3
"""Verify the committed fixture corpus (plan §10.3, task P0.6; test tier T1).

Checks, for the songs folder written by compose_fixtures.py and render_fixtures.py:
  corpus       two songs per genre family; every pitched instrument track at least once; a swing-feel jazz piece,
               a 6/8 piece, a piece starting mid-bar and at least one two-instrument song
  truth.json   every field and every note (ranges of plan §8.10.4, order, timing inside the song)
  song.mid     an independent parse matches truth.json note for note
  audio        mix.wav (48 kHz, 16-bit, stereo) and stems/<track>.wav (48 kHz, 16-bit, mono) are exactly duration_s
               long; the mix peaks at -1 dBFS; no stem is silent; the mid signal of the mix equals the sum of the
               stems up to rounding; every stem starts sounding at its first note onset (-5 ms … +50 ms)

Usage: verify_fixtures.py [SONGS_DIR]
Exit status: 0 when everything passes, 1 otherwise. Standard library only (plan F-14).
"""

from __future__ import annotations

import array
import json
import math
import pathlib
import re
import struct
import sys
import wave

SAMPLE_RATE = 48000
PPQ = 960
DEFAULT_SONGS = pathlib.Path(__file__).resolve().parents[2] / "fixtures" / "songs"
FAMILIES = ("pop", "rock", "indie_alt", "funk_soul_rnb", "hiphop_trap", "electronic", "ambient_cinematic", "jazz",
            "blues", "latin", "folk_acoustic", "metal")
PITCH_RANGES = {"bass": (23, 72), "guitar": (40, 88), "keyboard": (21, 108), "strings": (28, 103),
                "synth": (21, 108), "brass": (34, 84), "woodwinds": (46, 96)}
UNPITCHED = {"drums": (27, 87), "percussion": (27, 87)}  # General MIDI percussion key map
KEYSCALE = re.compile(r"^[A-G](#|b)? (major|minor)$")
METRE = re.compile(r"^(\d+)/(\d+)$")
MIN_DURATION_S = 10.0  # shortest song the engine generates over (plan §6.7)
MIX_PEAK_DBFS = -1.0
SILENCE_THRESHOLD = 30  # about -60 dBFS in 16-bit samples
ONSET_EARLY_S, ONSET_LATE_S = 0.005, 0.050
STEM_MIN_PEAK_DBFS = -40.0


class Report:
    def __init__(self) -> None:
        self.failures: list[str] = []

    def check(self, condition: bool, message: str) -> bool:
        if not condition:
            self.failures.append(message)
        return condition


# --- MIDI ---------------------------------------------------------------------------------------------------------------


def read_variable_length(data: bytes, position: int) -> tuple[int, int]:
    value = 0
    while True:
        byte = data[position]
        position += 1
        value = (value << 7) | (byte & 0x7F)
        if byte < 0x80:
            return value, position


def parse_midi(data: bytes) -> tuple[int, int, list[list[tuple[int, int, int, int]]]]:
    """(format, division, per track: list of (start tick, end tick, pitch, velocity) notes)."""
    if data[:4] != b"MThd":
        raise ValueError("not a Standard MIDI File")
    length = struct.unpack(">I", data[4:8])[0]
    midi_format, track_count, division = struct.unpack(">HHH", data[8:14])
    position = 8 + length
    tracks = []
    while position < len(data) and len(tracks) < track_count:
        kind, size = data[position:position + 4], struct.unpack(">I", data[position + 4:position + 8])[0]
        chunk = data[position + 8:position + 8 + size]
        position += 8 + size
        if kind != b"MTrk":
            continue
        notes, sounding, tick, cursor, status = [], {}, 0, 0, 0
        while cursor < len(chunk):
            delta, cursor = read_variable_length(chunk, cursor)
            tick += delta
            if chunk[cursor] & 0x80:
                status = chunk[cursor]
                cursor += 1
            if status == 0xFF:
                cursor += 1
                meta_length, cursor = read_variable_length(chunk, cursor)
                cursor += meta_length
            elif status in (0xF0, 0xF7):
                sysex_length, cursor = read_variable_length(chunk, cursor)
                cursor += sysex_length
            else:
                kind_nibble = status & 0xF0
                data_bytes = 1 if kind_nibble in (0xC0, 0xD0) else 2
                values = chunk[cursor:cursor + data_bytes]
                cursor += data_bytes
                if kind_nibble == 0x90 and values[1] > 0:
                    sounding[values[0]] = (tick, values[1])
                elif kind_nibble == 0x80 or (kind_nibble == 0x90 and values[1] == 0):
                    if values[0] in sounding:
                        start, velocity = sounding.pop(values[0])
                        notes.append((start, tick, values[0], velocity))
        tracks.append(sorted(notes))
    return midi_format, division, tracks


# --- Audio --------------------------------------------------------------------------------------------------------------


def read_pcm16(path: pathlib.Path) -> tuple[int, int, int, array.array]:
    """(sample rate, channels, sample width in bytes, interleaved samples)."""
    with wave.open(str(path), "rb") as stream:
        rate, channels, width = stream.getframerate(), stream.getnchannels(), stream.getsampwidth()
        frames = stream.readframes(stream.getnframes())
    samples = array.array("h")
    if width == 2:
        samples.frombytes(frames)
        if sys.byteorder == "big":
            samples.byteswap()
    return rate, channels, width, samples


def dbfs(peak: int) -> float:
    return 20 * math.log10(peak / 32767) if peak > 0 else -math.inf


# --- Checks -------------------------------------------------------------------------------------------------------------


def check_truth(truth: dict, name: str, report: Report) -> bool:
    ok = report.check(truth.get("format") == 1, f"{name}: truth format must be 1")
    ok &= report.check(truth.get("family") in FAMILIES, f"{name}: unknown family {truth.get('family')}")
    ok &= report.check(isinstance(truth.get("bpm"), int) and 30 <= truth["bpm"] <= 300, f"{name}: bpm out of 30–300")
    ok &= report.check(truth.get("tempo_us_per_quarter") == round(60_000_000 / truth.get("bpm", 1)),
                       f"{name}: tempo_us_per_quarter does not match bpm")
    metre = METRE.match(str(truth.get("time_signature")))
    ok &= report.check(metre is not None, f"{name}: bad time_signature")
    ok &= report.check(bool(KEYSCALE.match(str(truth.get("keyscale")))), f"{name}: bad keyscale {truth.get('keyscale')}")
    ok &= report.check(isinstance(truth.get("swing"), bool), f"{name}: swing must be true or false")
    ok &= report.check(truth.get("start_bar") == 1, f"{name}: start_bar must be 1")
    duration = truth.get("duration_s")
    ok &= report.check(isinstance(duration, float) and duration >= MIN_DURATION_S,
                       f"{name}: duration_s must be at least {MIN_DURATION_S} s")
    if not ok:
        return False
    if metre:
        quarters_per_bar = int(metre.group(1)) * 4 / int(metre.group(2))
        ok &= report.check(0 <= truth.get("start_beat_offset", -1) < quarters_per_bar,
                           f"{name}: start_beat_offset outside the first bar")
        expected = (truth.get("bars", 0) * quarters_per_bar - truth.get("start_beat_offset", 0)) * \
            truth["tempo_us_per_quarter"] / 1_000_000
        ok &= report.check(abs(expected - duration) < 1e-5, f"{name}: duration_s does not match bars, metre and tempo")
        ok &= report.check(len(truth.get("chords", [])) == truth.get("bars"), f"{name}: one chord per bar expected")

    instruments = truth.get("instruments", [])
    tracks = [i.get("track") for i in instruments]
    ok &= report.check(len(tracks) == len(set(tracks)) and len(tracks) >= 2, f"{name}: instruments must be distinct, >= 2")
    for instrument in instruments:
        track = instrument.get("track")
        label = f"{name}/{track}"
        bounds = PITCH_RANGES.get(track) or UNPITCHED.get(track)
        if not report.check(bounds is not None, f"{label}: unknown track"):
            ok = False
            continue
        unpitched = track in UNPITCHED
        ok &= report.check(instrument.get("channel") == 10 if unpitched else 1 <= instrument.get("channel", 0) <= 16,
                           f"{label}: wrong channel")
        ok &= report.check(instrument.get("program") is None if unpitched else 0 <= instrument.get("program", -1) <= 127,
                           f"{label}: wrong program")
        notes = instrument.get("notes", [])
        ok &= report.check(len(notes) > 0, f"{label}: no notes")
        previous_onset = -1.0
        for note in notes:
            valid = (bounds[0] <= note["pitch"] <= bounds[1] and 1 <= note["velocity"] <= 127
                     and 0.0 <= note["onset"] < note["offset"] <= duration + 1e-9 and note["onset"] >= previous_onset)
            if not report.check(valid, f"{label}: invalid note {note}"):
                ok = False
                break
            previous_onset = note["onset"]
    return ok


def check_midi(folder: pathlib.Path, truth: dict, report: Report) -> None:
    name = folder.name
    try:
        midi_format, division, tracks = parse_midi((folder / "song.mid").read_bytes())
    except (OSError, ValueError, IndexError) as error:
        report.check(False, f"{name}: song.mid unreadable ({error})")
        return
    report.check(midi_format == 1 and division == PPQ, f"{name}: song.mid must be type 1 with {PPQ} ticks per quarter")
    instruments = truth["instruments"]
    if not report.check(len(tracks) == len(instruments) + 1, f"{name}: song.mid track count"):
        return
    tempo = truth["tempo_us_per_quarter"]

    def seconds(ticks: int) -> float:
        return round(ticks * tempo / 1_000_000 / PPQ, 6)  # the composer's conversion

    for instrument, notes in zip(instruments, tracks[1:]):
        expected = sorted((n["onset"], n["offset"], n["pitch"], n["velocity"]) for n in instrument["notes"])
        actual = sorted((seconds(s), seconds(e), p, v) for s, e, p, v in notes)
        report.check(actual == expected, f"{name}/{instrument['track']}: song.mid notes differ from truth.json")


def check_audio(folder: pathlib.Path, truth: dict, report: Report) -> None:
    name = folder.name
    frames = round(truth["duration_s"] * SAMPLE_RATE)
    rate, channels, width, mix = read_pcm16(folder / "mix.wav")
    if not report.check((rate, channels, width) == (SAMPLE_RATE, 2, 2) and len(mix) == 2 * frames,
                        f"{name}: mix.wav must be 48 kHz 16-bit stereo, {frames} frames"):
        return
    peak = max(map(abs, mix))
    report.check(MIX_PEAK_DBFS - 0.1 <= dbfs(peak) <= MIX_PEAK_DBFS + 0.01, f"{name}: mix peak {dbfs(peak):.2f} dBFS")

    stems_folder = folder / "stems"
    expected_files = {f"{i['track']}.wav" for i in truth["instruments"]}
    present = {p.name for p in stems_folder.glob("*.wav")}
    report.check(present == expected_files, f"{name}: stems {sorted(present)} expected {sorted(expected_files)}")

    stems = []
    for instrument in truth["instruments"]:
        label = f"{name}/{instrument['track']}"
        path = stems_folder / f"{instrument['track']}.wav"
        if not report.check(path.exists(), f"{label}: stem missing"):
            return
        rate, channels, width, samples = read_pcm16(path)
        if not report.check((rate, channels, width) == (SAMPLE_RATE, 1, 2) and len(samples) == frames,
                            f"{label}: stem must be 48 kHz 16-bit mono, {frames} frames"):
            return
        report.check(dbfs(max(map(abs, samples))) >= STEM_MIN_PEAK_DBFS, f"{label}: stem is silent")
        first_sound = next((i for i, v in enumerate(samples) if abs(v) >= SILENCE_THRESHOLD), None)
        first_onset = instrument["notes"][0]["onset"]
        if report.check(first_sound is not None, f"{label}: stem never sounds"):
            delay = first_sound / SAMPLE_RATE - first_onset
            report.check(-ONSET_EARLY_S <= delay <= ONSET_LATE_S,
                         f"{label}: sound starts {delay * 1000:+.1f} ms from the first note onset")
        stems.append(samples)

    tolerance = len(stems) + 1  # each 16-bit file is rounded once
    worst = max(abs((mix[2 * i] + mix[2 * i + 1]) / 2 - sum(values)) for i, values in enumerate(zip(*stems)))
    report.check(worst <= tolerance, f"{name}: mix mid differs from the sum of the stems by {worst:.1f} LSB")


def check_corpus(songs: list[dict], report: Report) -> None:
    families = [s["family"] for s in songs]
    for family in FAMILIES:
        report.check(families.count(family) == 2, f"corpus: {families.count(family)} songs in family {family}")
    tracks = {i["track"] for s in songs for i in s["instruments"]}
    for track in PITCH_RANGES:
        report.check(track in tracks, f"corpus: no {track} line")
    report.check(any(s["swing"] and s["family"] == "jazz" for s in songs), "corpus: no swing-feel jazz piece")
    report.check(any(s["time_signature"] == "6/8" for s in songs), "corpus: no 6/8 piece")
    report.check(any(s["start_beat_offset"] > 0 for s in songs), "corpus: no piece starting mid-bar")
    report.check(any(len(s["instruments"]) == 2 for s in songs), "corpus: no two-instrument song")
    report.check(len(songs) >= 24, f"corpus: {len(songs)} songs, at least 24 expected")


def main(argv: list[str]) -> int:
    folder = pathlib.Path(argv[0]) if argv else DEFAULT_SONGS
    report = Report()
    songs = []
    for truth_file in sorted(folder.glob("*/truth.json")):
        song_folder = truth_file.parent
        try:
            truth = json.loads(truth_file.read_text(encoding="utf-8"))
        except (OSError, ValueError) as error:
            report.check(False, f"{song_folder.name}: truth.json unreadable ({error})")
            continue
        report.check(truth.get("id") == song_folder.name, f"{song_folder.name}: id does not match the folder")
        if check_truth(truth, song_folder.name, report):
            songs.append(truth)
            check_midi(song_folder, truth, report)
            check_audio(song_folder, truth, report)
    check_corpus(songs, report)
    info = folder / "render_info.json"
    report.check(info.exists(), "render_info.json missing")

    for failure in report.failures:
        print(f"FAIL {failure}")
    print(f"verify_fixtures: {len(songs)} songs, {len(report.failures)} problem(s)")
    return 1 if report.failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
