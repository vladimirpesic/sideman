#!/usr/bin/env python3
"""Render the composed fixture songs to audio with FluidSynth and the FluidR3_GM SoundFont (plan §10.3, task P0.6).

For every song folder written by compose_fixtures.py (song.mid, truth.json) this writes:
  mix.wav            48 kHz, 16-bit, stereo: the sum of all instruments
  stems/<track>.wav  48 kHz, 16-bit, mono: one instrument each, the mid signal (L+R)/2 of its stereo render
Each instrument is rendered on its own, so the stems contain nothing else. All files of a song are exactly
duration_s long and scaled by one common gain that puts the mix peak at -1 dBFS; the mid signal of the mix therefore
equals the sum of the stems up to rounding. Reverb and chorus are off, so note onsets stay sharp.

The renderer's versions and settings are written to render_info.json in the songs folder.

Usage: render_fixtures.py [--songs DIR] [--soundfont FILE] [--fluidsynth EXE] [--only ID ...]
Standard library only (plan F-14); needs the fluidsynth program (plan §1.1: fluidsynth, fluid-soundfont-gm).
"""

from __future__ import annotations

import argparse
import array
import hashlib
import json
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

SAMPLE_RATE = 48000
FLUIDSYNTH_GAIN = 0.5
MIX_PEAK_DBFS = -1.0
FULL_SCALE = 32767
DEFAULT_SONGS = pathlib.Path(__file__).resolve().parents[2] / "fixtures" / "songs"
DEFAULT_SOUNDFONT = pathlib.Path("/usr/share/sounds/sf2/FluidR3_GM.sf2")


class RenderError(Exception):
    """A song could not be rendered."""


def split_tracks(midi: bytes) -> tuple[bytes, list[bytes]]:
    """Returns (conductor track chunk, instrument track chunks) of a type 1 Standard MIDI File."""
    if midi[:4] != b"MThd":
        raise RenderError("not a Standard MIDI File")
    header_length = struct.unpack(">I", midi[4:8])[0]
    position = 8 + header_length
    chunks = []
    while position < len(midi):
        kind, length = midi[position:position + 4], struct.unpack(">I", midi[position + 4:position + 8])[0]
        if kind == b"MTrk":
            chunks.append(midi[position:position + 8 + length])
        position += 8 + length
    if len(chunks) < 2:
        raise RenderError("the MIDI file has no instrument tracks")
    return chunks[0], chunks[1:]


def single_instrument_midi(division: bytes, conductor: bytes, track: bytes) -> bytes:
    return b"MThd" + struct.pack(">IHH", 6, 1, 2) + division + conductor + track


