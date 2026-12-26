#!/usr/bin/env python3
"""T1 tests of the prompt study runner (tools/prompts/evaluate.py, task P5.6, ADR-060): the settings study's runs, their
descriptions, keys and seeds, the songs without the part, the --until deadline and the resumable records.

Standard library only (plan F-14).
"""

from __future__ import annotations

import array
import collections
import datetime
import json
import math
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


def float_wav(path: pathlib.Path, channels: list[list[float]], rate: int = 48000) -> None:
    """A 32-bit float WAV (format 3), as the engine writes takes."""
    frames = len(channels[0])
    data = array.array("f", (channels[c][f] for f in range(frames) for c in range(len(channels)))).tobytes()
    header = (b"fmt " + (16).to_bytes(4, "little") + (3).to_bytes(2, "little") + len(channels).to_bytes(2, "little")
              + rate.to_bytes(4, "little") + (rate * 4 * len(channels)).to_bytes(4, "little")
              + (4 * len(channels)).to_bytes(2, "little") + (32).to_bytes(2, "little"))
    body = b"WAVE" + header + b"data" + len(data).to_bytes(4, "little") + data
    path.write_bytes(b"RIFF" + len(body).to_bytes(4, "little") + body)


def clicks(times: list[float], seconds: float, rate: int = 48000) -> list[float]:
    """Short decaying bursts at `times`, over silence."""
    samples = [0.0] * int(seconds * rate)
    for at in times:
        start = int(at * rate)
        for i in range(int(0.08 * rate)):
            if start + i < len(samples):
                samples[start + i] = 0.5 * math.exp(-i / (0.01 * rate)) * (1 if (i // 20) % 2 else -1)
    return samples


class Measurements(unittest.TestCase):
    def test_float_and_pcm_wav_files_read_as_mono(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            stereo = pathlib.Path(folder) / "take.wav"
            float_wav(stereo, [[0.5, -0.25, 1.0], [0.5, 0.25, 0.0]])
            rate, samples = evaluate.read_wav_mono(stereo)
            self.assertEqual(rate, 48000)
            self.assertEqual(samples, [0.5, 0.0, 0.5])
            mono = pathlib.Path(folder) / "song.wav"
            evaluate.write_wav(mono, (16384).to_bytes(2, "little", signed=True) * 3, 44100)
            rate, samples = evaluate.read_wav_mono(mono)
            self.assertEqual((rate, samples), (44100, [0.5, 0.5, 0.5]))
            with self.assertRaises(evaluate.UsageError):
                (pathlib.Path(folder) / "text.wav").write_text("not audio")
                evaluate.read_wav_mono(pathlib.Path(folder) / "text.wav")

    def test_onsets_are_found_where_the_notes_start(self) -> None:
        times = [0.5, 1.0, 1.25, 2.0, 2.375]
        found = evaluate.onset_times(clicks(times, 3.0), 48000)
        self.assertEqual(len(found), len(times))
        for expected, onset in zip(times, found):
            self.assertLess(abs(onset - expected), 0.02)
        self.assertEqual(evaluate.onset_times([0.0] * 48000, 48000), [])

    def test_grid_and_rhythm_likeness(self) -> None:
        # At 120 BPM a 16th note lasts 125 ms.
        self.assertAlmostEqual(evaluate.grid_deviation_ms([0.0, 0.125, 0.5], 120.0), 0.0)
        self.assertAlmostEqual(evaluate.grid_deviation_ms([0.01, 0.135, 0.51], 120.0), 10.0)
        self.assertIsNone(evaluate.grid_deviation_ms([], 120.0))
        self.assertEqual(evaluate.pattern_similarity([0.0, 0.25, 0.5], [0.0, 0.25, 0.5], 120.0), 1.0)
        self.assertEqual(evaluate.pattern_similarity([0.0, 0.25], [0.125, 0.375], 120.0), 0.0)
        self.assertAlmostEqual(evaluate.pattern_similarity([0.0, 0.25], [0.0, 0.375], 120.0), 1 / 3)

    def test_relative_keys_share_a_scale(self) -> None:
        self.assertEqual(evaluate.scale_of("A major"), evaluate.scale_of("F# minor"))
        self.assertEqual(evaluate.scale_of("Bb major"), evaluate.scale_of("G minor"))
        self.assertNotEqual(evaluate.scale_of("A major"), evaluate.scale_of("A minor"))
        self.assertIsNone(evaluate.scale_of(None))
        self.assertIsNone(evaluate.scale_of("unsure"))

    def test_notes_in_a_key_are_counted_by_their_time(self) -> None:
        notes = [{"pitch": 57, "start_s": 0.0, "end_s": 3.0},   # A, in A major
                 {"pitch": 61, "start_s": 3.0, "end_s": 4.0},   # C#, in A major
                 {"pitch": 60, "start_s": 4.0, "end_s": 5.0}]   # C, not in A major
        self.assertAlmostEqual(evaluate.in_scale_share(notes, "A major"), 0.8)
        self.assertAlmostEqual(evaluate.in_scale_share(notes, "A minor"), 0.8)  # A and C in, C# out
        self.assertIsNone(evaluate.in_scale_share(notes, None))
        self.assertIsNone(evaluate.in_scale_share([], "A major"))

    def test_takes_without_a_dominance_measure_have_none(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            study = evaluate.Study("settings", pathlib.Path(folder))
            record = {"id": "text_temp_085/blues_01/bass", "track": "bass", "params": {"bpm": 120},
                      "result": {"study": {"dominance": [None, None]}, "timings": {"total": 90.0}}}
            self.assertIsNone(evaluate.measure(record, study, None)["dominance"])
            record["result"]["study"]["dominance"] = [0.8, None]
            self.assertAlmostEqual(evaluate.measure(record, study, None)["dominance"], 0.8)
            self.assertEqual(evaluate.measure(record, study, None)["seconds"], 90.0)

    def test_each_condition_has_its_reference(self) -> None:
        self.assertIsNone(evaluate.reference_of("base"))
        self.assertEqual(evaluate.reference_of("guidance_5"), "base")
        self.assertEqual(evaluate.reference_of("text_temp_100"), "text_temp_085")
        self.assertEqual(evaluate.reference_of("text_keyless_cot"), "text_keyless")
        self.assertEqual(evaluate.reference_of("quality_draft"), "quality_best")
        self.assertIsNone(evaluate.reference_of("quality_best"))

    def test_the_summary_compares_with_the_reference_run(self) -> None:
        records = [{"id": f"{condition}/funk_01/bass", "condition": condition, "song": "funk_01", "track": "bass",
                    "state": "succeeded", "params": {"keyscale": key, "bpm": 100}}
                   for condition, key in (("base", "A major"), ("guidance_3", "A major"), ("key_semitone", "A# major"))]
        measures = {"base/funk_01/bass": {"dominance": 0.80, "seconds": 100.0, "key": "F# minor"},
                    "guidance_3/funk_01/bass": {"dominance": 0.86, "seconds": 190.0, "key": "A major"},
                    "key_semitone/funk_01/bass": {"seconds": 98.0, "key": "A major"}}
        rows = {row["condition"]: row for row in
                evaluate.summary(records, measures, {"funk_01": {"keyscale": "A major"}})}
        self.assertAlmostEqual(rows["guidance_3"]["dominance_change"], 0.06)
        self.assertAlmostEqual(rows["guidance_3"]["seconds_change"], 90.0)
        self.assertEqual(rows["base"]["key_of_song"], 1.0)  # F# minor is A major's relative
        self.assertEqual((rows["key_semitone"]["key_of_song"], rows["key_semitone"]["key_requested"]), (1.0, 0.0))
        self.assertIsNone(rows["base"]["reference"])


class ListeningPage(unittest.TestCase):
    @staticmethod
    def records() -> list[dict]:
        records = []
        for song in ("funk_01", "pop_01", "rock_01"):
            for condition in ("base", "guidance_3", "suffix_off"):
                records.append({"id": f"{condition}/{song}/bass", "condition": condition, "song": song,
                                "track": "bass", "state": "succeeded", "files": [f"takes/{song}/bass/{condition}.wav"],
                                "params": {"caption": f"{condition} words", "song_path": f"/songs/{song}.wav"}})
        return records

    def test_pairs_spread_over_the_conditions_and_are_drawn_once(self) -> None:
        plan = evaluate.listening_plan(self.records(), 4, 7)
        self.assertEqual(len(plan), 4)
        self.assertEqual(collections.Counter(pair["condition"] for pair in plan), {"guidance_3": 2, "suffix_off": 2})
        self.assertTrue(all(pair["reference"] == "base" for pair in plan))
        self.assertEqual(plan, evaluate.listening_plan(self.records(), 4, 7))
        self.assertEqual(len({pair["id"] for pair in plan}), 4)
        self.assertEqual(len(evaluate.listening_plan(self.records(), 100, 7)), 6)  # every pair there is

    def test_answers_are_kept_as_the_preferred_take(self) -> None:
        pair = evaluate.listening_plan(self.records(), 1, 7)[0]
        ratings = evaluate.record_answer({}, pair, {"id": pair["id"], "fits": "a"})
        ratings = evaluate.record_answer(ratings, pair, {"id": pair["id"], "follows": "same"})
        entry = ratings["pairs"][pair["id"]]
        self.assertEqual(entry["fits"], pair["a"])
        self.assertEqual(entry["follows"], "same")
        self.assertEqual(evaluate.answers_for_page(ratings, [pair]), {pair["id"]: {"fits": "a", "follows": "same"}})
        shares = evaluate.rating_shares(ratings, pair["condition"], "fits")
        self.assertEqual(shares[2], 1)

    def test_the_page_does_not_name_the_conditions(self) -> None:
        plan = evaluate.listening_plan(self.records(), 6, 7)
        page = evaluate.listening_page(plan)
        for pair in plan:
            self.assertIn(f"/audio/{pair['id']}/a.wav", page)
            self.assertNotIn(pair["takes"]["condition"], page)
        self.assertNotIn('"condition"', page)
        self.assertNotIn("takes/", page)


if __name__ == "__main__":
    unittest.main()
