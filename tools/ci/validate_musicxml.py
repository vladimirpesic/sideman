#!/usr/bin/env python3
"""Checks the MusicXML scores Sideman writes (plan §8.10.2, §8.10.5; task P8.5).

    validate_musicxml.py [FOLDER ...]

Checks every *.musicxml file in the folders (default: <build>/test-output/notation of every build folder) against the
MusicXML 4.0 partwise structure Sideman uses: the DOCTYPE and version, the part list, the order of the children of
<attributes> and <note> as the DTD requires, pitches, note types, and that every voice of every measure adds up to the
measure's length as <duration>, <chord>, <backup> and <forward> move the time cursor. Ties and tuplets must close.
Exit status 0 when every file passes, 1 otherwise, 2 when no file was found. Standard library only (plan F-14).
"""

from __future__ import annotations

import pathlib
import sys
import xml.etree.ElementTree as ElementTree

ROOT = pathlib.Path(__file__).resolve().parents[2]
DOCTYPE = '<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN"'
NOTE_ORDER = ["grace", "cue", "chord", "pitch", "unpitched", "rest", "duration", "tie", "instrument", "voice", "type",
              "dot", "accidental", "time-modification", "stem", "notehead", "staff", "beam", "notations", "lyric",
              "play"]
ATTRIBUTE_ORDER = ["divisions", "key", "time", "staves", "part-symbol", "instruments", "clef", "staff-details",
                   "transpose", "directive", "measure-style"]
MEASURE_CHILDREN = {"attributes", "direction", "note", "backup", "forward", "barline", "print", "sound", "harmony"}
NOTE_TYPES = {"1024th", "512th", "256th", "128th", "64th", "32nd", "16th", "eighth", "quarter", "half", "whole",
              "breve", "long", "maxima"}


def in_order(children: list[str], order: list[str]) -> bool:
    """Whether the element names follow the order (repeats of one name allowed, unknown names refused)."""
    position = 0
    for name in children:
        if name not in order:
            return False
        index = order.index(name)
        if index < position:
            return False
        position = index
    return True


def check_note(note: ElementTree.Element, where: str, problems: list[str]) -> None:
    names = [child.tag for child in note]
    if not in_order(names, NOTE_ORDER):
        problems.append(f"{where}: note children out of order: {names}")
    if (note.find("pitch") is None) == (note.find("rest") is None):
        problems.append(f"{where}: a note needs a pitch or a rest")
    pitch = note.find("pitch")
    if pitch is not None:
        step = pitch.findtext("step")
        octave = pitch.findtext("octave")
        alter = pitch.findtext("alter")
        if step not in list("ABCDEFG") or octave is None or not octave.isdigit() or not 0 <= int(octave) <= 9:
            problems.append(f"{where}: bad pitch {step}{octave}")
        if alter is not None and alter.lstrip("-") not in ("1", "2"):
            problems.append(f"{where}: bad alter {alter}")
    kind = note.findtext("type")
    rest = note.find("rest")
    whole_measure = rest is not None and rest.get("measure") == "yes"
    if kind is None and not whole_measure:
        problems.append(f"{where}: a note without a type")
    if kind is not None and kind not in NOTE_TYPES:
        problems.append(f"{where}: unknown note type {kind}")
    duration = note.findtext("duration")
    if duration is None or not duration.isdigit() or int(duration) <= 0:
        problems.append(f"{where}: bad duration {duration}")


def measure_length(beats: int, beat_type: int, divisions: int) -> int:
    return beats * 4 * divisions // beat_type


