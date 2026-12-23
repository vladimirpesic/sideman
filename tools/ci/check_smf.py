#!/usr/bin/env python3
"""Checks the Standard MIDI Files Sideman writes (plan §8.10.2; task P8.5).

    check_smf.py [FOLDER ...]

Checks every *.mid file in the folders (default: <build>/test-output/notation of every build folder): an MThd chunk of
length 6 declaring type 1 with as many MTrk chunks as tracks and 960 ticks per quarter note; every track parsed event
by event (variable-length deltas, running status, meta and system-exclusive events) ending with exactly one
end-of-track; every note-on matched by a note-off on its channel and pitch; a conductor track (the first) with a tempo
and no channel events. Exit status 0 when every file passes, 1 otherwise, 2 when no file was found. Standard library
only (plan F-14).
"""

from __future__ import annotations

import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
TICKS_PER_QUARTER = 960
CHANNEL_MESSAGE_LENGTHS = {0x8: 2, 0x9: 2, 0xA: 2, 0xB: 2, 0xC: 1, 0xD: 1, 0xE: 2}


class SmfError(Exception):
    """A structural problem in a file."""


def read_variable(data: bytes, at: int) -> tuple[int, int]:
    value = 0
    for _ in range(4):
        if at >= len(data):
            raise SmfError("a variable-length number runs past the track")
        byte = data[at]
        at += 1
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            return value, at
    raise SmfError("a variable-length number is longer than four bytes")


def parse_track(data: bytes, number: int) -> dict:
    """The track's events: channel messages, metas by type, and whether its notes pair up."""
    at = 0
    status = 0
    ended = False
    channel_messages = 0
    metas: dict[int, int] = {}
    sounding: dict[tuple[int, int], int] = {}
    while at < len(data):
        if ended:
            raise SmfError(f"track {number}: events after the end of track")
        _, at = read_variable(data, at)
        if at >= len(data):
            raise SmfError(f"track {number}: a delta without an event")
        byte = data[at]
        if byte == 0xFF:
            if at + 1 >= len(data):
                raise SmfError(f"track {number}: a cut meta event")
            kind = data[at + 1]
            length, at = read_variable(data, at + 2)
            at += length
            metas[kind] = metas.get(kind, 0) + 1
            if kind == 0x2F:
                ended = True
            status = 0
            continue
        if byte in (0xF0, 0xF7):
            length, at = read_variable(data, at + 1)
            at += length
            status = 0
            continue
        if byte & 0x80:
            status = byte
            at += 1
        elif status == 0:
            raise SmfError(f"track {number}: running status without a status byte")
        kind = status >> 4
        if kind not in CHANNEL_MESSAGE_LENGTHS:
            raise SmfError(f"track {number}: unknown status {status:#x}")
        values = data[at:at + CHANNEL_MESSAGE_LENGTHS[kind]]
        if len(values) != CHANNEL_MESSAGE_LENGTHS[kind] or any(value & 0x80 for value in values):
            raise SmfError(f"track {number}: a cut or malformed channel message")
        at += CHANNEL_MESSAGE_LENGTHS[kind]
        channel_messages += 1
        channel = status & 0x0F
        if kind == 0x9 and values[1] > 0:
            sounding[(channel, values[0])] = sounding.get((channel, values[0]), 0) + 1
        elif kind == 0x8 or (kind == 0x9 and values[1] == 0):
            if sounding.get((channel, values[0]), 0) == 0:
                raise SmfError(f"track {number}: a note-off for {values[0]} that was not sounding")
            sounding[(channel, values[0])] -= 1
    if not ended:
        raise SmfError(f"track {number}: no end-of-track")
    if any(count for count in sounding.values()):
        raise SmfError(f"track {number}: notes never switched off")
    return {"channel_messages": channel_messages, "metas": metas}


def check_file(path: pathlib.Path) -> list[str]:
    data = path.read_bytes()
    try:
        if data[:4] != b"MThd" or struct.unpack(">I", data[4:8])[0] != 6:
            raise SmfError("no MThd chunk of length 6")
        kind, tracks, division = struct.unpack(">HHH", data[8:14])
        if kind != 1:
            raise SmfError(f"type {kind}, not 1")
        if division != TICKS_PER_QUARTER:
            raise SmfError(f"{division} ticks per quarter note, not {TICKS_PER_QUARTER}")
        at = 14
        parsed = []
        while at < len(data):
            if data[at:at + 4] != b"MTrk":
                raise SmfError(f"a chunk that is not MTrk at byte {at}")
            length = struct.unpack(">I", data[at + 4:at + 8])[0]
            body = data[at + 8:at + 8 + length]
            if len(body) != length:
                raise SmfError("a track runs past the file")
            parsed.append(parse_track(body, len(parsed)))
            at += 8 + length
        if len(parsed) != tracks:
            raise SmfError(f"{len(parsed)} tracks, the header says {tracks}")
        if parsed[0]["channel_messages"] or 0x51 not in parsed[0]["metas"]:
            raise SmfError("the conductor track needs a tempo and no channel events")
    except (SmfError, struct.error) as error:
        return [str(error)]
    return []


def default_folders() -> list[pathlib.Path]:
    return sorted(path for path in (ROOT / "build").glob("*/test-output/notation") if path.is_dir())


def main(arguments: list[str]) -> int:
    folders = [pathlib.Path(argument) for argument in arguments] or default_folders()
    files = sorted(path for folder in folders for path in folder.glob("*.mid"))
    if not files:
        print("check_smf: no MIDI files found", file=sys.stderr)
        return 2
    failed = 0
    for path in files:
        problems = check_file(path)
        for problem in problems:
            print(f"{path.name}: {problem}")
        failed += 1 if problems else 0
    print(f"check_smf: {len(files)} file(s), {failed} with problems")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
