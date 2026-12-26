#!/usr/bin/env python3
"""Run Sideman's prompt studies through the real sound engine (plan §6.6, §6.11; tasks P5.6, P5.7; ADR-060).

The settings study (`--study settings`, tools/prompts/studies/settings.json) generates, for fixture songs and parts,
takes that differ from a baseline in one setting each (guidance, key, suffix, length, phrasing, shape, quality, and
without a song the arranger's temperature, negative prompt and description rewrite). Each part is played over its
song without the part's own stem, with the shipped template for the song's family as the baseline description. Takes of
one song and part share a seed, so the takes of two conditions differ only in the setting.

The engine is started with --study in folders below the output folder (its cache keeps the songs and their analyses),
with the developer's model files. Finished runs are appended to runs.jsonl and their takes copied to takes/, so a run
that stops (--until, --max-runs, an interrupt or a failure) continues where it stopped. Runs go in priority order, so
the most important factors are complete first.

`report` measures every finished run once (measures.json: dominance, alignment, tempo and time from the records; the
takes' onsets against the 16th-note grid, rhythm likeness of two takes, and with --engine the key estimator on the
pitched takes and the share of their written-out notes in each key's scale) and writes report.md and report.json: one row per condition, compared with the run that differs only in
its setting. `listen` serves a blind A/B page on this computer (pairs drawn once into listen-plan.json, each take
played over its song) and keeps the answers in ratings.json, which the report counts.

Usage:
  evaluate.py --study settings plan [--out DIR]
  evaluate.py --study settings run --engine PATH [--out DIR] [--models DIR] [--until HH:MM] [--max-runs N]
                                   [--only CONDITION ...] [--songs SONG ...]
  evaluate.py --study settings status [--out DIR]
  evaluate.py --study settings report [--out DIR] [--engine PATH]
  evaluate.py --study settings listen [--out DIR] [--pairs N] [--port PORT]
Options:
  --out DIR        the study's folder (default: build/studies/<study>)
  --engine PATH    the sideman-engine executable (a Release build)
  --models DIR     the model files (default: SIDEMAN_MODELS_DIR or Sideman's models folder)
  --until HH:MM    start no run after this local time (the next day when the time has passed today)
  --max-runs N     stop after N runs
  --only ID ...    only these conditions
  --songs SONG ... only these songs
  --pairs N        the listening page's pairs of takes (default 60: the owner rates 120 takes)
  --port PORT      the listening page's local port (default 8765)

Exit status: 0 on success, 1 when runs failed or the engine could not be started, 2 on usage errors.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import array
import dataclasses
import datetime
import http.server
import json
import math
import os
import pathlib
import platform
import random
import shutil
import statistics
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
import uuid
import wave

ROOT = pathlib.Path(__file__).resolve().parents[2]
STUDIES = pathlib.Path(__file__).resolve().parent / "studies"
FIXTURES = ROOT / "fixtures" / "songs"
TEMPLATES = ROOT / "engine" / "prompts" / "templates.json"
ENGINE_PROTOCOL = 1
SHARPS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
NATURALS = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
# Errors after which every later run would fail too: the study stops and says why.
FATAL_ERRORS = {"model_missing"}
STARTUP_SECONDS = 60.0
POLL_MS = 20000
NAMESPACE = uuid.UUID("6f1d3c2a-5b4e-4f7d-9a8c-1e2d3f4a5b6c")  # stable song folders per study, song and part


class UsageError(Exception):
    """The command line or the study definition is not usable."""


class EngineError(Exception):
    """The engine could not be started or stopped answering."""


# --- the study ---------------------------------------------------------------------------------------------------


@dataclasses.dataclass(frozen=True)
class Run:
    """One audio.generate job of a study: a condition for one song and part."""

    id: str  # condition/song/track
    condition: str
    priority: int
    song: str
    track: str
    mode: str  # lego or text_then_extract
    caption: str
    params: dict  # audio.generate params without song_path and analysis_id
    takes: int


def load_study(name: str) -> dict:
    path = STUDIES / f"{name}.json"
    if not path.is_file():
        raise UsageError(f"no study named {name!r} in {STUDIES}")
    return json.loads(path.read_text(encoding="utf-8"))


def load_truth(song: str) -> dict:
    return json.loads((FIXTURES / song / "truth.json").read_text(encoding="utf-8"))


def transposed(keyscale: str, semitones: int) -> str:
    """("A major", 7) -> "E major", spelled with sharps."""
    tonic, mode = keyscale.split(" ")
    pitch = NATURALS[tonic[0]] + sum(1 if accidental == "#" else -1 for accidental in tonic[1:])
    return f"{SHARPS[(pitch + semitones) % 12]} {mode}"


def template_phrases(templates: list[dict], track: str, family: str) -> list[tuple[str, str]]:
    """The default chips (text, dimension) of the first shipped template for the part and the song's family, in
    caption order."""
    for template in templates:
        if template["instrument"] == track and family in template["families"]:
            chips = {chip["id"]: chip for chip in template["chips"]}
            phrases = []
            for slot in template["caption"].replace("{", " ").replace("}", " ").replace(",", " ").split():
                chip = chips.get(template["slots"].get(slot, ""))
                if chip is not None and chip.get("default_active", True):
                    phrases.append((chip["text"], chip["dimension"]))
            return phrases
    raise UsageError(f"no template for {track} in the family {family}")


def description(study: dict, condition: dict, base: list[tuple[str, str]], track: str) -> str:
    """The condition's description: the template's phrases cut or extended to its length, plus its added phrase."""
    count = int(condition.get("phrases", 6))
    texts = [text for text, _ in base]
    pool = texts + [phrase for phrase in study["extra_phrases"] if phrase not in texts]
    if count <= 3:
        # One phrase each of sound, playing and style, as a short description keeps them; a template without one of
        # them gives its next phrase instead.
        phrases = []
        for dimension in ("sound", "playing", "style"):
            phrases += [text for text, of in base if of == dimension][:1]
        phrases += [text for text in texts if text not in phrases][: count - len(phrases)]
        phrases = [text for text in texts if text in phrases]  # in the template's order
    else:
        phrases = pool[:count]
    if len(phrases) < count:
        raise UsageError(f"not enough phrases for {count} in {track}")
    added = condition.get("add")
    if added == "shape":
        phrases.append(study["shape_phrase"])
    elif added in ("negation", "positive"):
        phrases.append(study["instruments"][track][added])
    return ", ".join(phrases)


def build_runs(study: dict, songs: list[str] | None = None, only: list[str] | None = None) -> list[Run]:
    """Every run of the study, in the order they are generated (priority, then song, part and condition)."""
    templates = json.loads(TEMPLATES.read_text(encoding="utf-8"))["templates"]
    chosen_songs = [song for song in study["songs"] if not songs or song in songs]
    runs = []
    for song in chosen_songs:
        truth = load_truth(song)
        duration = max(10.0, round(float(truth["duration_s"]), 2))
        for track_index, (track, part) in enumerate(study["instruments"].items()):
            base = template_phrases(templates, track, truth["family"])
            seed = int(study["seed"]) + (study["songs"].index(song) * 100) + (track_index * 10)
            for condition in study["conditions"]:
                if only and condition["id"] not in only:
                    continue
                if condition.get("pitched_only") and not part["pitched"]:
                    continue
                mode = condition["mode"]
                if mode == "text_then_extract" and song not in study["no_song_songs"]:
                    continue
                key = {"semitone": transposed(truth["keyscale"], 1), "fifth": transposed(truth["keyscale"], 7),
                       "none": None}.get(condition.get("key"), truth["keyscale"])
                takes = int(condition.get("takes", 1))
                params = {
                    "mode": mode,
                    "track": track,
                    "caption": description(study, condition, base, track),
                    "duration_s": duration,
                    "bpm": truth["bpm"],
                    "time_signature": truth["time_signature"],
                    "keyscale": key,
                    "quality": condition.get("quality", study["quality"]),
                    "seed": seed,
                    "takes": takes,
                }
                settings = dict(condition.get("study", {}))
                if condition.get("negative_prompt"):
                    settings["lm_negative_prompt"] = part["negative_prompt"]
                if condition.get("dominance"):
                    settings["dominance_steps"] = int(study["dominance_steps"])
                if settings:
                    params["study"] = settings
                runs.append(Run(id=f"{condition['id']}/{song}/{track}", condition=condition["id"],
                                priority=int(condition["priority"]), song=song, track=track, mode=mode,
                                caption=params["caption"], params=params, takes=takes))
    order = {condition["id"]: position for position, condition in enumerate(study["conditions"])}
    return sorted(runs, key=lambda run: (run.priority, chosen_songs.index(run.song),
                                         list(study["instruments"]).index(run.track), order[run.condition]))


# --- songs -------------------------------------------------------------------------------------------------------


def mix_without(song: str, track: str) -> tuple[bytes, int]:
    """The song's stems except the part's own, mixed to 16-bit mono (scaled down only if it would clip)."""
    stems = sorted(path for path in (FIXTURES / song / "stems").glob("*.wav") if path.stem != track)
    if not stems:
        raise UsageError(f"{song} has no stems besides {track}")
    total: list[int] = []
    rate = 0
    for path in stems:
        with wave.open(str(path), "rb") as stem:
            if stem.getnchannels() != 1 or stem.getsampwidth() != 2:
                raise UsageError(f"{path} is not 16-bit mono")
            rate = stem.getframerate()
            frames = stem.readframes(stem.getnframes())
        samples = memoryview(frames).cast("h")
        if len(total) < len(samples):
            total.extend([0] * (len(samples) - len(total)))
        for index, sample in enumerate(samples):
            total[index] += sample
    peak = max((abs(sample) for sample in total), default=0)
    scale = 32767.0 / peak if peak > 32767 else 1.0
    data = bytearray()
    for sample in total:
        data += int(round(sample * scale)).to_bytes(2, "little", signed=True)
    return bytes(data), rate


def write_wav(path: pathlib.Path, data: bytes, rate: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        out.writeframes(data)


# --- the engine --------------------------------------------------------------------------------------------------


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


def storage_environment(root: pathlib.Path) -> tuple[dict[str, str], pathlib.Path, pathlib.Path]:
    """Variables that move Sideman's storage folders below `root`; the app data and cache folders that result."""
    system = platform.system()
    if system == "Windows":
        local = root / "LocalAppData"
        return {"LOCALAPPDATA": str(local)}, local / "Sideman", local / "Sideman" / "Cache"
    if system == "Darwin":
        home = root / "home"
        return ({"HOME": str(home)}, home / "Library" / "Application Support" / "Sideman",
                home / "Library" / "Caches" / "Sideman")
    data, cache = root / "data", root / "cache"
    return {"XDG_DATA_HOME": str(data), "XDG_CACHE_HOME": str(cache)}, data / "sideman", cache / "sideman"


