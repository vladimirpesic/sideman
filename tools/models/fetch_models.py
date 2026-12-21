#!/usr/bin/env python3
"""Download model sets listed in engine/models/manifest.json and verify them (plan F-12, §8.9, task P0.7).

For developers and CI, until the engine's own downloader exists (P2.3). Each file is downloaded to <name>.part with
HTTP range requests (an interrupted download resumes where it stopped), its size and SHA-256 are checked against the
manifest, and only then is it renamed to its final name. Files that are already present and correct are kept.

The default folder is Sideman's models folder (plan §8.9; SIDEMAN_MODELS_DIR overrides it):
  Linux    $XDG_DATA_HOME/sideman/models (default ~/.local/share/sideman/models)
  macOS    ~/Library/Application Support/Sideman/Models (excluded from Time Machine)
  Windows  %LOCALAPPDATA%\\Sideman\\Models

Usage:
  fetch_models.py --set ID [--set ID ...] [--dir DIR] [--manifest FILE]
  fetch_models.py --list [--manifest FILE]        list the sets with their sizes
  fetch_models.py --validate [--manifest FILE]    check the manifest only (no network)

Exit status: 0 on success, 1 on failure, 2 on usage errors. Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request

DEFAULT_MANIFEST = pathlib.Path(__file__).resolve().parents[2] / "engine" / "models" / "manifest.json"
SET_IDS = ("ace-core", "ace-lm-0.6B", "ace-lm-1.7B", "ace-dit-base-Q4_K_M", "ace-dit-base-Q8_0",
           "ace-dit-turbo-Q4_K_M", "ace-dit-turbo-Q8_0")
DISPLAY_NAMES = ("Core", "Arranger", "Performer", "Sketch performer")  # plan §5.8
JOBS = ("audio.analyze", "audio.generate", "prompt.polish")
USER_AGENT = "sideman-tools"
TIMEOUT_S = 60
CHUNK = 1 << 20
ATTEMPTS = 5
FREE_SPACE_MARGIN = 256 << 20
PROGRESS_INTERVAL_S = 2.0
SHA256 = re.compile(r"^[0-9a-f]{64}$")
COMMIT = re.compile(r"^[0-9a-f]{40}$")
SAFE_NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]*$")


class FetchError(Exception):
    """A download could not be completed or verified."""


# --- Manifest -----------------------------------------------------------------------------------------------------------


def validate(manifest: object) -> list[str]:
    """Problems with the manifest's structure; empty when it is complete (the engine refuses an incomplete one)."""
    if not isinstance(manifest, dict):
        return ["the manifest is not a JSON object"]
    problems = []
    if manifest.get("format") != 1:
        problems.append("format must be 1")
    commit = manifest.get("commit")
    if not isinstance(commit, str) or not COMMIT.match(commit):
        problems.append("commit must be a 40-digit hexadecimal commit")
    repository = manifest.get("repository")
    if not isinstance(repository, str) or repository.count("/") != 1:
        problems.append("repository must be <owner>/<name>")
    sets = manifest.get("sets")
    if not isinstance(sets, list):
        return problems + ["sets must be a list"]
    ids = [s.get("id") for s in sets if isinstance(s, dict)]
    if sorted(ids) != sorted(SET_IDS):
        problems.append(f"sets must be exactly {', '.join(SET_IDS)}")
    names = []
    for model_set in sets:
        if not isinstance(model_set, dict):
            problems.append("every set must be an object")
            continue
        label = model_set.get("id")
        if model_set.get("display_name") not in DISPLAY_NAMES:
            problems.append(f"{label}: display_name must be one of {', '.join(DISPLAY_NAMES)}")
        for field in ("description", "licence"):
            if not isinstance(model_set.get(field), str) or not model_set[field]:
                problems.append(f"{label}: {field} is missing")
        used_by = model_set.get("used_by")
        if not isinstance(used_by, list) or not used_by or any(job not in JOBS for job in used_by):
            problems.append(f"{label}: used_by must list jobs from {', '.join(JOBS)}")
        files = model_set.get("files")
        if not isinstance(files, list) or not files:
            problems.append(f"{label}: no files")
            continue
        for entry in files:
            name = entry.get("name") if isinstance(entry, dict) else None
            if not isinstance(name, str) or not SAFE_NAME.match(name):
                problems.append(f"{label}: invalid file name {name!r}")
                continue
            names.append(name)
            expected_url = f"https://huggingface.co/{repository}/resolve/{commit}/{name}"
            if entry.get("url") != expected_url:
                problems.append(f"{name}: url must be pinned to the commit ({expected_url})")
            size = entry.get("size")
            if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
                problems.append(f"{name}: size must be a positive integer")
            if not isinstance(entry.get("sha256"), str) or not SHA256.match(entry["sha256"]):
                problems.append(f"{name}: sha256 must be 64 lower-case hexadecimal digits")
    if len(names) != len(set(names)):
        problems.append("a file name appears in more than one set")
    return problems


