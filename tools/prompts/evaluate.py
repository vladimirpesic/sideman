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

Usage:
  evaluate.py --study settings plan [--out DIR]
  evaluate.py --study settings run --engine PATH [--out DIR] [--models DIR] [--until HH:MM] [--max-runs N]
                                   [--only CONDITION ...] [--songs SONG ...]
  evaluate.py --study settings status [--out DIR]
Options:
  --out DIR        the study's folder (default: build/studies/<study>)
  --engine PATH    the sideman-engine executable (a Release build)
  --models DIR     the model files (default: SIDEMAN_MODELS_DIR or Sideman's models folder)
  --until HH:MM    start no run after this local time (the next day when the time has passed today)
  --max-runs N     stop after N runs
  --only ID ...    only these conditions
  --songs SONG ... only these songs

Exit status: 0 on success, 1 when runs failed or the engine could not be started, 2 on usage errors.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import dataclasses
import datetime
import json
import os
import pathlib
import platform
import shutil
import statistics
import subprocess
import sys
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


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--study", required=True)
    parser.add_argument("command", choices=["plan", "run", "status"])
    parser.add_argument("--out")
    parser.add_argument("--engine")
    parser.add_argument("--models")
    parser.add_argument("--until")
    parser.add_argument("--max-runs", type=int)
    parser.add_argument("--only", nargs="+")
    parser.add_argument("--songs", nargs="+")
    arguments = parser.parse_args(argv)
    try:
        study_definition = load_study(arguments.study)
        out = pathlib.Path(arguments.out) if arguments.out else ROOT / "build" / "studies" / arguments.study
        study = Study(arguments.study, out.resolve())
        if arguments.command == "plan":
            return plan_study(study_definition, study, arguments)
        if arguments.command == "status":
            return status_study(study_definition, study, arguments)
        if not arguments.engine or not pathlib.Path(arguments.engine).is_file():
            raise UsageError("run needs --engine with the sideman-engine executable")
        return run_study(arguments, study_definition, study)
    except UsageError as error:
        print(f"evaluate: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