def check_measure(measure: ElementTree.Element, length: int, where: str, problems: list[str],
                  ties: dict, tuplets: dict) -> None:
    cursor = 0
    furthest = 0
    filled: dict[str, int] = {}
    last_duration = 0
    for child in measure:
        if child.tag not in MEASURE_CHILDREN:
            problems.append(f"{where}: unexpected <{child.tag}>")
            continue
        if child.tag == "backup":
            cursor -= int(child.findtext("duration", "0"))
            if cursor < 0:
                problems.append(f"{where}: <backup> before the measure's start")
        elif child.tag == "forward":
            cursor += int(child.findtext("duration", "0"))
        elif child.tag == "note":
            check_note(child, where, problems)
            duration = int(child.findtext("duration", "0") or 0)
            voice = child.findtext("voice", "1")
            if child.find("chord") is not None:
                cursor -= last_duration  # a chord note sounds with the one before it
            else:
                filled[voice] = filled.get(voice, 0) + duration
            cursor += duration
            last_duration = duration
            furthest = max(furthest, cursor)
            pitch = child.find("pitch")
            if pitch is not None:
                key = (voice, pitch.findtext("step"), pitch.findtext("alter", "0"), pitch.findtext("octave"))
                for tie in child.findall("tie"):
                    if tie.get("type") == "stop":
                        if not ties.pop(key, False):
                            problems.append(f"{where}: a tie stops on {key} without starting")
                for tie in child.findall("tie"):
                    if tie.get("type") == "start":
                        ties[key] = True
            for tuplet in child.findall("notations/tuplet"):
                if tuplet.get("type") == "start":
                    if tuplets.get(voice):
                        problems.append(f"{where}: a tuplet starts inside another in voice {voice}")
                    tuplets[voice] = True
                elif tuplet.get("type") == "stop":
                    if not tuplets.pop(voice, False):
                        problems.append(f"{where}: a tuplet stops without starting in voice {voice}")
    for voice, total in filled.items():
        if total != length:
            problems.append(f"{where}: voice {voice} adds up to {total} of {length} divisions")
    if furthest > length:
        problems.append(f"{where}: notes run past the measure ({furthest} of {length})")


def check_score(path: pathlib.Path) -> list[str]:
    problems: list[str] = []
    text = path.read_text(encoding="utf-8")
    if DOCTYPE not in text:
        problems.append("the MusicXML 4.0 partwise DOCTYPE is missing")
    try:
        root = ElementTree.fromstring(text)
    except ElementTree.ParseError as error:
        return [f"not well-formed XML: {error}"]
    if root.tag != "score-partwise" or root.get("version") != "4.0":
        problems.append("the root is not <score-partwise version=\"4.0\">")
    declared = {part.get("id") for part in root.findall("part-list/score-part")}
    parts = root.findall("part")
    if not parts or {part.get("id") for part in parts} != declared:
        problems.append("the parts do not match the part list")
    for part in parts:
        divisions, beats, beat_type = 0, 4, 4
        ties: dict = {}
        tuplets: dict = {}
        for measure in part.findall("measure"):
            where = f"part {part.get('id')} measure {measure.get('number')}"
            if not (measure.get("number") or "").isdigit():
                problems.append(f"{where}: the measure has no number")
            attributes = measure.find("attributes")
            if attributes is not None:
                if not in_order([child.tag for child in attributes], ATTRIBUTE_ORDER):
                    problems.append(f"{where}: attribute children out of order")
                divisions = int(attributes.findtext("divisions", str(divisions)) or divisions)
                beats = int(attributes.findtext("time/beats", str(beats)))
                beat_type = int(attributes.findtext("time/beat-type", str(beat_type)))
            if divisions <= 0:
                problems.append(f"{where}: no divisions before the first note")
                break
            check_measure(measure, measure_length(beats, beat_type, divisions), where, problems, ties, tuplets)
        if ties:
            problems.append(f"part {part.get('id')}: ties never stopped: {sorted(ties)}")
        if tuplets:
            problems.append(f"part {part.get('id')}: tuplets never stopped in voices {sorted(tuplets)}")
    return problems


def default_folders() -> list[pathlib.Path]:
    return sorted(path for path in (ROOT / "build").glob("*/test-output/notation") if path.is_dir())


def main(arguments: list[str]) -> int:
    folders = [pathlib.Path(argument) for argument in arguments] or default_folders()
    files = sorted(path for folder in folders for path in folder.glob("*.musicxml"))
    if not files:
        print("validate_musicxml: no scores found", file=sys.stderr)
        return 2
    failed = 0
    for path in files:
        problems = check_score(path)
        for problem in problems:
            print(f"{path.name}: {problem}")
        failed += 1 if problems else 0
    print(f"validate_musicxml: {len(files)} score(s), {failed} with problems")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