class Engine:
    """A sound engine started with --study in the study's own storage folders."""

    def __init__(self, executable: pathlib.Path, root: pathlib.Path, models: pathlib.Path, log) -> None:
        self.executable = executable
        self.models = models
        self.variables, self.app_data, self.cache = storage_environment(root)
        self.log = log
        self.process: subprocess.Popen | None = None
        self.port = 0
        self.token = ""

    def start(self) -> None:
        discovery_file = self.app_data / "engine" / f"engine-p{ENGINE_PROTOCOL}.json"
        environment = dict(os.environ, **self.variables, SIDEMAN_MODELS_DIR=str(self.models))
        self.app_data.mkdir(parents=True, exist_ok=True)
        engine_log = (self.app_data.parent / "engine-stderr.log").open("ab")
        self.process = subprocess.Popen([str(self.executable), "--study", "--idle-timeout", "86400"],
                                        env=environment, stdin=subprocess.DEVNULL, stdout=engine_log,
                                        stderr=engine_log)
        deadline = time.monotonic() + STARTUP_SECONDS
        while time.monotonic() < deadline:
            if self.process.poll() is not None:
                raise EngineError(f"the engine exited with code {self.process.returncode} while starting")
            try:
                discovery = json.loads(discovery_file.read_text(encoding="utf-8"))
                self.port, self.token = int(discovery["port"]), str(discovery["token"])
                self.request("GET", "/v1/health")
                self.log(f"engine started (port {self.port})")
                return
            except (OSError, ValueError, KeyError, EngineError):
                time.sleep(0.5)
        raise EngineError("the engine did not become healthy within a minute")

    def alive(self) -> bool:
        return self.process is not None and self.process.poll() is None

    def request(self, method: str, path: str, body: dict | None = None, timeout: float = 60.0) -> dict:
        data = json.dumps(body).encode("utf-8") if body is not None else None
        request = urllib.request.Request(f"http://127.0.0.1:{self.port}{path}", data=data, method=method,
                                         headers={"Authorization": f"Bearer {self.token}",
                                                  "Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                return json.loads(response.read().decode("utf-8"))
        except urllib.error.HTTPError as error:
            text = error.read().decode("utf-8", "replace")
            try:
                return {"http_status": error.code, **json.loads(text)}
            except ValueError:
                return {"http_status": error.code, "error": {"code": "http_error", "message": text}}
        except (urllib.error.URLError, OSError, ValueError) as error:
            raise EngineError(f"{method} {path}: {error}") from error

    def job(self, kind: str, params: dict) -> dict:
        """Submits a job and long-polls it to its end; the final status."""
        created = self.request("POST", "/v1/jobs", {"type": kind, "params": params})
        if "job_id" not in created:
            return {"state": "failed", "error": created.get("error", created)}
        job_id = created["job_id"]
        while True:
            status = self.request("GET", f"/v1/jobs/{job_id}?wait_ms={POLL_MS}", timeout=POLL_MS / 1000 + 30)
            if status.get("state") in ("succeeded", "failed", "cancelled"):
                return status
            if not self.alive():
                raise EngineError("the engine stopped during a job")

    def stop(self) -> None:
        if not self.alive():
            return
        try:
            self.request("POST", "/v1/shutdown", {}, timeout=10)
            assert self.process is not None
            self.process.wait(timeout=30)
        except (EngineError, subprocess.TimeoutExpired):
            assert self.process is not None
            self.process.kill()
            self.process.wait()


# --- running -----------------------------------------------------------------------------------------------------


def read_records(path: pathlib.Path) -> list[dict]:
    if not path.is_file():
        return []
    records = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.strip():
            records.append(json.loads(line))
    return records


def append_record(path: pathlib.Path, record: dict) -> None:
    with path.open("a", encoding="utf-8") as out:
        out.write(json.dumps(record, ensure_ascii=False) + "\n")


def deadline_from(text: str | None, now: datetime.datetime) -> datetime.datetime | None:
    """--until HH:MM as a local time: today, or tomorrow when it has passed."""
    if not text:
        return None
    try:
        hour, minute = (int(part) for part in text.split(":"))
        moment = now.replace(hour=hour, minute=minute, second=0, microsecond=0)
    except ValueError as error:
        raise UsageError("--until takes a local time like 07:30") from error
    return moment if moment > now else moment + datetime.timedelta(days=1)


class Study:
    """The study's folder: songs, analyses, records and takes."""

    def __init__(self, name: str, out: pathlib.Path) -> None:
        self.name = name
        self.out = out
        self.records = out / "runs.jsonl"
        self.failures = out / "failures.jsonl"
        self.analyses = out / "analyses.json"
        self.takes = out / "takes"
        self.journal = out / "log.txt"

    def log(self, message: str) -> None:
        line = f"{datetime.datetime.now().isoformat(timespec='seconds')} {message}"
        print(line, flush=True)
        self.out.mkdir(parents=True, exist_ok=True)
        with self.journal.open("a", encoding="utf-8") as out:
            out.write(line + "\n")

    def done(self) -> set[str]:
        return {record["id"] for record in read_records(self.records)}


def prepare_song(engine: Engine, study: Study, song: str, track: str, analyses: dict) -> tuple[str, str | None]:
    """The song without the part in the engine's cache (as the plugin writes a capture), and its analysis."""
    folder = engine.cache / "inputs" / str(uuid.uuid5(NAMESPACE, f"{study.name}/{song}/{track}"))
    path = folder / "song.wav"
    if not path.is_file():
        data, rate = mix_without(song, track)
        write_wav(path, data, rate)
    key = f"{song}/{track}"
    analysis_id = analyses.get(key)
    if analysis_id and (engine.cache / "analysis" / analysis_id / "analysis.json").is_file():
        return str(path), analysis_id
    truth = load_truth(song)
    status = engine.job("audio.analyze", {"song_path": str(path), "bpm": truth["bpm"],
                                          "time_signature": truth["time_signature"]})
    if status.get("state") != "succeeded":
        study.log(f"analysis of {key} failed: {status.get('error')}")
        return str(path), None
    analyses[key] = status["result"]["analysis_id"]
    study.analyses.write_text(json.dumps(analyses, indent=1), encoding="utf-8")
    return str(path), analyses[key]


def check_description(engine: Engine, run: Run) -> dict | None:
    """What the description check says about the run's description (recorded with the run)."""
    params = run.params
    checked = engine.request("POST", "/v1/prompts/check", {"instrument": run.track, "caption": run.caption,
                                                           "host_bpm": params["bpm"],
                                                           "time_signature": params["time_signature"]})
    return None if "http_status" in checked else checked


def execute(engine: Engine, study: Study, run: Run, analyses: dict) -> dict:
    """Generates one run and copies its takes into the study; the record to keep."""
    params = dict(run.params)
    if run.mode == "lego":
        song_path, analysis_id = prepare_song(engine, study, run.song, run.track, analyses)
        params["song_path"] = song_path
        if analysis_id:
            params["analysis_id"] = analysis_id
    started = time.monotonic()
    status = engine.job("audio.generate", params)
    record = {"id": run.id, "condition": run.condition, "song": run.song, "track": run.track, "mode": run.mode,
              "params": params, "state": status.get("state"), "seconds": round(time.monotonic() - started, 2),
              "check": check_description(engine, run)}
    if status.get("state") != "succeeded":
        record["error"] = status.get("error")
        return record
    result = status["result"]
    record["result"] = result
    files = []
    for take in result["takes"]:
        target = study.takes / run.song / run.track / f"{run.condition}-{take['seed']}.wav"
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(take["path"], target)
        files.append(str(target.relative_to(study.out)))
    record["files"] = files
    return record


def run_study(arguments: argparse.Namespace, study_definition: dict, study: Study) -> int:
    runs = build_runs(study_definition, arguments.songs, arguments.only)
    done = study.done()
    pending = [run for run in runs if run.id not in done]
    deadline = deadline_from(arguments.until, datetime.datetime.now())
    study.log(f"{len(pending)} of {len(runs)} runs to go" + (f", until {deadline:%Y-%m-%d %H:%M}" if deadline else ""))
    if not pending:
        return 0
    analyses = json.loads(study.analyses.read_text(encoding="utf-8")) if study.analyses.is_file() else {}
    engine = Engine(pathlib.Path(arguments.engine), study.out / "engine",
                    pathlib.Path(arguments.models) if arguments.models else default_models_folder(), study.log)
    failed = 0
    finished = 0
    try:
        engine.start()
        for run in pending:
            if deadline and datetime.datetime.now() >= deadline:
                study.log("stopping: --until reached")
                break
            if arguments.max_runs is not None and finished >= arguments.max_runs:
                study.log("stopping: --max-runs reached")
                break
            for attempt in (1, 2):
                try:
                    record = execute(engine, study, run, analyses)
                    break
                except EngineError as error:
                    study.log(f"{run.id}: {error}; restarting the engine (attempt {attempt})")
                    engine.stop()
                    engine.start()
                    record = {"id": run.id, "state": "failed", "error": {"code": "engine_stopped",
                                                                         "message": str(error)}}
            finished += 1
            if record.get("state") == "succeeded":
                append_record(study.records, record)
                study.log(f"{run.id}: {record['seconds']:.0f} s")
            else:
                failed += 1
                append_record(study.failures, record)
                study.log(f"{run.id}: failed: {record.get('error')}")
                if (record.get("error") or {}).get("code") in FATAL_ERRORS:
                    study.log("stopping: the engine is missing model files (tools/models/fetch_models.py fetches them)")
                    break
    except KeyboardInterrupt:
        study.log("stopping: interrupted")
    except EngineError as error:
        study.log(f"stopping: {error}")
        failed += 1
    finally:
        engine.stop()
    return 1 if failed else 0


def plan_study(study_definition: dict, study: Study, arguments: argparse.Namespace) -> int:
    runs = build_runs(study_definition, arguments.songs, arguments.only)
    done = study.done()
    by_condition: dict[str, list[Run]] = {}
    for run in runs:
        by_condition.setdefault(run.condition, []).append(run)
    print(f"{study_definition['title']}: {len(runs)} runs, {sum(run.takes for run in runs)} takes")
    for condition in study_definition["conditions"]:
        listed = by_condition.get(condition["id"], [])
        finished = sum(1 for run in listed if run.id in done)
        print(f"  p{condition['priority']} {condition['id']:18} {len(listed):3} runs  {finished:3} done  "
              f"{condition['about']}")
    return 0


def status_study(study_definition: dict, study: Study, arguments: argparse.Namespace) -> int:
    runs = build_runs(study_definition, arguments.songs, arguments.only)
    records = read_records(study.records)
    done = {record["id"] for record in records}
    seconds: dict[str, list[float]] = {}
    for record in records:
        seconds.setdefault(record["condition"], []).append(float(record["seconds"]))
    remaining = [run for run in runs if run.id not in done]
    overall = statistics.median([value for values in seconds.values() for value in values]) if seconds else None
    estimate = sum(statistics.median(seconds[run.condition]) if run.condition in seconds else (overall or 0.0)
                   for run in remaining)
    failures = read_records(study.failures)
    print(f"{len(done)} of {len(runs)} runs done, {len(failures)} failures logged, {len(remaining)} to go"
          + (f", about {estimate / 3600:.1f} h at the times measured so far" if overall else ""))
    return 0


# --- measurements and the report (P5.6) ---------------------------------------------------------------------------

# Each condition is compared with the run that differs from it only in its setting: the baseline for takes over a
# song, temperature 0.85 for takes without one, the kept description for its rewrite, Best for Draft.
REFERENCES = {"text_temp_070": "text_temp_085", "text_temp_100": "text_temp_085", "text_avoid": "text_temp_085",
              "text_keyless": "text_temp_085", "text_keyless_cot": "text_keyless", "quality_draft": "quality_best"}
ONSET_HOP_SECONDS = 0.01
GRID_DIVISION = 4  # 16th notes


def reference_of(condition: str) -> str | None:
    """The condition a condition is compared with; None for the references themselves."""
    if condition in REFERENCES:
        return REFERENCES[condition]
    if condition in ("base", "text_temp_085", "quality_best") or condition.startswith("text_"):
        return None
    return "base"


def read_wav_mono(path: pathlib.Path) -> tuple[int, list[float]]:
    """A WAV file (16- or 24-bit PCM, 32-bit float, plain or extensible) as mono samples from -1 to 1."""
    data = path.read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise UsageError(f"{path} is not a WAV file")
    position, fmt, samples = 12, None, None
    while position + 8 <= len(data):
        chunk, size = data[position:position + 4], int.from_bytes(data[position + 4:position + 8], "little")
        body = data[position + 8:position + 8 + size]
        if chunk == b"fmt ":
            tag, channels, rate = (int.from_bytes(body[0:2], "little"), int.from_bytes(body[2:4], "little"),
                                   int.from_bytes(body[4:8], "little"))
            bits = int.from_bytes(body[14:16], "little")
            if tag == 0xFFFE and len(body) >= 26:
                tag = int.from_bytes(body[24:26], "little")
            fmt = (tag, channels, rate, bits)
        elif chunk == b"data":
            samples = body
        position += 8 + size + (size & 1)
    if fmt is None or samples is None:
        raise UsageError(f"{path} has no format or no samples")
    tag, channels, rate, bits = fmt
    if tag == 3 and bits == 32:
        values = array.array("f")
        values.frombytes(samples[:len(samples) - len(samples) % 4])
    elif tag == 1 and bits == 16:
        values = array.array("h")
        values.frombytes(samples[:len(samples) - len(samples) % 2])
        values = array.array("f", (value / 32768.0 for value in values))
    elif tag == 1 and bits == 24:
        count = len(samples) // 3
        values = array.array("f", (int.from_bytes(samples[i * 3:i * 3 + 3], "little", signed=True) / 8388608.0
                                   for i in range(count)))
    else:
        raise UsageError(f"{path}: format {tag} with {bits} bits is not read")
    if channels == 1:
        return rate, list(values)
    if channels == 2:
        return rate, [(left + right) * 0.5 for left, right in zip(values[0::2], values[1::2])]
    frames = len(values) // channels
    return rate, [sum(values[frame * channels:(frame + 1) * channels]) / channels for frame in range(frames)]


def onset_times(samples: list[float], rate: int) -> list[float]:
    """Onsets from the rise of the energy envelope (10 ms hops): peaks of the positive change in level, at least 3 dB
    and above the local average, 50 ms apart."""
    hop = max(1, int(rate * ONSET_HOP_SECONDS))
    levels = []
    for start in range(0, len(samples) - hop + 1, hop):
        energy = sum(value * value for value in samples[start:start + hop]) / hop
        levels.append(10.0 * math.log10(energy + 1e-10))
    rise = [0.0] + [max(0.0, levels[i] - levels[i - 1]) for i in range(1, len(levels))]
    onsets: list[float] = []
    window = 50
    for i, value in enumerate(rise):
        if value < 3.0 or levels[i] < -60.0:
            continue
        neighbourhood = rise[max(0, i - 3):i + 4]
        if value < max(neighbourhood):
            continue
        local = rise[max(0, i - window):i + window + 1]
        if value < statistics.fmean(local) + statistics.pstdev(local):
            continue
        at = i * hop / rate
        if onsets and at - onsets[-1] < 0.05:
            continue
        onsets.append(at)
    return onsets


def grid_deviation_ms(onsets: list[float], bpm: float) -> float | None:
    """The median distance of the onsets from the nearest 16th note of the song's grid, in milliseconds."""
    if not onsets or bpm <= 0:
        return None
    period = 60.0 / bpm / GRID_DIVISION
    return 1000.0 * statistics.median(min(onset % period, period - onset % period) for onset in onsets)


def pattern_similarity(first: list[float], second: list[float], bpm: float) -> float | None:
    """How alike two takes' rhythms are: the share of 16th-note positions with an onset in either take that have one
    in both (1: the same pattern)."""
    if bpm <= 0 or (not first and not second):
        return None
    period = 60.0 / bpm / GRID_DIVISION
    a = {round(onset / period) for onset in first}
    b = {round(onset / period) for onset in second}
    return len(a & b) / len(a | b)


def scale_of(keyscale: str | None) -> frozenset[int] | None:
    """The pitch classes of a key's scale (natural minor), so that relative keys compare equal."""
    if not keyscale or " " not in keyscale:
        return None
    tonic, mode = keyscale.split(" ", 1)
    if tonic[0] not in NATURALS:
        return None
    pitch = NATURALS[tonic[0]] + sum(1 if accidental == "#" else -1 for accidental in tonic[1:] if accidental in "#b")
    steps = [0, 2, 4, 5, 7, 9, 11] if mode == "major" else [0, 2, 3, 5, 7, 8, 10]
    return frozenset((pitch + step) % 12 for step in steps)


def best_key(executable: pathlib.Path, take: pathlib.Path) -> str | None:
    """The key estimator's best key for a take, even when it is unsure (plan §8.11)."""
    try:
        result = subprocess.run([str(executable), "--estimate-key", str(take)], capture_output=True, text=True,
                                timeout=120, check=False)
        estimate = json.loads(result.stdout)
    except (OSError, subprocess.TimeoutExpired, ValueError):
        return None
    if estimate.get("keyscale"):
        return estimate["keyscale"]
    segments = estimate.get("segments") or []
    return max(segments, key=lambda segment: segment.get("end_s", 0) - segment.get("start_s", 0)).get("keyscale") \
        if segments else None


def measure(record: dict, study: Study, executable: pathlib.Path | None) -> dict:
    """The measurements of one run: from its record, and from its takes' audio."""
    result = record.get("result", {})
    takes = result.get("takes", [])
    bpm = float(record["params"]["bpm"])
    timings = result.get("timings", {})
    # Time per take: the job's time without the study's own measuring of dominance.
    seconds = timings["total"] - timings.get("measuring", 0.0) if "total" in timings else record.get("seconds")
    # Dominance is measured only where the condition asks for it; takes without it report null.
    dominance = [value for value in result.get("study", {}).get("dominance") or [] if value is not None]
    measured: dict = {"seconds": seconds,
                      "hints": len((record.get("check") or {}).get("hints", [])),
                      "dominance": statistics.fmean(dominance) if dominance else None}
    if takes:
        first = takes[0]
        if first.get("measured_offset_s") is not None:
            measured["offset_ms"] = abs(1000.0 * first["measured_offset_s"])
            measured["alignment_strength"] = first.get("alignment_strength")
        if first.get("measured_bpm"):
            measured["tempo_error_pct"] = 100.0 * abs(first["measured_bpm"] - bpm) / bpm
    onsets = []
    for file in record.get("files", []):
        rate, samples = read_wav_mono(study.out / file)
        onsets.append(onset_times(samples, rate))
    if onsets:
        measured["onsets"] = [[round(onset, 3) for onset in take] for take in onsets]
        measured["grid_ms"] = grid_deviation_ms(onsets[0], bpm)
        if len(onsets) > 1:
            measured["seed_similarity"] = pattern_similarity(onsets[0], onsets[1], bpm)
    if executable is not None and record.get("files") and record["track"] != "drums":
        measured["key"] = best_key(executable, study.out / record["files"][0])
    return measured


def in_scale_share(notes: list[dict], keyscale: str | None) -> float | None:
    """The share of the notes' time on pitches of the key's scale."""
    scale = scale_of(keyscale)
    lengths = [(note["pitch"] % 12, max(0.0, note["end_s"] - note["start_s"])) for note in notes]
    total = sum(length for _, length in lengths)
    if scale is None or total <= 0:
        return None
    return sum(length for pitch, length in lengths if pitch in scale) / total


def add_note_measures(study: Study, records: list[dict], measures: dict[str, dict], executable: pathlib.Path,
                      save) -> None:
    """For the pitched takes: their notes written out by an engine of the report's own, and the share of the notes'
    time in the scale of the song's key and of the key asked for."""
    pending = [record for record in records
               if record.get("state") == "succeeded" and record.get("files") and record["track"] != "drums"
               and record["id"] in measures and "notes_in_song_key" not in measures[record["id"]]]
    if not pending:
        return
    # The report's own messages stay out of the study's journal, which a running study writes.
    engine = Engine(executable, study.out / "report-engine", default_models_folder(),
                    lambda message: print(message, flush=True))
    engine.start()
    try:
        for record in pending:
            folder = engine.cache / "inputs" / str(uuid.uuid5(NAMESPACE, record["id"]))
            folder.mkdir(parents=True, exist_ok=True)
            take = folder / "take.wav"
            shutil.copyfile(study.out / record["files"][0], take)
            params = record["params"]
            status = engine.job("audio.transcribe", {"take_path": str(take), "take_id": str(uuid.uuid4()),
                                                     "instrument": record["track"], "bpm": params["bpm"],
                                                     "time_signature": params["time_signature"], "start_bar": 1,
                                                     "start_beat_offset": 0.0, "keyscale": None})
            if status.get("state") != "succeeded":
                print(f"notes of {record['id']} failed: {status.get('error')}", flush=True)
                continue
            played = json.loads(pathlib.Path(status["result"]["notes_path"]).read_text(encoding="utf-8"))["played"]
            truth = load_truth(record["song"])
            measures[record["id"]]["notes_in_song_key"] = in_scale_share(played, truth["keyscale"])
            measures[record["id"]]["notes_in_asked_key"] = in_scale_share(played, params.get("keyscale"))
            save()
    finally:
        engine.stop()


def load_measures(study: Study, records: list[dict], executable: pathlib.Path | None) -> dict[str, dict]:
    """The measurements of every run, measured once and kept in measures.json."""
    path = study.out / "measures.json"
    measures = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}

    def save() -> None:
        path.write_text(json.dumps(measures, indent=1), encoding="utf-8")

    for record in records:
        if record.get("state") == "succeeded" and record["id"] not in measures:
            measures[record["id"]] = measure(record, study, executable)
            save()
    if executable is not None:
        add_note_measures(study, records, measures, executable, save)
    return measures


def median_of(values: list) -> float | None:
    present = [value for value in values if value is not None]
    return statistics.median(present) if present else None


def summary(records: list[dict], measures: dict[str, dict], truths: dict[str, dict]) -> list[dict]:
    """One row per condition: medians of its measurements, and of their change from its reference run."""
    by_id = {record["id"]: record for record in records if record.get("state") == "succeeded"}
    conditions: dict[str, list[dict]] = {}
    for record in by_id.values():
        conditions.setdefault(record["condition"], []).append(record)
    rows = []
    for condition, members in conditions.items():
        reference = reference_of(condition)
        row: dict = {"condition": condition, "reference": reference, "runs": len(members)}
        for name in ("dominance", "offset_ms", "alignment_strength", "grid_ms", "tempo_error_pct", "seconds",
                     "hints", "seed_similarity", "notes_in_song_key", "notes_in_asked_key"):
            row[name] = median_of([measures.get(record["id"], {}).get(name) for record in members])
            if reference:
                changes = []
                for record in members:
                    other = by_id.get(f"{reference}/{record['song']}/{record['track']}")
                    mine = measures.get(record["id"], {}).get(name)
                    theirs = measures.get(other["id"], {}).get(name) if other else None
                    if mine is not None and theirs is not None:
                        changes.append(mine - theirs)
                row[f"{name}_change"] = median_of(changes)
        keys = [(measures.get(record["id"], {}).get("key"), record) for record in members
                if measures.get(record["id"], {}).get("key")]
        if keys:
            # In the scale of the song's key, or of the key asked for (relative keys count as the same).
            row["key_of_song"] = sum(1 for key, record in keys
                                     if scale_of(key) == scale_of(truths[record["song"]]["keyscale"])) / len(keys)
            row["key_requested"] = sum(1 for key, record in keys
                                       if scale_of(key) == scale_of(record["params"].get("keyscale"))) / len(keys)
        if condition == "quality_draft":
            similar = []
            for record in members:
                other = by_id.get(f"quality_best/{record['song']}/{record['track']}")
                mine = measures.get(record["id"], {}).get("onsets")
                theirs = measures.get(other["id"], {}).get("onsets") if other else None
                if mine and theirs:
                    similar.append(pattern_similarity(mine[0], theirs[0], float(record["params"]["bpm"])))
            row["same_performance"] = median_of(similar)
        rows.append(row)
    order = {condition: position for position, condition in enumerate(sorted(conditions))}
    return sorted(rows, key=lambda row: order[row["condition"]])


def rating_shares(ratings: dict, condition: str, question: str) -> tuple[float, float, int] | None:
    """For a condition's rated pairs: the share where the condition's take was preferred, the share where its
    reference's was, and how many were rated."""
    answers = [rating[question] for rating in ratings.get("pairs", {}).values()
               if rating.get("condition") == condition and rating.get(question)]
    if not answers:
        return None
    return (sum(1 for answer in answers if answer == "condition") / len(answers),
            sum(1 for answer in answers if answer == "reference") / len(answers), len(answers))


def format_cell(value, digits: int = 2, percent: bool = False) -> str:
    if value is None:
        return "–"
    if percent:
        return f"{100.0 * value:.0f} %"
    return f"{value:.{digits}f}"


def report_markdown(study_definition: dict, rows: list[dict], ratings: dict, runs_done: int, runs_total: int) -> str:
    """The study's report: one row per condition, each measurement with its change from the reference run."""
    abouts = {condition["id"]: condition.get("about", "") for condition in study_definition["conditions"]}
    lines = [f"# {study_definition['title']}: measurements", "",
             f"{runs_done} of {runs_total} runs. Medians over the condition's runs; Δ is the median change from the "
             "reference run of the same song and part (the same seed). Dominance: the part's share of the extracted "
             "energy (higher is more of the asked part). Grid: the onsets' distance from the 16th-note grid. Offset: "
             "the measured misalignment before locking. Seconds: the time per take (without the study's measuring). Key: "
             "the share of pitched takes whose estimated key has the scale of the song's key, and of the one asked "
             "for (relative keys count as the same). Notes in key: the share of the pitched takes' note time on the "
             "scale of the song's key and of the one asked for (from their written-out notes). Ratings: the share of rated pairs where the condition's take was "
             "preferred, then the reference's.", "",
             "| Condition | Against | Runs | Dominance (Δ) | Grid ms (Δ) | Offset ms | Tempo % | Seconds (Δ) | Key song "
             "/ asked | Notes in key song / asked | Rhythm alike | Fits song | Follows description |",
             "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for row in rows:
        alike = row.get("same_performance", row.get("seed_similarity"))
        fits = rating_shares(ratings, row["condition"], "fits")
        follows = rating_shares(ratings, row["condition"], "follows")
        key = (f"{format_cell(row.get('key_of_song'), percent=True)} / "
               f"{format_cell(row.get('key_requested'), percent=True)}") if "key_of_song" in row else "–"
        lines.append(
            f"| {row['condition']} | {row['reference'] or '–'} | {row['runs']} | "
            f"{format_cell(row['dominance'])} ({format_cell(row.get('dominance_change'))}) | "
            f"{format_cell(row['grid_ms'], 1)} ({format_cell(row.get('grid_ms_change'), 1)}) | "
            f"{format_cell(row['offset_ms'], 1)} | {format_cell(row['tempo_error_pct'], 2)} | "
            f"{format_cell(row['seconds'], 0)} ({format_cell(row.get('seconds_change'), 0)}) | {key} | "
            f"{format_cell(row.get('notes_in_song_key'), percent=True)} / "
            f"{format_cell(row.get('notes_in_asked_key'), percent=True)} | "
            f"{format_cell(alike)} | "
            f"{f'{format_cell(fits[0], percent=True)} / {format_cell(fits[1], percent=True)} ({fits[2]})' if fits else '–'} | "
            f"{f'{format_cell(follows[0], percent=True)} / {format_cell(follows[1], percent=True)} ({follows[2]})' if follows else '–'} |")
    lines += ["", "## Conditions", ""]
    lines += [f"- **{row['condition']}**: {abouts.get(row['condition'], '')}" for row in rows]
    return "\n".join(lines) + "\n"


def report_study(study_definition: dict, study: Study, arguments: argparse.Namespace) -> int:
    records = read_records(study.records)
    if not records:
        raise UsageError(f"no runs in {study.records}")
    executable = pathlib.Path(arguments.engine) if arguments.engine else None
    if executable is not None and not executable.is_file():
        raise UsageError(f"no engine at {executable}")
    measures = load_measures(study, records, executable)
    truths = {song: load_truth(song) for song in study_definition["songs"]}
    rows = summary(records, measures, truths)
    ratings_path = study.out / "ratings.json"
    ratings = json.loads(ratings_path.read_text(encoding="utf-8")) if ratings_path.is_file() else {}
    text = report_markdown(study_definition, rows, ratings, len(study.done()), len(build_runs(study_definition)))
    (study.out / "report.md").write_text(text, encoding="utf-8")
    (study.out / "report.json").write_text(json.dumps(rows, indent=1), encoding="utf-8")
    print(f"wrote {study.out / 'report.md'}")
    return 0


# --- the listening page (P5.6: the owner's blind A/B ratings) -----------------------------------------------------


def listening_plan(records: list[dict], pairs: int, seed: int) -> list[dict]:
    """`pairs` pairs of a condition's take and its reference's for the same song and part, spread evenly over the
    conditions; which one plays as A is drawn too. The same records and seed give the same plan."""
    by_id = {record["id"]: record for record in records if record.get("state") == "succeeded" and record.get("files")}
    candidates: dict[str, list[tuple[dict, dict]]] = {}
    for record in by_id.values():
        reference = reference_of(record["condition"])
        other = by_id.get(f"{reference}/{record['song']}/{record['track']}") if reference else None
        if other is not None:
            candidates.setdefault(record["condition"], []).append((record, other))
    chooser = random.Random(seed)
    for members in candidates.values():
        members.sort(key=lambda pair: pair[0]["id"])
        chooser.shuffle(members)
    plan = []
    conditions = sorted(candidates)
    while len(plan) < pairs and any(candidates[condition] for condition in conditions):
        for condition in conditions:
            if candidates[condition] and len(plan) < pairs:
                mine, reference = candidates[condition].pop()
                plan.append({"id": f"p{len(plan) + 1:03d}", "condition": condition, "reference": reference["condition"],
                             "song": mine["song"], "track": mine["track"],
                             "a": chooser.choice(["condition", "reference"]),
                             "takes": {"condition": mine["files"][0], "reference": reference["files"][0]},
                             "captions": {"condition": mine["params"]["caption"],
                                          "reference": reference["params"]["caption"]},
                             "song_path": mine["params"].get("song_path")})
    chooser.shuffle(plan)
    return plan


LISTEN_PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>Sideman listening</title>
<style>
body{font-family:sans-serif;max-width:52rem;margin:2rem auto;background:#15151a;color:#eee;line-height:1.5}
button{font-size:1rem;padding:.5rem 1rem;margin:.2rem;border-radius:6px;border:1px solid #666;background:#2a2a33;
color:#eee;cursor:pointer}button.on{background:#6d4aff;border-color:#6d4aff}
.caption{color:#bbb;font-style:italic}fieldset{border:1px solid #444;border-radius:8px;margin:1rem 0}
</style></head><body>
<h1>Sideman listening</h1>
<p>Each pair plays two takes of the same part over the song. Listen to both, then answer. Your answers are saved as you
go; close the page at any time and come back to continue.</p>
<p id="progress"></p>
<p><button id="playA">Play A</button><button id="playB">Play B</button><button id="stop">Stop</button></p>
<p class="caption" id="captionA"></p><p class="caption" id="captionB"></p>
<fieldset><legend>Which fits the song better?</legend>
<button data-q="fits" data-a="a">A</button><button data-q="fits" data-a="same">The same</button>
<button data-q="fits" data-a="b">B</button></fieldset>
<fieldset><legend>Which follows its description better?</legend>
<button data-q="follows" data-a="a">A</button><button data-q="follows" data-a="same">The same</button>
<button data-q="follows" data-a="b">B</button></fieldset>
<p><button id="previous">Previous pair</button><button id="next">Next pair</button></p>
<script>
const pairs = __PAIRS__;
let answers = {}, index = 0, context = null, playing = [], buffers = {};
async function load(url) {
  if (!buffers[url]) {
    const data = await (await fetch(url)).arrayBuffer();
    buffers[url] = await context.decodeAudioData(data);
  }
  return buffers[url];
}
function stop() { playing.forEach(source => source.stop()); playing = []; }
async function play(which) {
  context = context || new AudioContext();
  stop();
  const pair = pairs[index];
  const [song, take] = await Promise.all([load(pair.song), load(pair[which])]);
  const at = context.currentTime + 0.1;
  for (const [buffer, level] of [[song, 0.8], [take, 1.0]]) {
    const source = context.createBufferSource(), gain = context.createGain();
    source.buffer = buffer; gain.gain.value = level;
    source.connect(gain).connect(context.destination); source.start(at); playing.push(source);
  }
}
function show() {
  const pair = pairs[index], given = answers[pair.id] || {};
  document.getElementById("progress").textContent =
    `Pair ${index + 1} of ${pairs.length} · ${Object.keys(answers).length} answered`;
  document.getElementById("captionA").textContent = "A: " + pair.captionA;
  document.getElementById("captionB").textContent = "B: " + pair.captionB;
  document.querySelectorAll("[data-q]").forEach(button =>
    button.classList.toggle("on", given[button.dataset.q] === button.dataset.a));
}
async function answer(question, value) {
  const pair = pairs[index];
  answers[pair.id] = Object.assign(answers[pair.id] || {}, {[question]: value});
  await fetch("/answers", {method: "POST", body: JSON.stringify({id: pair.id, [question]: value})});
  show();
}
document.getElementById("playA").onclick = () => play("a");
document.getElementById("playB").onclick = () => play("b");
document.getElementById("stop").onclick = stop;
document.getElementById("previous").onclick = () => { stop(); index = Math.max(0, index - 1); show(); };
document.getElementById("next").onclick = () => { stop(); index = Math.min(pairs.length - 1, index + 1); show(); };
document.querySelectorAll("[data-q]").forEach(button =>
  button.onclick = () => answer(button.dataset.q, button.dataset.a));
fetch("/answers").then(response => response.json()).then(given => {
  answers = given;
  const first = pairs.findIndex(pair => !(answers[pair.id] && answers[pair.id].fits && answers[pair.id].follows));
  index = first < 0 ? 0 : first;
  show();
});
</script></body></html>
"""


def listening_page(plan: list[dict]) -> str:
    """The page, with what it may know of each pair: the sounds by address and the two descriptions as A and B."""
    pairs = []
    for pair in plan:
        b = "reference" if pair["a"] == "condition" else "condition"
        pairs.append({"id": pair["id"], "song": f"/audio/{pair['id']}/song.wav", "a": f"/audio/{pair['id']}/a.wav",
                      "b": f"/audio/{pair['id']}/b.wav", "captionA": pair["captions"][pair["a"]],
                      "captionB": pair["captions"][b]})
    return LISTEN_PAGE.replace("__PAIRS__", json.dumps(pairs, ensure_ascii=False).replace("</", "<\\/"))


def record_answer(ratings: dict, pair: dict, posted: dict) -> dict:
    """Stores a posted answer ("a", "b" or "same") as which take was preferred: the condition's, the reference's."""
    entry = ratings.setdefault("pairs", {}).setdefault(pair["id"], {"condition": pair["condition"],
                                                                     "reference": pair["reference"]})
    for question in ("fits", "follows"):
        value = posted.get(question)
        if value == "same":
            entry[question] = "same"
        elif value in ("a", "b"):
            chosen_a = value == "a"
            entry[question] = pair["a"] if chosen_a else ("reference" if pair["a"] == "condition" else "condition")
    return ratings


def answers_for_page(ratings: dict, plan: list[dict]) -> dict:
    """The stored answers as the page shows them (A, B or the same)."""
    by_id = {pair["id"]: pair for pair in plan}
    shown = {}
    for pair_id, entry in ratings.get("pairs", {}).items():
        pair = by_id.get(pair_id)
        if pair is None:
            continue
        shown[pair_id] = {question: ("same" if entry[question] == "same" else
                                     ("a" if entry[question] == pair["a"] else "b"))
                          for question in ("fits", "follows") if question in entry}
    return shown


def listen_study(study_definition: dict, study: Study, arguments: argparse.Namespace) -> int:
    plan_path = study.out / "listen-plan.json"
    if plan_path.is_file():
        plan = json.loads(plan_path.read_text(encoding="utf-8"))
    else:
        plan = listening_plan(read_records(study.records), arguments.pairs, int(study_definition["seed"]))
        if not plan:
            raise UsageError("no pairs to listen to yet")
        plan_path.write_text(json.dumps(plan, indent=1, ensure_ascii=False), encoding="utf-8")
    ratings_path = study.out / "ratings.json"
    by_id = {pair["id"]: pair for pair in plan}
    page = listening_page(plan).encode("utf-8")
    saving = threading.Lock()  # answers arrive on the server's threads

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, format: str, *args) -> None:  # noqa: A002  (the base class's name)
            return

        def send(self, status: int, body: bytes, kind: str) -> None:
            self.send_response(status)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def ratings(self) -> dict:
            return json.loads(ratings_path.read_text(encoding="utf-8")) if ratings_path.is_file() else {}

        def do_GET(self) -> None:  # noqa: N802  (the base class's name)
            if self.path == "/":
                self.send(200, page, "text/html; charset=utf-8")
                return
            if self.path == "/answers":
                self.send(200, json.dumps(answers_for_page(self.ratings(), plan)).encode("utf-8"), "application/json")
                return
            parts = self.path.strip("/").split("/")
            pair = by_id.get(parts[1]) if len(parts) == 3 and parts[0] == "audio" else None
            if pair is None or parts[2] not in ("song.wav", "a.wav", "b.wav"):
                self.send(404, b"not found", "text/plain")
                return
            if parts[2] == "song.wav":
                file = pathlib.Path(pair["song_path"])
            else:
                own = pair["a"] if parts[2] == "a.wav" else ("reference" if pair["a"] == "condition" else "condition")
                file = study.out / pair["takes"][own]
            self.send(200, file.read_bytes(), "audio/wav")

        def do_POST(self) -> None:  # noqa: N802  (the base class's name)
            length = int(self.headers.get("Content-Length", "0"))
            try:
                posted = json.loads(self.rfile.read(length).decode("utf-8"))
            except ValueError:
                self.send(400, b"not JSON", "text/plain")
                return
            pair = by_id.get(posted.get("id", "")) if self.path == "/answers" else None
            if pair is None:
                self.send(404, b"not found", "text/plain")
                return
            with saving:
                ratings_path.write_text(json.dumps(record_answer(self.ratings(), pair, posted), indent=1),
                                        encoding="utf-8")
            self.send(200, b"{}", "application/json")

    server = http.server.ThreadingHTTPServer(("127.0.0.1", arguments.port), Handler)
    print(f"Listening page: http://127.0.0.1:{arguments.port}/ ({len(plan)} pairs; answers go to {ratings_path}). "
          "Stop with Ctrl+C.", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--study", required=True)
    parser.add_argument("command", choices=["plan", "run", "status", "report", "listen"])
    parser.add_argument("--out")
    parser.add_argument("--engine")
    parser.add_argument("--models")
    parser.add_argument("--until")
    parser.add_argument("--max-runs", type=int)
    parser.add_argument("--only", nargs="+")
    parser.add_argument("--songs", nargs="+")
    parser.add_argument("--pairs", type=int, default=60)
    parser.add_argument("--port", type=int, default=8765)
    arguments = parser.parse_args(argv)
    try:
        study_definition = load_study(arguments.study)
        out = pathlib.Path(arguments.out) if arguments.out else ROOT / "build" / "studies" / arguments.study
        study = Study(arguments.study, out.resolve())
        if arguments.command == "plan":
            return plan_study(study_definition, study, arguments)
        if arguments.command == "status":
            return status_study(study_definition, study, arguments)
        if arguments.command == "report":
            return report_study(study_definition, study, arguments)
        if arguments.command == "listen":
            return listen_study(study_definition, study, arguments)
        if not arguments.engine or not pathlib.Path(arguments.engine).is_file():
            raise UsageError("run needs --engine with the sideman-engine executable")
        return run_study(arguments, study_definition, study)
    except UsageError as error:
        print(f"evaluate: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
