#!/usr/bin/env python3
"""Validate a built Sideman plugin bundle with pluginval (plan §10.2, T4).

Runs pluginval at strictness 10 (the plan's gate; never lowered) with Sideman's per-user storage folders pointed at a
temporary folder, so the sound engine that the editor tests start uses no real user data. Afterwards that engine is
asked to shut down through its own API. On Linux without a display, pluginval runs under Xvfb (xvfb-run).

Exit status: pluginval's exit status, or 2 on usage errors.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import platform
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

STRICTNESS = 10
ENGINE_PROTOCOL = 1
SHUTDOWN_WAIT_SECONDS = 10.0


def storage_environment(root: pathlib.Path) -> tuple[dict[str, str], pathlib.Path]:
    """Environment variables that move Sideman's storage folders below `root`, and the resulting app data folder."""
    system = platform.system()
    if system == "Windows":
        local = root / "LocalAppData"
        return {"LOCALAPPDATA": str(local)}, local / "Sideman"
    if system == "Darwin":
        home = root / "home"
        return {"HOME": str(home)}, home / "Library" / "Application Support" / "Sideman"
    data = root / "data"
    return {"XDG_DATA_HOME": str(data), "XDG_CACHE_HOME": str(root / "cache")}, data / "sideman"


def stop_engine(app_data: pathlib.Path) -> None:
    """Asks the engine named by the discovery file (if any) to shut down and waits until it has removed the file."""
    discovery_file = app_data / "engine" / f"engine-p{ENGINE_PROTOCOL}.json"
    try:
        discovery = json.loads(discovery_file.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return
    request = urllib.request.Request(
        f"http://127.0.0.1:{int(discovery['port'])}/v1/shutdown",
        data=b"{}",
        method="POST",
        headers={"Authorization": f"Bearer {discovery['token']}", "Content-Type": "application/json"},
    )
    try:
        with urllib.request.urlopen(request, timeout=5):
            pass
    except (urllib.error.URLError, OSError) as error:
        print(f"run_pluginval: could not stop the engine: {error}", file=sys.stderr)
        return
    deadline = time.monotonic() + SHUTDOWN_WAIT_SECONDS
    while discovery_file.exists() and time.monotonic() < deadline:
        time.sleep(0.1)


def pluginval_command(pluginval: str, bundle: pathlib.Path) -> list[str]:
    command = [pluginval, "--strictness-level", str(STRICTNESS), "--validate", str(bundle)]
    if platform.system() == "Linux" and not os.environ.get("DISPLAY") and not os.environ.get("WAYLAND_DISPLAY"):
        xvfb_run = shutil.which("xvfb-run")
        if xvfb_run is None:
            raise FileNotFoundError("no display and xvfb-run is not installed (sudo apt install -y xvfb)")
        command = [xvfb_run, "-a", *command]
    return command


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("bundle", type=pathlib.Path, help="plugin bundle, e.g. ~/.vst3/Sideman.vst3")
    parser.add_argument("--pluginval", default=shutil.which("pluginval"), help="pluginval executable")
    args = parser.parse_args(argv)

    bundle: pathlib.Path = args.bundle.expanduser().resolve()
    if not bundle.exists():
        print(f"run_pluginval: {bundle} does not exist", file=sys.stderr)
        return 2
    if not args.pluginval:
        print("run_pluginval: pluginval not found; see tools/dev/check_prereqs.sh", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory(prefix="sideman-pluginval-") as temporary:
        variables, app_data = storage_environment(pathlib.Path(temporary))
        environment = {**os.environ, **variables}
        try:
            command = pluginval_command(args.pluginval, bundle)
        except FileNotFoundError as error:
            print(f"run_pluginval: {error}", file=sys.stderr)
            return 2
        print("run_pluginval:", " ".join(command), flush=True)
        try:
            result = subprocess.run(command, env=environment, check=False)
        finally:
            stop_engine(app_data)
    return result.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