def load_manifest(path: pathlib.Path) -> dict:
    try:
        manifest = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise FetchError(f"cannot read {path}: {error}") from error
    problems = validate(manifest)
    if problems:
        raise FetchError(f"{path} is incomplete: " + "; ".join(problems))
    return manifest


# --- Models folder ------------------------------------------------------------------------------------------------------


def absolute_env(name: str) -> pathlib.Path | None:
    value = os.environ.get(name, "")
    path = pathlib.Path(value)
    return path if value and path.is_absolute() else None


def default_models_dir() -> pathlib.Path:
    """Sideman's models folder for this user (plan §8.9), as the engine resolves it."""
    override = os.environ.get("SIDEMAN_MODELS_DIR", "")
    if override:
        if not pathlib.Path(override).is_absolute():
            raise FetchError("SIDEMAN_MODELS_DIR must be an absolute path")
        return pathlib.Path(override)
    system = platform.system()
    if system == "Darwin":
        home = absolute_env("HOME")
        if home is None:
            raise FetchError("HOME is not set to an absolute path")
        return home / "Library" / "Application Support" / "Sideman" / "Models"
    if system == "Windows":
        local = absolute_env("LOCALAPPDATA")
        if local is None:
            raise FetchError("LOCALAPPDATA is not set to an absolute path")
        return local / "Sideman" / "Models"
    data_home = absolute_env("XDG_DATA_HOME")
    if data_home is None:
        home = absolute_env("HOME")
        if home is None:
            raise FetchError("HOME is not set to an absolute path")
        data_home = home / ".local" / "share"
    return data_home / "sideman" / "models"


def prepare_folder(folder: pathlib.Path) -> None:
    folder.mkdir(parents=True, exist_ok=True)
    if platform.system() == "Darwin" and shutil.which("tmutil"):
        # Models are re-downloadable and large; keep them out of Time Machine (plan §8.9).
        subprocess.run(["tmutil", "addexclusion", str(folder)], capture_output=True, check=False)


# --- Download -----------------------------------------------------------------------------------------------------------


