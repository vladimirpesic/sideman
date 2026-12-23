#!/usr/bin/env python3
"""Record what the music model hears in each fixture song (plan §10.3, task P1.3).

Runs acestep.cpp's ace-understand on every fixture song's mix with a fixed seed and stores the result in
fixtures/captions/<arranger>/<song>.json: the description and the tempo, key and time signature the model heard, how
it was recorded, and the song's known values from truth.json for comparison. The prototype (design/prototype/) shows
these descriptions; later the engine's analysis is compared with them.

Usage: record_captions.py --understand BUILD/ace-understand [--arranger SET] [--performer SET] [--models DIR]
                          [--device CPU] [--seed N] [--stems] [SONG ...]
  --arranger   Arranger set of engine/models/manifest.json (default ace-lm-0.6B; ace-lm-1.7B for the graphics-card tiers)
  --performer  Performer set (default ace-dit-base-Q8_0)
  --models     folder with the model files (default: SIDEMAN_MODELS_DIR, else Sideman's models folder, plan §8.9);
               needs ace-core and the two sets (tools/models/fetch_models.py)
  --stems      record every stem of the songs instead of their mixes, into fixtures/captions/<arranger>/stems/
               <song>_<instrument>.json (what the model hears in one instrument: the vocabulary's corpus, P5.1)
  SONG         song ids to record (default: every song in fixtures/songs)
Exit status: 0 when every song was recorded, 1 when one failed, 2 on usage errors.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import platform
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
SONGS = ROOT / "fixtures" / "songs"
CAPTIONS = ROOT / "fixtures" / "captions"
MANIFEST = ROOT / "engine" / "models" / "manifest.json"
TOOL = "record_captions"


class UsageError(Exception):
    """A request the tool cannot carry out (unknown set, missing files)."""


def set_files(set_id: str, role: str) -> list[str]:
    """The file names of a model set of the manifest, checking that the set has the expected role."""
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    for model_set in manifest["sets"]:
        if model_set["id"] == set_id:
            if model_set["display_name"] != role:
                raise UsageError(f"{set_id} is a set of the {model_set['display_name']}, not of the {role}")
            return [entry["name"] for entry in model_set["files"]]
    raise UsageError(f"{set_id} is not a set of {MANIFEST.relative_to(ROOT)}")


def default_models_folder() -> pathlib.Path:
    """Sideman's models folder for this OS (plan §8.9), or SIDEMAN_MODELS_DIR."""
    override = os.environ.get("SIDEMAN_MODELS_DIR")
    if override:
        return pathlib.Path(override)
    system = platform.system()
    if system == "Darwin":
        return pathlib.Path.home() / "Library" / "Application Support" / "Sideman" / "Models"
    if system == "Windows":
        return pathlib.Path(os.environ["LOCALAPPDATA"]) / "Sideman" / "Models"
    data_home = os.environ.get("XDG_DATA_HOME") or str(pathlib.Path.home() / ".local" / "share")
    return pathlib.Path(data_home) / "sideman" / "models"


def acestep_commit() -> str:
    result = subprocess.run(["git", "-C", str(ROOT / "external" / "acestep.cpp"), "rev-parse", "--short=7", "HEAD"],
                            capture_output=True, text=True, check=False)
    return result.stdout.strip() if result.returncode == 0 else "unknown"


def record(audio: pathlib.Path, understand: pathlib.Path, models: pathlib.Path, choice: dict, device: str,
           seed: int) -> dict:
    """Runs ace-understand on an audio file (a song's mix or stem) with the chosen model files and returns its result."""
    with tempfile.TemporaryDirectory(prefix="sideman-captions-") as temporary:
        request = pathlib.Path(temporary) / "request.json"
        output = pathlib.Path(temporary) / "understood.json"
        request.write_text(json.dumps({"lm_seed": seed, "seed": seed, "lm_model": choice["lm_model"],
                                       "synth_model": choice["synth_model"]}), encoding="utf-8")
        command = [str(understand), "--models", str(models), "--src-audio", str(audio),
                   "--request", str(request), "--device", device, "-o", str(output)]
        started = time.monotonic()
        result = subprocess.run(command, capture_output=True, text=True, check=False)
        if result.returncode != 0 or not output.is_file():
            raise RuntimeError(f"ace-understand exited with {result.returncode}:\n{result.stderr[-2000:]}")
        understood = json.loads(output.read_text(encoding="utf-8"))
        understood["_seconds"] = round(time.monotonic() - started, 1)
        return understood


