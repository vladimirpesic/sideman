#!/usr/bin/env python3
"""T1 tests of tools/ci/validate_musicxml.py and check_smf.py (task P8.5): they pass a small valid score and MIDI file
and catch each kind of problem they look for. Standard library only."""

from __future__ import annotations

import pathlib
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import check_smf  # noqa: E402
import validate_musicxml  # noqa: E402

SCORE = """<?xml version="1.0" encoding="UTF-8" standalone="no"?>
<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd">
<score-partwise version="4.0">
  <part-list><score-part id="P1"><part-name>Bass</part-name></score-part></part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>12</divisions><time><beats>2</beats><beat-type>4</beat-type></time></attributes>
      <note><pitch><step>A</step><octave>2</octave></pitch><duration>12</duration><tie type="start"/><voice>1</voice><type>quarter</type></note>
      <note><pitch><step>A</step><octave>2</octave></pitch><duration>12</duration><tie type="stop"/><voice>1</voice><type>quarter</type></note>
    </measure>
  </part>
</score-partwise>
"""


def smf(tracks: list[bytes], kind: int = 1, division: int = 960) -> bytes:
    data = b"MThd" + struct.pack(">IHHH", 6, kind, len(tracks), division)
    for track in tracks:
        data += b"MTrk" + struct.pack(">I", len(track)) + track
    return data


CONDUCTOR = b"\x00\xff\x51\x03\x07\xa1\x20\x00\xff\x2f\x00"
PART = b"\x00\xc0\x21\x00\x90\x2d\x5a\x83\x60\x80\x2d\x00\x00\xff\x2f\x00"


class NotationCheckTests(unittest.TestCase):
    def score_problems(self, text: str) -> list[str]:
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / "score.musicxml"
            path.write_text(text, encoding="utf-8")
            return validate_musicxml.check_score(path)

    def midi_problems(self, data: bytes) -> list[str]:
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / "take.mid"
            path.write_bytes(data)
            return check_smf.check_file(path)

    def test_a_valid_score_passes(self) -> None:
        self.assertEqual(self.score_problems(SCORE), [])

    def test_a_voice_that_does_not_fill_its_measure_is_caught(self) -> None:
        self.assertTrue(self.score_problems(SCORE.replace("<duration>12</duration><tie type=\"stop\"/>",
                                                          "<duration>6</duration><tie type=\"stop\"/>")))

    def test_children_out_of_order_are_caught(self) -> None:
        self.assertTrue(self.score_problems(SCORE.replace("<voice>1</voice><type>quarter</type></note>\n      <note>",
                                                          "<type>quarter</type><voice>1</voice></note>\n      <note>",
                                                          1)))

    def test_an_unclosed_tie_and_a_bad_type_are_caught(self) -> None:
        self.assertTrue(self.score_problems(SCORE.replace("<tie type=\"stop\"/>", "")))
        self.assertTrue(self.score_problems(SCORE.replace("<type>quarter</type>", "<type>crotchet</type>", 1)))

    def test_a_valid_midi_file_passes(self) -> None:
        self.assertEqual(self.midi_problems(smf([CONDUCTOR, PART])), [])

    def test_midi_problems_are_caught(self) -> None:
        self.assertTrue(self.midi_problems(smf([CONDUCTOR, PART], kind=0)))
        self.assertTrue(self.midi_problems(smf([CONDUCTOR, PART], division=480)))
        self.assertTrue(self.midi_problems(smf([CONDUCTOR, PART.replace(b"\x80\x2d\x00", b"\xb0\x07\x64")])))
        self.assertTrue(self.midi_problems(smf([CONDUCTOR, PART[:-3]])))
        self.assertTrue(self.midi_problems(smf([PART, PART])))  # the conductor has notes and no tempo
        self.assertTrue(self.midi_problems(smf([CONDUCTOR, b"\x00\x2d\x5a" + PART])))  # running status, no status


if __name__ == "__main__":
    unittest.main()
