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
import os
import pathlib
import platform
import shutil
import subprocess
import sys
import tempfile

from engine_storage import stop_engine, storage_environment

STRICTNESS = 10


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
            stop_engine(app_data, "run_pluginval")
    return result.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
