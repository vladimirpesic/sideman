#!/usr/bin/env python3
"""Evaluate Sideman's key estimator on songs with known keys (plan §8.11, task P4.6).

Runs `sideman-engine --estimate-key` on every song and compares its key with the label: a per-song table, the number of
exact keys, the MIREX weighted score (1 exact, 0.5 a fifth away, 0.3 relative, 0.2 parallel), the share of songs
reported at the confidence threshold τ with the exact keys among them, and the songs reported as changing key.

Songs come from the fixture corpus (fixtures/songs/*/mix.wav with truth.json, which also gives tempo and metre for
the key timeline) or from a folder of WAV files with a key list (JSON {"file.wav": "F# minor", ...} or CSV lines
"file.wav,F# minor"). The estimator runs with τ = 0 so that its best key is always known; τ is applied here.

Usage:
  evaluate_keys.py --engine BUILD/sideman-engine --fixtures [options]
  evaluate_keys.py --engine BUILD/sideman-engine --songs DIR --keys FILE [options]
Options:
  --profiles SET        krumhansl-kessler, temperley or albrecht-shanahan (default: the estimator's)
  --bass-weight W       weight of the bass term (default: the estimator's)
  --change-penalty P    cost of a key change in the timeline (default: the estimator's)
  --threshold T         τ for the coverage figures (default 0.3)
  --markdown FILE       also write the table and summary as Markdown
  --jobs N              songs analysed at once (default: the number of processors)

Exit status: 0 on success, 1 when a song cannot be analysed, 2 on usage errors. Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import concurrent.futures
import csv
import json
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
NATURALS = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


class EvaluationError(Exception):
    """A song could not be analysed."""


def parse_key(name: str | None) -> tuple[int, bool] | None:
    """("F# minor") -> (6, True); None for anything else."""
    if not name:
        return None
    parts = name.split(" ")
    if len(parts) != 2 or parts[1] not in ("major", "minor") or not parts[0] or parts[0][0] not in NATURALS:
        return None
    tonic = NATURALS[parts[0][0]]
    for accidental in parts[0][1:]:
        if accidental == "#":
            tonic += 1
        elif accidental == "b":
            tonic -= 1
        else:
            return None
    return tonic % 12, parts[1] == "minor"


def mirex(estimated: tuple[int, bool] | None, truth: tuple[int, bool]) -> float:
    if estimated is None:
        return 0.0
    if estimated == truth:
        return 1.0
    interval = (estimated[0] - truth[0]) % 12
    if estimated[1] == truth[1] and interval in (5, 7):
        return 0.5
    if not truth[1] and estimated[1] and interval == 9:
        return 0.3
    if truth[1] and not estimated[1] and interval == 3:
        return 0.3
    if estimated[0] == truth[0]:
        return 0.2
    return 0.0


def fixture_songs() -> list[dict]:
    songs = []
    for truth_file in sorted((ROOT / "fixtures" / "songs").glob("*/truth.json")):
        truth = json.loads(truth_file.read_text(encoding="utf-8"))
        songs.append({"name": truth["id"], "wav": truth_file.parent / "mix.wav", "key": truth["keyscale"],
                      "bpm": truth.get("bpm"), "time_signature": truth.get("time_signature")})
    return songs


def listed_songs(folder: pathlib.Path, keys_file: pathlib.Path) -> list[dict]:
    text = keys_file.read_text(encoding="utf-8")
    if keys_file.suffix.lower() == ".json":
        keys = json.loads(text)
    else:
        keys = {row[0].strip(): row[1].strip() for row in csv.reader(text.splitlines()) if len(row) >= 2}
    return [{"name": name, "wav": folder / name, "key": key, "bpm": None, "time_signature": None}
            for name, key in sorted(keys.items())]


def analyse(engine: pathlib.Path, song: dict, options: list[str]) -> dict:
    command = [str(engine), "--estimate-key", str(song["wav"]), "--threshold", "0", *options]
    if song["bpm"] and song["time_signature"]:
        command += ["--bpm", str(song["bpm"]), "--time-signature", song["time_signature"]]
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        raise EvaluationError(f"{song['name']}: {result.stderr.strip() or 'exit ' + str(result.returncode)}")
    return json.loads(result.stdout)


def evaluate(songs: list[dict], estimates: list[dict], threshold: float) -> tuple[list[list[str]], dict]:
    rows = []
    exact = reported = reported_exact = changes = 0
    total_score = 0.0
    for song, estimate in zip(songs, estimates):
        truth = parse_key(song["key"])
        if truth is None:
            raise EvaluationError(f"{song['name']}: the label {song['key']!r} is not a major or minor key")
        best = parse_key(estimate["keyscale"])
        score = mirex(best, truth)
        is_reported = best is not None and estimate["confidence"] >= threshold
        exact += best == truth
        total_score += score
        reported += is_reported
        reported_exact += is_reported and best == truth
        changes += bool(estimate["changes_key"])
        rows.append([song["name"], song["key"], estimate["keyscale"] or "none", f"{estimate['confidence']:.2f}",
                     "yes" if is_reported else "no", f"{score:.1f}",
                     str(len(estimate["segments"])) + (" (changes key)" if estimate["changes_key"] else "")])
    count = len(songs)
    summary = {
        "songs": count,
        "exact": exact,
        "mirex": total_score / count if count else 0.0,
        "reported": reported,
        "reported_exact": reported_exact,
        "changes_key": changes,
        "threshold": threshold,
    }
    return rows, summary


def markdown(rows: list[list[str]], summary: dict) -> str:
    header = ["Song", "Label", "Estimate", "Confidence", "Reported", "MIREX", "Segments"]
    lines = ["| " + " | ".join(header) + " |", "| " + " | ".join("---" for _ in header) + " |"]
    lines += ["| " + " | ".join(row) + " |" for row in rows]
    reported = summary["reported"]
    share = reported / summary["songs"] if summary["songs"] else 0.0
    precision = summary["reported_exact"] / reported if reported else 0.0
    lines += ["", f"- Exact keys: {summary['exact']} of {summary['songs']}",
              f"- MIREX weighted score: {summary['mirex']:.3f}",
              f"- Reported at τ = {summary['threshold']:.2f}: {reported} of {summary['songs']} ({share:.0%}), "
              f"exact among them: {summary['reported_exact']} ({precision:.0%})",
              f"- Reported as changing key: {summary['changes_key']}"]
    return "\n".join(lines) + "\n"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--engine", type=pathlib.Path, required=True)
    parser.add_argument("--fixtures", action="store_true")
    parser.add_argument("--songs", type=pathlib.Path)
    parser.add_argument("--keys", type=pathlib.Path)
    parser.add_argument("--profiles", choices=("krumhansl-kessler", "temperley", "albrecht-shanahan"))
    parser.add_argument("--bass-weight", type=float)
    parser.add_argument("--change-penalty", type=float)
    parser.add_argument("--threshold", type=float, default=0.3)
    parser.add_argument("--markdown", type=pathlib.Path)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    args = parser.parse_args(argv)
    if args.fixtures == bool(args.songs) or bool(args.songs) != bool(args.keys):
        parser.print_usage(sys.stderr)
        print("evaluate_keys: give --fixtures, or --songs with --keys", file=sys.stderr)
        return 2
    if not args.engine.is_file():
        print(f"evaluate_keys: {args.engine} does not exist", file=sys.stderr)
        return 2
    options = []
    if args.profiles:
        options += ["--profiles", args.profiles]
    if args.bass_weight is not None:
        options += ["--bass-weight", str(args.bass_weight)]
    if args.change_penalty is not None:
        options += ["--change-penalty", str(args.change_penalty)]
    songs = fixture_songs() if args.fixtures else listed_songs(args.songs, args.keys)
    try:
        with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
            estimates = list(pool.map(lambda song: analyse(args.engine, song, options), songs))
        rows, summary = evaluate(songs, estimates, args.threshold)
    except EvaluationError as error:
        print(f"evaluate_keys: {error}", file=sys.stderr)
        return 1
    text = markdown(rows, summary)
    print(text, end="")
    if args.markdown:
        args.markdown.write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