def sha256_of(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        while block := stream.read(CHUNK):
            digest.update(block)
    return digest.hexdigest()


def human(size: float) -> str:
    """Decimal units, as file managers show them."""
    if size < 1000:
        return f"{size:.0f} B"
    for unit in ("KB", "MB"):
        size /= 1000
        if size < 1000:
            return f"{size:.1f} {unit}"
    return f"{size / 1000:.2f} GB"


def download_part(entry: dict, part: pathlib.Path) -> None:
    """Appends the missing bytes of `entry` to `part`, resuming from its current size."""
    have = part.stat().st_size if part.exists() else 0
    if have > entry["size"]:
        part.unlink()
        have = 0
    if have == entry["size"]:
        return
    headers = {"User-Agent": USER_AGENT}
    if have:
        headers["Range"] = f"bytes={have}-"
    request = urllib.request.Request(entry["url"], headers=headers)
    with urllib.request.urlopen(request, timeout=TIMEOUT_S) as response:
        if have and response.status != 206:
            have = 0  # the server ignored the range: start over
        mode = "ab" if have else "wb"
        started, last_report, received = time.monotonic(), 0.0, 0
        with part.open(mode) as stream:
            while block := response.read(CHUNK):
                stream.write(block)
                received += len(block)
                now = time.monotonic()
                if now - last_report >= PROGRESS_INTERVAL_S:
                    done = have + received
                    rate = received / max(now - started, 1e-6)
                    print(f"  {entry['name']}: {human(done)} of {human(entry['size'])} "
                          f"({100 * done / entry['size']:.0f} %, {human(rate)}/s)", flush=True)
                    last_report = now


def fetch_file(entry: dict, folder: pathlib.Path) -> None:
    """Downloads `entry` (resuming its .part file), verifies it and renames it to its final name."""
    target = folder / entry["name"]
    part = folder / (entry["name"] + ".part")
    for attempt in range(1, ATTEMPTS + 1):
        try:
            download_part(entry, part)
            break
        except (urllib.error.URLError, OSError, TimeoutError) as error:
            if attempt == ATTEMPTS:
                raise FetchError(f"{entry['name']}: download failed after {ATTEMPTS} attempts ({error})") from error
            wait = 2 ** attempt
            print(f"  {entry['name']}: {error}; resuming in {wait} s", flush=True)
            time.sleep(wait)
    if part.stat().st_size != entry["size"]:
        raise FetchError(f"{entry['name']}: downloaded {part.stat().st_size} bytes, expected {entry['size']}")
    if sha256_of(part) != entry["sha256"]:
        part.unlink()
        raise FetchError(f"{entry['name']}: SHA-256 does not match the manifest; the partial file was removed")
    os.replace(part, target)


def remaining_bytes(entries: list[dict], folder: pathlib.Path) -> int:
    """Bytes still to download for `entries`, counting what their .part files already hold."""
    total = 0
    for entry in entries:
        part = folder / (entry["name"] + ".part")
        held = part.stat().st_size if part.is_file() else 0
        total += entry["size"] - (held if held <= entry["size"] else 0)
    return total


def fetch(manifest: dict, set_ids: list[str], folder: pathlib.Path) -> None:
    sets = {s["id"]: s for s in manifest["sets"]}
    unknown = [s for s in set_ids if s not in sets]
    if unknown:
        raise FetchError(f"unknown set(s): {', '.join(unknown)} (see --list)")
    entries = [entry for set_id in dict.fromkeys(set_ids) for entry in sets[set_id]["files"]]
    prepare_folder(folder)
    print(f"fetch_models: {len(entries)} file(s) in {folder}", flush=True)
    pending = []
    for entry in entries:
        target = folder / entry["name"]
        if target.exists():
            if target.is_file() and target.stat().st_size == entry["size"] and sha256_of(target) == entry["sha256"]:
                print(f"  {entry['name']}: present, SHA-256 verified", flush=True)
                continue
            target.unlink()
            print(f"  {entry['name']}: present but damaged; downloading it again", flush=True)
        pending.append(entry)
    needed = remaining_bytes(pending, folder)
    free = shutil.disk_usage(folder).free
    if needed + FREE_SPACE_MARGIN > free:
        raise FetchError(f"not enough disk space in {folder}: {human(free)} free, {human(needed)} needed")
    if pending:
        print(f"fetch_models: downloading {len(pending)} file(s), {human(needed)}", flush=True)
    for entry in pending:
        fetch_file(entry, folder)
        print(f"  {entry['name']}: downloaded, SHA-256 verified", flush=True)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--manifest", type=pathlib.Path, default=DEFAULT_MANIFEST, help="manifest file")
    parser.add_argument("--dir", type=pathlib.Path, help="target folder (default: Sideman's models folder)")
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--set", dest="sets", action="append", metavar="ID", help="model set to download (repeatable)")
    action.add_argument("--list", action="store_true", help="list the model sets")
    action.add_argument("--validate", action="store_true", help="check the manifest only")
    args = parser.parse_args(argv)

    try:
        manifest = load_manifest(args.manifest)
        if args.validate:
            files = sum(len(s["files"]) for s in manifest["sets"])
            print(f"fetch_models: manifest valid ({len(manifest['sets'])} sets, {files} files, commit {manifest['commit']})")
            return 0
        if args.list:
            for model_set in manifest["sets"]:
                size = sum(f["size"] for f in model_set["files"])
                print(f"{model_set['id']:22} {model_set['display_name']:17} {human(size):>9}  {model_set['description']}")
            return 0
        folder = args.dir.resolve() if args.dir else default_models_dir()
        fetch(manifest, args.sets, folder)
    except FetchError as error:
        print(f"fetch_models: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("fetch_models: interrupted; run the same command again to resume", file=sys.stderr)
        return 130
    print("fetch_models: done")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
