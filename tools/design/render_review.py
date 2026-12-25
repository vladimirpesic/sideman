#!/usr/bin/env python3
"""Render the plugin window in the states of design/UX_SPEC.md §5 for the owner's design review (task P7.10).

Each state is one run of sideman-editor-preview (plugins/gallery) with the options that bring the window into it; the
PNGs (200 %) and an index.html that names each state go to the output folder. Every state runs in temporary folders
of its own: states that need the sound engine use the developer's models there (with the record of their checks, so
the engine does not check every file again), first-run states use empty folders. Nothing in the developer's own
Sideman folders changes. The owner approves the renders before the T7 baselines are recorded (ADR-069).

Usage: render_review.py [--build build/dev-linux] [--out build/review/states] [--only NAME ...]
Exit status: 0 when every state rendered, 1 otherwise.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import dataclasses
import html
import os
import pathlib
import subprocess
import sys
import tempfile
import time
import wave

ROOT = pathlib.Path(__file__).resolve().parents[2]
SONG = ROOT / "fixtures" / "songs" / "funk_01" / "mix.wav"
STEMS = ROOT / "fixtures" / "songs" / "funk_01" / "stems"
EDITING = ("fingerstyle electric bass, warm round tone, locked to the kick, ghost notes between the beats, a short "
           "slide into each chorus, laid-back pocket behind the beat, sparse in the verses and busier in the choruses, "
           "70s soul, live recording with a little room, simple root notes under the guitar solo, octave jumps at the "
           "end of each phrase")
AT_LIMIT = (EDITING + ", round and steady, never busy, staying under the vocal range" * 2)[:400]


@dataclasses.dataclass(frozen=True)
class State:
    name: str
    section: str  # the UX_SPEC section and state it shows
    arguments: tuple[str, ...]
    wait: int = 8  # seconds before the render
    # developer: the developer's models in folders of their own, dark theme; light: the same with the light theme;
    # fresh: empty folders with an engine; own: empty folders with an engine of their own, ended after
    # the render (a download goes on in the engine after the window closes); none: empty folders and no engine
    engine: str = "developer"


def states(short_song: pathlib.Path) -> list[State]:
    return [
        State("first-run", "§5.2 First run, engine files missing", (), engine="fresh"),
        State("download-postponed", "§5.2 Download postponed", ("--press", "Not now"), wait=6, engine="fresh"),
        State("downloading", "§5.2 Downloading", ("--press", "Download*"), wait=10, engine="own"),
        State("download-paused", "§5.2 Paused", ("--press", "Download*", "--press", "Pause"), wait=12, engine="own"),
        State("engine-stopped", "§5.1 Stopped; §5.4 Engine not ready (the built-in starting points)",
              ("--track", "Bass"), wait=4, engine="none"),
        State("new-sideman", "§5.4 No instrument chosen; §5.5 Cannot generate", ()),
        State("bass-track", "§5.4 Instrument chosen, no song; §5.5 Ready to generate", ("--track", "Bass")),
        State("waiting-for-play", "§5.3 Waiting for Play",
              ("--track", "Bass", "--press", "Listen while playing"), wait=6),
        State("analysing", "§5.3 Analysing", ("--track", "Bass", "--use", str(SONG)), wait=4),
        State("too-short", "§5.3 Too short", ("--track", "Bass", "--use", str(short_song)), wait=6),
        State("song-ready", "§5.3 Song ready", ("--track", "Bass", "--song", str(SONG))),
        State("editing", "§5.4 Editing (counter from 300 characters)",
              ("--track", "Bass", "--description", EDITING), wait=10),
        State("character-limit", "§5.4 At the character limit",
              ("--track", "Bass", "--description", AT_LIMIT), wait=10),
        State("polishing", "§5.4 Polishing", ("--track", "Bass", "--press", "Polish"), wait=14),
        State("polished-changes", "§5.4 Showing polished changes",
              ("--track", "Bass", "--press", "Polish"), wait=150),
        State("generating", "§5.5 Generating", ("--track", "Bass", "--press", "Generate"), wait=40),
        State("cancelled", "§5.5 Cancelling, then the toast",
              ("--track", "Bass", "--press", "Generate", "--press", "Cancel"), wait=14),
        State("tour", "§6.16 The tour, first step", ("--track", "Bass", "--settings", "--press", "Show the tour again"),
              wait=8),
        State("takes", "§5.6 Takes ready, selected take",
              ("--track", "Bass", "--song", str(SONG), "--takes", str(STEMS))),
        State("compare", "§5.6 Compare on",
              ("--track", "Bass", "--song", str(SONG), "--takes", str(STEMS), "--press", "Compare")),
        State("guide", "§6.6 How to describe a part", ("--track", "Bass", "--guide")),
        State("settings", "§6.13 Settings", ("--track", "Bass", "--settings")),
        State("smallest", "§3.4 Smallest window, 760 × 520",
              ("--track", "Bass", "--song", str(SONG), "--takes", str(STEMS), "--size", "760x520")),
        State("widest", "§3.4 Wide window, 1440 × 900",
              ("--track", "Bass", "--song", str(SONG), "--takes", str(STEMS), "--size", "1440x900")),
        State("scale-75", "§3.1 Scale 75 % (the other renders are at 200 %)",
              ("--track", "Bass", "--song", str(SONG), "--takes", str(STEMS), "--scale", "0.75")),
        State("light-new-sideman", "Light theme: §5.4 No instrument chosen", (), engine="light"),
        State("light-takes", "Light theme: §5.6 Takes ready",
              ("--track", "Bass", "--song", str(SONG), "--takes", str(STEMS)), engine="light"),
        State("light-polished-changes", "Light theme: §5.4 Showing polished changes",
              ("--track", "Bass", "--press", "Polish"), wait=150, engine="light"),
        State("light-settings", "Light theme: §6.13 Settings", ("--track", "Bass", "--settings"), engine="light"),
    ]


def write_short_song(target: pathlib.Path) -> None:
    """The first 5 seconds of the fixture song: shorter than a song may be (UX_SPEC §5.3 Too short)."""
    with wave.open(str(SONG), "rb") as source:
        frames = source.readframes(source.getframerate() * 5)
        with wave.open(str(target), "wb") as out:
            out.setparams(source.getparams())
            out.writeframes(frames)


def fresh_environment(folder: pathlib.Path) -> dict[str, str]:
    """Per-user folders and a models folder that are empty (Linux, as the preview runs there)."""
    environment = dict(os.environ)
    for name in ("data", "cache", "models"):
        (folder / name).mkdir(parents=True, exist_ok=True)
    environment["XDG_DATA_HOME"] = str(folder / "data")
    environment["XDG_CACHE_HOME"] = str(folder / "cache")
    environment["SIDEMAN_MODELS_DIR"] = str(folder / "models")
    return environment


def copied_environment(folder: pathlib.Path, theme: str) -> dict[str, str]:
    """Folders of their own with the theme, and the developer's models with the record of their checks, so the engine
    does not check every file again. States that change preferences (the tour) run here, never in the developer's."""
    developer_data = pathlib.Path(os.environ.get("XDG_DATA_HOME", pathlib.Path.home() / ".local" / "share")) / "sideman"
    environment = fresh_environment(folder)
    environment["SIDEMAN_MODELS_DIR"] = os.environ.get("SIDEMAN_MODELS_DIR", str(developer_data / "models"))
    data = folder / "data" / "sideman"
    data.mkdir(parents=True, exist_ok=True)
    (data / "preferences.json").write_text(
        '{"version":1,"theme":"' + theme + '","reduce_motion":"system","auto_select":true,"tips":true,"tour_seen":true,'
        '"notes_auto":true,"midi_quantised":false,"pitch_bends":false}\n', encoding="utf-8")
    checks = developer_data / "model-checks.json"
    if checks.is_file():
        (data / "model-checks.json").write_bytes(checks.read_bytes())
    return environment