def read_float_wav(path: pathlib.Path) -> tuple[int, int, array.array]:
    """(sample rate, channels, interleaved samples) of a 32-bit float WAV file."""
    data = path.read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise RenderError(f"{path.name}: not a WAV file")
    position, fmt, samples = 12, None, None
    while position + 8 <= len(data):
        kind, size = data[position:position + 4], struct.unpack("<I", data[position + 4:position + 8])[0]
        body = data[position + 8:position + 8 + size]
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
        elif kind == b"data":
            samples = array.array("f")
            samples.frombytes(body[: len(body) // 4 * 4])
            if sys.byteorder == "big":
                samples.byteswap()
        position += 8 + size + (size & 1)
    if fmt is None or samples is None or fmt[0] != 3 or fmt[5] != 32:
        raise RenderError(f"{path.name}: expected 32-bit float samples")
    return fmt[2], fmt[1], samples


def render_instrument(fluidsynth: str, soundfont: pathlib.Path, midi: pathlib.Path, output: pathlib.Path) -> None:
    command = [fluidsynth, "-q", "-n", "-i", "-r", str(SAMPLE_RATE), "-T", "wav", "-O", "float", "-R", "0", "-C", "0",
               "-g", str(FLUIDSYNTH_GAIN), "-F", str(output), str(soundfont), str(midi)]
    completed = subprocess.run(command, capture_output=True, text=True, check=False)
    if completed.returncode != 0 or not output.exists():
        raise RenderError(f"fluidsynth failed for {midi.name}: {completed.stderr.strip()}")


def write_wav(path: pathlib.Path, channels: int, samples: array.array) -> None:
    if sys.byteorder == "big":
        samples = array.array("h", samples)
        samples.byteswap()
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as stream:
        stream.setnchannels(channels)
        stream.setsampwidth(2)
        stream.setframerate(SAMPLE_RATE)
        stream.writeframes(samples.tobytes())


def to_pcm16(values, gain: float) -> array.array:
    scale = gain * FULL_SCALE
    return array.array("h", (max(-FULL_SCALE, min(FULL_SCALE, round(v * scale))) for v in values))


def render_song(folder: pathlib.Path, fluidsynth: str, soundfont: pathlib.Path) -> dict:
    truth = json.loads((folder / "truth.json").read_text(encoding="utf-8"))
    midi = (folder / "song.mid").read_bytes()
    conductor, tracks = split_tracks(midi)
    instruments = truth["instruments"]
    if len(tracks) != len(instruments):
        raise RenderError(f"{folder.name}: {len(tracks)} MIDI tracks for {len(instruments)} instruments")
    frames = round(truth["duration_s"] * SAMPLE_RATE)

    stereo_renders: list[tuple[array.array, array.array]] = []
    with tempfile.TemporaryDirectory(prefix="sideman-render-") as temporary:
        work = pathlib.Path(temporary)
        for index, track in enumerate(tracks):
            midi_path = work / f"{index}.mid"
            wav_path = work / f"{index}.wav"
            midi_path.write_bytes(single_instrument_midi(midi[12:14], conductor, track))
            render_instrument(fluidsynth, soundfont, midi_path, wav_path)
            rate, channels, samples = read_float_wav(wav_path)
            if rate != SAMPLE_RATE or channels != 2:
                raise RenderError(f"{folder.name}: fluidsynth wrote {rate} Hz, {channels} channels")
            left = samples[0::2][:frames]
            right = samples[1::2][:frames]
            padding = array.array("f", bytes(4 * (frames - len(left))))
            stereo_renders.append((left + padding, right + padding))

    mix_left = [sum(values) for values in zip(*(left for left, _ in stereo_renders))]
    mix_right = [sum(values) for values in zip(*(right for _, right in stereo_renders))]
    peak = max(max(map(abs, mix_left)), max(map(abs, mix_right)))
    if peak == 0.0:
        raise RenderError(f"{folder.name}: the mix is silent")
    gain = 10 ** (MIX_PEAK_DBFS / 20) / peak

    interleaved = [value for pair in zip(mix_left, mix_right) for value in pair]
    write_wav(folder / "mix.wav", 2, to_pcm16(interleaved, gain))
    stems = folder / "stems"
    if stems.exists():
        shutil.rmtree(stems)
    for instrument, (left, right) in zip(instruments, stereo_renders):
        mid = ((l + r) / 2 for l, r in zip(left, right))
        write_wav(stems / f"{instrument['track']}.wav", 1, to_pcm16(mid, gain))
    return {"song": folder.name, "frames": frames, "gain": round(gain, 6)}


def fluidsynth_version(fluidsynth: str) -> str:
    completed = subprocess.run([fluidsynth, "--version"], capture_output=True, text=True, check=False)
    first = completed.stdout.strip().splitlines()
    return first[0] if first else "unknown"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--songs", type=pathlib.Path, default=DEFAULT_SONGS, help="songs folder")
    parser.add_argument("--soundfont", type=pathlib.Path, default=DEFAULT_SOUNDFONT, help="FluidR3_GM SoundFont")
    parser.add_argument("--fluidsynth", default=shutil.which("fluidsynth"), help="fluidsynth executable")
    parser.add_argument("--only", nargs="+", default=None, help="render only these song IDs")
    args = parser.parse_args(argv)

    if not args.fluidsynth:
        print("render_fixtures: fluidsynth not found (sudo apt install -y fluidsynth)", file=sys.stderr)
        return 2
    if not args.soundfont.is_file():
        print(f"render_fixtures: {args.soundfont} not found (sudo apt install -y fluid-soundfont-gm)", file=sys.stderr)
        return 2
    folders = sorted(p.parent for p in args.songs.glob("*/truth.json"))
    if args.only:
        folders = [f for f in folders if f.name in set(args.only)]
    if not folders:
        print(f"render_fixtures: no songs in {args.songs}", file=sys.stderr)
        return 2

    results = []
    try:
        for folder in folders:
            results.append(render_song(folder, args.fluidsynth, args.soundfont))
            print(f"rendered {folder.name}")
    except RenderError as error:
        print(f"render_fixtures: {error}", file=sys.stderr)
        return 1

    if not args.only:
        info = {
            "renderer": fluidsynth_version(args.fluidsynth),
            "soundfont": args.soundfont.name,
            "soundfont_sha256": hashlib.sha256(args.soundfont.read_bytes()).hexdigest(),
            "sample_rate": SAMPLE_RATE,
            "settings": {"reverb": False, "chorus": False, "fluidsynth_gain": FLUIDSYNTH_GAIN,
                         "mix_peak_dbfs": MIX_PEAK_DBFS},
            "songs": results,
        }
        info_text = json.dumps(info, indent=1) + "\n"
        (args.songs / "render_info.json").write_text(info_text, encoding="utf-8", newline="\n")
    print(f"render_fixtures: rendered {len(results)} song(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
