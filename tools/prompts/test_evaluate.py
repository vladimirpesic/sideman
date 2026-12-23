#!/usr/bin/env python3
"""T1 tests of the prompt study runner (tools/prompts/evaluate.py, task P5.6, ADR-060): the settings study's runs, their
descriptions, keys and seeds, the songs without the part, the --until deadline and the resumable records.

Standard library only (plan F-14).
"""

from __future__ import annotations

import collections
import datetime
import json
import pathlib
import sys
import tempfile
import unittest
import wave

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import evaluate  # noqa: E402  (the module beside this test)


class SettingsStudyRuns(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.study = evaluate.load_study("settings")
        cls.runs = evaluate.build_runs(cls.study)

    def test_every_condition_covers_its_songs_and_parts(self) -> None:
        counts = collections.Counter(run.condition for run in self.runs)
        songs, no_song = len(self.study["songs"]), len(self.study["no_song_songs"])
        parts = len(self.study["instruments"])
        pitched = sum(1 for part in self.study["instruments"].values() if part["pitched"])
        for condition in self.study["conditions"]:
            if condition["mode"] == "text_then_extract":
                expected = no_song * parts
            elif condition.get("pitched_only"):
                expected = songs * pitched
            else:
                expected = songs * parts
            self.assertEqual(counts[condition["id"]], expected, condition["id"])
        self.assertEqual(len({run.id for run in self.runs}), len(self.runs))

    def test_runs_go_in_priority_order(self) -> None:
        priorities = [run.priority for run in self.runs]
        self.assertEqual(priorities, sorted(priorities))

    def test_takes_of_one_song_and_part_share_a_seed(self) -> None:
        seeds: dict[tuple[str, str], set[int]] = collections.defaultdict(set)
        for run in self.runs:
            seeds[(run.song, run.track)].add(run.params["seed"])
        self.assertTrue(all(len(values) == 1 for values in seeds.values()))
        self.assertEqual(len({next(iter(values)) for values in seeds.values()}), len(seeds))

    def test_descriptions_have_their_lengths_and_added_phrases(self) -> None:
        by_id = {run.id: run for run in self.runs}
        for song in self.study["songs"]:
            for track, part in self.study["instruments"].items():
                def phrases(condition: str) -> list[str]:
                    return by_id[f"{condition}/{song}/{track}"].caption.split(", ")

                base = phrases("base")
                self.assertEqual(len(base), 6)
                self.assertEqual(len(set(base)), 6)
                self.assertEqual(len(phrases("length_3")), 3)
                self.assertTrue(set(phrases("length_3")) <= set(base))
                self.assertEqual(len(phrases("length_12")), 12)
                self.assertEqual(phrases("length_12")[:6], base)
                self.assertEqual(phrases("negation"), base + [part["negation"]])
                self.assertEqual(phrases("positive"), base + [part["positive"]])
                # The shape phrase holds a comma of its own ("sparse at first, fuller later").
                self.assertEqual(by_id[f"shape/{song}/{track}"].caption,
                                 by_id[f"base/{song}/{track}"].caption + ", " + self.study["shape_phrase"])
                self.assertEqual(phrases("guidance_3"), base)

    def test_keys_settings_and_modes(self) -> None:
        for run in self.runs:
            truth = evaluate.load_truth(run.song)
            key = run.params["keyscale"]
            expected = {"key_semitone": evaluate.transposed(truth["keyscale"], 1),
                        "key_fifth": evaluate.transposed(truth["keyscale"], 7),
                        "key_none": None, "text_keyless": None, "text_keyless_cot": None}
            self.assertEqual(key, expected.get(run.condition, truth["keyscale"]), run.id)
            if run.mode == "text_then_extract":
                self.assertIn(run.song, self.study["no_song_songs"])
            if run.condition.startswith("key_"):
                self.assertTrue(self.study["instruments"][run.track]["pitched"])
            study = run.params.get("study", {})
            if run.condition == "guidance_5":
                self.assertEqual(study["guidance_scale"], 5)
            if run.condition == "suffix_off":
                self.assertIs(study["instrumental_suffix"], False)
            if run.condition == "text_avoid":
                self.assertEqual(study["lm_negative_prompt"], self.study["instruments"][run.track]["negative_prompt"])
            if run.condition == "text_keyless_cot":
                self.assertIs(study["use_cot_caption"], True)
            if run.condition in ("quality_draft", "quality_best"):
                self.assertEqual(run.params["quality"], run.condition.split("_")[1])
            self.assertGreaterEqual(run.params["duration_s"], 10)
            self.assertEqual(run.params["bpm"], truth["bpm"])

    def test_keys_are_transposed_with_sharps(self) -> None:
        self.assertEqual(evaluate.transposed("A major", 1), "A# major")
        self.assertEqual(evaluate.transposed("F# minor", 7), "C# minor")
        self.assertEqual(evaluate.transposed("Bb major", 7), "F major")
        self.assertEqual(evaluate.transposed("B minor", 1), "C minor")


class SongsAndRecords(unittest.TestCase):
    def test_the_song_without_the_part_mixes_the_other_stems(self) -> None:
        data, rate = evaluate.mix_without("funk_01", "bass")
        self.assertEqual(rate, 48000)
        stems = evaluate.FIXTURES / "funk_01" / "stems"
        longest = 0
        for name in ("brass", "drums", "guitar", "keyboard"):
            with wave.open(str(stems / f"{name}.wav"), "rb") as stem:
                longest = max(longest, stem.getnframes())
        self.assertEqual(len(data) // 2, longest)
        samples = memoryview(data).cast("h")
        self.assertLessEqual(max(abs(sample) for sample in samples), 32767)
        self.assertGreater(max(abs(sample) for sample in samples), 1000)
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / "song.wav"
            evaluate.write_wav(path, data, rate)
            with wave.open(str(path), "rb") as written:
                self.assertEqual((written.getnchannels(), written.getsampwidth(), written.getframerate()),
                                 (1, 2, 48000))
        with self.assertRaises(evaluate.UsageError):
            evaluate.load_study("no-such-study")

    def test_until_is_today_or_tomorrow(self) -> None:
        evening = datetime.datetime(2026, 12, 23, 20, 0)
        self.assertEqual(evaluate.deadline_from("07:30", evening), datetime.datetime(2026, 12, 24, 7, 30))
        self.assertEqual(evaluate.deadline_from("21:15", evening), datetime.datetime(2026, 12, 23, 21, 15))
        self.assertIsNone(evaluate.deadline_from(None, evening))
        with self.assertRaises(evaluate.UsageError):
            evaluate.deadline_from("half past seven", evening)

    def test_finished_runs_are_kept_and_skipped(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            study = evaluate.Study("settings", pathlib.Path(folder))
            self.assertEqual(study.done(), set())
            evaluate.append_record(study.records, {"id": "base/funk_01/bass", "condition": "base", "seconds": 90})
            evaluate.append_record(study.records, {"id": "guidance_3/funk_01/bass", "condition": "guidance_3",
                                                   "seconds": 200})
            self.assertEqual(study.done(), {"base/funk_01/bass", "guidance_3/funk_01/bass"})
            self.assertEqual(json.loads(study.records.read_text(encoding="utf-8").splitlines()[1])["seconds"], 200)


if __name__ == "__main__":
    unittest.main()