def start_engine(build: pathlib.Path, environment: dict[str, str]) -> subprocess.Popen[bytes]:
    """The engine for these folders; a second one for the same folders leaves at once (single-instance lock)."""
    engine = subprocess.Popen([str(build / "sideman-engine"), "--idle-timeout", "900"], env=environment,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(3)
    return engine


def stop_engine(engine: subprocess.Popen[bytes]) -> None:
    engine.terminate()
    try:
        engine.wait(timeout=60)
    except subprocess.TimeoutExpired:
        engine.kill()
        engine.wait()


def render(preview: pathlib.Path, state: State, target: pathlib.Path, environment: dict[str, str]) -> bool:
    command = [str(preview), "--render", str(target), "--wait", str(state.wait), *state.arguments]
    try:
        result = subprocess.run(command, env=environment, timeout=state.wait + 120, check=False,
                                stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    except subprocess.TimeoutExpired:
        print(f"{state.name}: the preview did not finish", file=sys.stderr)
        return False
    if result.returncode != 0 or not target.is_file():
        print(f"{state.name}: the preview failed ({result.returncode}): {result.stderr.decode(errors='replace')}",
              file=sys.stderr)
        return False
    return True


# States of UX_SPEC §5 the preview cannot bring about on its own, and why; the index lists them for the review.
NOT_RENDERED = [
    ("§5.2 Checking files, Download stopped by an error, Ready for the first time",
     "need a finished or failing download of the engine's files"),
    ("§5.3 Reading tracks, Listening, Drop position, Listening failed",
     "need REAPER, the DAW playing, or a file dropped on the window"),
    ("§5.5 Waiting for another Sideman, Generation failed", "need a second instance or a failing engine"),
    ("§5.6 Playing, Tempo changed, Fitting, Audio missing, Deleted", "need the DAW playing or a moved project"),
    ("§5.7 Notes failed, Automatic notes off", "need a failing transcription or the setting changed"),
]


def write_index(out: pathlib.Path, rendered: list[State]) -> None:
    missing = "".join(f"<li>{html.escape(states)}: {html.escape(why)}</li>" for states, why in NOT_RENDERED)
    sections = "\n".join(
        f'<section><h2>{html.escape(state.section)}</h2><p><code>{html.escape(state.name)}.png</code></p>'
        f'<img src="{html.escape(state.name)}.png" alt="{html.escape(state.section)}"></section>'
        for state in rendered)
    (out / "index.html").write_text(
        "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>Sideman states for review</title>"
        "<style>body{font-family:sans-serif;margin:2rem;background:#222;color:#eee}"
        "img{max-width:100%;border:1px solid #555}section{margin-bottom:3rem}</style></head><body>"
        "<h1>Sideman states for review (UX_SPEC §5)</h1>\n" + sections
        + "\n<section><h2>Not rendered here</h2><ul>" + missing + "</ul></section>\n</body></html>\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build", type=pathlib.Path, default=ROOT / "build" / "dev-linux")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "build" / "review" / "states")
    parser.add_argument("--only", nargs="*", default=[], help="render only these states")
    options = parser.parse_args()
    preview = (options.build / "plugins" / "gallery" / "sideman-editor-preview_artefacts"
               / "Debug" / "Sideman Editor Preview")
    if not preview.is_file():
        print(f"no editor preview at {preview}: build the dev-linux preset first", file=sys.stderr)
        return 1
    options.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="sideman-review-") as scratch:
        scratch_path = pathlib.Path(scratch)
        short_song = scratch_path / "short.wav"
        write_short_song(short_song)
        every = states(short_song)
        chosen = [state for state in every if not options.only or state.name in options.only]
        environments = {"developer": copied_environment(scratch_path / "developer", "dark"),
                        "fresh": fresh_environment(scratch_path / "fresh"),
                        "light": copied_environment(scratch_path / "light", "light"),
                        "none": fresh_environment(scratch_path / "none")}
        engines: dict[str, subprocess.Popen[bytes]] = {}
        for kind in ("developer", "fresh", "light"):
            if any(state.engine == kind for state in chosen):
                engines[kind] = start_engine(options.build, environments[kind])
        failed = 0
        try:
            for state in chosen:
                print(f"{state.name}: {state.section}", flush=True)
                if state.engine == "own":
                    environment = fresh_environment(scratch_path / state.name)
                    engine = start_engine(options.build, environment)
                    try:
                        if not render(preview, state, options.out / f"{state.name}.png", environment):
                            failed += 1
                    finally:
                        stop_engine(engine)
                elif not render(preview, state, options.out / f"{state.name}.png", environments[state.engine]):
                    failed += 1
        finally:
            for engine in engines.values():
                stop_engine(engine)
        write_index(options.out, [state for state in every if (options.out / f"{state.name}.png").is_file()])
    return 0 if failed == 0 else 1

if __name__ == "__main__":
    sys.exit(main())
