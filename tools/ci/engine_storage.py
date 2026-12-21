"""Temporary storage folders and engine shutdown for the plugin validation scripts (plan §10.2, T4).

The validators load Sideman like a host does. Pointing Sideman's per-user storage folders (plan §8.9) at a temporary
folder keeps the sound engine that an editor test starts away from real user data; afterwards that engine is asked to
shut down through its own API.
Standard library only (plan F-14).
"""

from __future__ import annotations

import json
import pathlib
import platform
import sys
import time
import urllib.error
import urllib.request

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


def stop_engine(app_data: pathlib.Path, tool: str) -> None:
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
        print(f"{tool}: could not stop the engine: {error}", file=sys.stderr)
        return
    deadline = time.monotonic() + SHUTDOWN_WAIT_SECONDS
    while discovery_file.exists() and time.monotonic() < deadline:
        time.sleep(0.1)
