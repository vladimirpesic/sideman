#!/usr/bin/env python3
"""Record what the music model hears in each fixture song (plan §10.3, task P1.3).

Runs acestep.cpp's ace-understand on every fixture song's mix with a fixed seed and stores the result in
fixtures/captions/<song>.json: the description and the tempo, key and time signature the model heard, how it was
recorded, and the song's known values from truth.json for comparison. The prototype (design/prototype/) shows these
descriptions; later the engine's analysis is compared with them.

Usage: record_captions.py --understand BUILD/ace-understand [--models DIR] [--device CPU] [--seed N] [SONG ...]
  --models   folder with the model files (default: SIDEMAN_MODELS_DIR, else Sideman's models folder, plan §8.9);
             needs the sets ace-core, an Arranger and a Performer (tools/models/fetch_models.py)
  SONG       song ids to record (default: every song in fixtures/songs)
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
TOOL = "record_captions"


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


def record(song: pathlib.Path, understand: pathlib.Path, models: pathlib.Path, device: str, seed: int) -> dict:
    """Runs ace-understand on the song's mix and returns its result."""
    with tempfile.TemporaryDirectory(prefix="sideman-captions-") as temporary:
        request = pathlib.Path(temporary) / "request.json"
        output = pathlib.Path(temporary) / "understood.json"
        request.write_text(json.dumps({"lm_seed": seed, "seed": seed}), encoding="utf-8")
        command = [str(understand), "--models", str(models), "--src-audio", str(song / "mix.wav"),
                   "--request", str(request), "--device", device, "-o", str(output)]
        started = time.monotonic()
        result = subprocess.run(command, capture_output=True, text=True, check=False)
        if result.returncode != 0 or not output.is_file():
            raise RuntimeError(f"ace-understand exited with {result.returncode}:\n{result.stderr[-2000:]}")
        understood = json.loads(output.read_text(encoding="utf-8"))
        understood["_seconds"] = round(time.monotonic() - started, 1)
        return understood


def caption_file(song: pathlib.Path, understood: dict, device: str, seed: int, models: list[str]) -> dict:
    truth = json.loads((song / "truth.json").read_text(encoding="utf-8"))
    return {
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
            "models": models,
            "device": device,
            "seed": seed,
            "seconds": understood.get("_seconds"),
        },
    }


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--understand", type=pathlib.Path, required=True, help="the ace-understand executable")
    parser.add_argument("--models", type=pathlib.Path, default=None, help="folder with the model files")
    parser.add_argument("--device", default="CPU", help="compute device (default CPU, reproducible)")
    parser.add_argument("--seed", type=int, default=42, help="seed for the model's sampling")
    parser.add_argument("songs", nargs="*", help="song ids (default: all)")
    args = parser.parse_args(argv)

    models = (args.models or default_models_folder()).expanduser()
    if not args.understand.is_file():
        print(f"{TOOL}: {args.understand} does not exist (build the ace-understand target)", file=sys.stderr)
        return 2
    model_files = sorted(path.name for path in models.glob("*.gguf"))
    if not model_files:
        print(f"{TOOL}: no model files in {models} (tools/models/fetch_models.py)", file=sys.stderr)
        return 2
    songs = [SONGS / name for name in args.songs] if args.songs else sorted(
        path for path in SONGS.iterdir() if (path / "truth.json").is_file())
    missing = [song.name for song in songs if not (song / "mix.wav").is_file()]
    if missing:
        print(f"{TOOL}: unknown songs: {', '.join(missing)}", file=sys.stderr)
        return 2

    CAPTIONS.mkdir(parents=True, exist_ok=True)
    failures = 0
    for song in songs:
        try:
            understood = record(song, args.understand, models, args.device, args.seed)
        except (RuntimeError, ValueError, OSError) as error:
            failures += 1
            print(f"{TOOL}: {song.name}: {error}", file=sys.stderr)
            continue
        content = caption_file(song, understood, args.device, args.seed, model_files)
        (CAPTIONS / f"{song.name}.json").write_text(json.dumps(content, indent=1, ensure_ascii=False) + "\n",
                                                    encoding="utf-8", newline="\n")
        heard = content["heard"]
        print(f"{TOOL}: {song.name}: {heard['bpm']} BPM, {heard['timesignature']}, {heard['keyscale']} "
              f"({content['recorded_with']['seconds']} s): {heard['caption'][:80]}", flush=True)
    print(f"{TOOL}: {len(songs) - failures} of {len(songs)} songs recorded in {CAPTIONS.relative_to(ROOT)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