def caption_file(song: pathlib.Path, understood: dict, choice: dict, device: str, seed: int,
                 stem: str | None = None) -> dict:
    truth = json.loads((song / "truth.json").read_text(encoding="utf-8"))
    content = {
        "format": 1,
        "song": truth["id"],
        "heard": {
            "caption": understood.get("caption", ""),
            "bpm": understood.get("bpm"),
            "keyscale": understood.get("keyscale"),
            "timesignature": understood.get("timesignature"),
            "duration": understood.get("duration"),
            "vocal_language": understood.get("vocal_language"),
        },
        "truth": {
            "bpm": truth["bpm"],
            "keyscale": truth["keyscale"],
            "time_signature": truth["time_signature"],
            "duration_s": truth["duration_s"],
        },
        "recorded_with": {
            "tool": "ace-understand",
            "acestep_cpp": acestep_commit(),
            "arranger": choice["arranger"],
            "performer": choice["performer"],
            "models": choice["files"],
            "device": device,
            "seed": seed,
            "seconds": understood.get("_seconds"),
        },
    }
    if stem:
        content["stem"] = stem  # the one instrument heard
    return content


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--understand", type=pathlib.Path, required=True, help="the ace-understand executable")
    parser.add_argument("--arranger", default="ace-lm-0.6B", help="Arranger set (default ace-lm-0.6B)")
    parser.add_argument("--performer", default="ace-dit-base-Q8_0", help="Performer set (default ace-dit-base-Q8_0)")
    parser.add_argument("--models", type=pathlib.Path, default=None, help="folder with the model files")
    parser.add_argument("--device", default="CPU", help="compute device (default CPU, reproducible)")
    parser.add_argument("--seed", type=int, default=42, help="seed for the model's sampling")
    parser.add_argument("--stems", action="store_true", help="record every stem instead of the mixes")
    parser.add_argument("songs", nargs="*", help="song ids (default: all)")
    args = parser.parse_args(argv)

    models = (args.models or default_models_folder()).expanduser()
    if not args.understand.is_file():
        print(f"{TOOL}: {args.understand} does not exist (build the ace-understand target)", file=sys.stderr)
        return 2
    try:
        arranger = set_files(args.arranger, "Arranger")
        performer = set_files(args.performer, "Performer")
        files = sorted(set_files("ace-core", "Core") + arranger + performer)
    except UsageError as error:
        print(f"{TOOL}: {error}", file=sys.stderr)
        return 2
    absent = [name for name in files if not (models / name).is_file()]
    if absent:
        print(f"{TOOL}: {', '.join(absent)} not in {models} (tools/models/fetch_models.py --set ace-core "
              f"--set {args.arranger} --set {args.performer})", file=sys.stderr)
        return 2
    choice = {"arranger": args.arranger, "performer": args.performer, "lm_model": arranger[0],
              "synth_model": performer[0], "files": files}
    songs = [SONGS / name for name in args.songs] if args.songs else sorted(
        path for path in SONGS.iterdir() if (path / "truth.json").is_file())
    missing = [song.name for song in songs if not (song / "mix.wav").is_file()]
    if missing:
        print(f"{TOOL}: unknown songs: {', '.join(missing)}", file=sys.stderr)
        return 2

    target = CAPTIONS / args.arranger / ("stems" if args.stems else "")
    target.mkdir(parents=True, exist_ok=True)
    jobs = []
    for song in songs:
        if args.stems:
            jobs += [(song, stem.stem, stem) for stem in sorted((song / "stems").glob("*.wav"))]
        else:
            jobs.append((song, None, song / "mix.wav"))
    failures = 0
    for song, stem, audio in jobs:
        name = f"{song.name}_{stem}" if stem else song.name
        try:
            understood = record(audio, args.understand, models, choice, args.device, args.seed)
        except (RuntimeError, ValueError, OSError) as error:
            failures += 1
            print(f"{TOOL}: {name}: {error}", file=sys.stderr)
            continue
        content = caption_file(song, understood, choice, args.device, args.seed, stem)
        (target / f"{name}.json").write_text(json.dumps(content, indent=1, ensure_ascii=False) + "\n",
                                             encoding="utf-8", newline="\n")
        heard = content["heard"]
        print(f"{TOOL}: {name}: {heard['bpm']} BPM, {heard['timesignature']}, {heard['keyscale']} "
              f"({content['recorded_with']['seconds']} s): {heard['caption'][:80]}", flush=True)
    print(f"{TOOL}: {len(jobs) - failures} of {len(jobs)} recorded in {target.relative_to(ROOT)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
