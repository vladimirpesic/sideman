#!/usr/bin/env python3
"""Export a reference screenshot of every state of the clickable prototype (plan §12, task P1.4).

Serves the repository on a local port, opens design/prototype/ in headless Chrome over the DevTools protocol, jumps to
each state of the prototype's "Jump to a state" list (?state=<label>&view=window), waits until the page reports the
state is in place, and saves an image of Sideman's window to design/reference/<NN>-<state>.png, with an index in
design/reference/README.md. The UI tasks (P6.5, Phase 7) and the design review (P7.10) compare the plugin with them.

Usage: export_reference.py [--chrome PATH] [--theme dark|light] [--size 960x640] [--out DIR]
Exit status: 0 when every state was exported, 1 when one failed, 2 when Chrome cannot be found or started.
Standard library only (plan F-14): the WebSocket client below implements just what the DevTools protocol needs.
"""

from __future__ import annotations

import argparse
import base64
import functools
import http.server
import json
import os
import pathlib
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[2]
REFERENCE = ROOT / "design" / "reference"
TOOL = "export_reference"
CHROME_NAMES = ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "chrome")
CHROME_PATHS = ("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
                r"C:\Program Files\Google\Chrome\Application\chrome.exe")


class ExportError(Exception):
    """A state could not be exported."""


class WebSocket:
    """A minimal RFC 6455 client: text frames out (masked), text frames in, enough for the DevTools protocol."""

    def __init__(self, url: str, timeout: float = 60.0) -> None:
        parts = urllib.parse.urlparse(url)
        self.sock = socket.create_connection((parts.hostname, parts.port), timeout=timeout)
        key = base64.b64encode(os.urandom(16)).decode()
        request = (f"GET {parts.path} HTTP/1.1\r\nHost: {parts.hostname}:{parts.port}\r\nUpgrade: websocket\r\n"
                   f"Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n")
        self.sock.sendall(request.encode())
        response = b""
        while b"\r\n\r\n" not in response:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise ExportError("the DevTools connection closed during the handshake")
            response += chunk
        if b" 101 " not in response.split(b"\r\n", 1)[0]:
            raise ExportError(f"DevTools refused the WebSocket: {response.splitlines()[0]!r}")
        self.buffer = response.split(b"\r\n\r\n", 1)[1]

    def _read(self, count: int) -> bytes:
        while len(self.buffer) < count:
            chunk = self.sock.recv(1 << 16)
            if not chunk:
                raise ExportError("the DevTools connection closed")
            self.buffer += chunk
        data, self.buffer = self.buffer[:count], self.buffer[count:]
        return data

    def send(self, text: str) -> None:
        payload = text.encode()
        header = bytearray([0x81])
        length = len(payload)
        if length < 126:
            header.append(0x80 | length)
        elif length < 1 << 16:
            header.append(0x80 | 126)
            header += struct.pack(">H", length)
        else:
            header.append(0x80 | 127)
            header += struct.pack(">Q", length)
        mask = os.urandom(4)
        masked = bytes(byte ^ mask[index % 4] for index, byte in enumerate(payload))
        self.sock.sendall(bytes(header) + mask + masked)

    def receive(self) -> str:
        message = b""
        while True:
            first, second = self._read(2)
            length = second & 0x7F
            if length == 126:
                length = struct.unpack(">H", self._read(2))[0]
            elif length == 127:
                length = struct.unpack(">Q", self._read(8))[0]
            payload = self._read(length)
            opcode = first & 0x0F
            if opcode == 0x8:
                raise ExportError("the DevTools connection was closed by Chrome")
            if opcode in (0x9, 0xA):
                continue
            message += payload
            if first & 0x80:
                return message.decode()

    def close(self) -> None:
        self.sock.close()


class DevTools:
    """One Chrome page driven over the DevTools protocol."""

    def __init__(self, socket_url: str) -> None:
        self.socket = WebSocket(socket_url)
        self.next_id = 0

    def call(self, method: str, params: dict | None = None) -> dict:
        self.next_id += 1
        self.socket.send(json.dumps({"id": self.next_id, "method": method, "params": params or {}}))
        while True:
            message = json.loads(self.socket.receive())
            if message.get("id") == self.next_id:
                if "error" in message:
                    raise ExportError(f"{method}: {message['error'].get('message')}")
                return message.get("result", {})

    def evaluate(self, expression: str):
        result = self.call("Runtime.evaluate", {"expression": expression, "returnByValue": True, "awaitPromise": True})
        if "exceptionDetails" in result:
            raise ExportError(f"page error: {result['exceptionDetails'].get('text')}")
        return result.get("result", {}).get("value")

    def wait_until_ready(self, seconds: float) -> None:
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            state = self.evaluate("document.body ? [document.body.dataset.ready, "
                                  "document.querySelector('.h-boot-error')?.textContent ?? null] : [null, null]")
            if state and state[1]:
                raise ExportError(f"the prototype could not start: {state[1]}")
            if state and state[0] == "true":
                return
            time.sleep(0.2)
        raise ExportError(f"the page was not ready after {seconds:.0f} s")


def find_chrome(explicit: str | None) -> str:
    if explicit:
        return explicit
    for name in CHROME_NAMES:
        found = shutil.which(name)
        if found:
            return found
    for path in CHROME_PATHS:
        if pathlib.Path(path).is_file():
            return path
    raise ExportError("no Chrome or Chromium found; pass --chrome PATH")


def serve_repository() -> tuple[http.server.ThreadingHTTPServer, int]:
    handler = functools.partial(QuietHandler, directory=str(ROOT))
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, server.server_address[1]


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format: str, *args) -> None:  # noqa: A002 (the base class names it so)
        return


def start_chrome(chrome: str, profile: pathlib.Path) -> tuple[subprocess.Popen, str]:
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    process = subprocess.Popen([chrome, "--headless=new", f"--remote-debugging-port={port}", f"--user-data-dir={profile}",
                                "--no-first-run", "--no-default-browser-check", "--disable-gpu", "--hide-scrollbars",
                                "--autoplay-policy=no-user-gesture-required", "--window-size=1600,1200", "about:blank"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=2) as response:
                pages = [entry for entry in json.load(response) if entry.get("type") == "page"]
            if pages:
                return process, pages[0]["webSocketDebuggerUrl"]
        except OSError:
            pass
        time.sleep(0.2)
    process.kill()
    raise ExportError("Chrome did not open its DevTools port")


def slug(text: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")


def export(chrome: str, theme: str, size: tuple[int, int], out: pathlib.Path) -> int:
    server, port = serve_repository()
    base = f"http://127.0.0.1:{port}/design/prototype/"
    with tempfile.TemporaryDirectory(prefix="sideman-reference-") as profile:
        process, socket_url = start_chrome(chrome, pathlib.Path(profile))
        try:
            page = DevTools(socket_url)
            page.call("Page.enable")
            page.call("Emulation.setDeviceMetricsOverride",
                      {"width": size[0], "height": size[1], "deviceScaleFactor": 1, "mobile": False})
            page.call("Page.navigate", {"url": f"{base}?list"})
            page.wait_until_ready(60)
            states = json.loads(page.evaluate("document.getElementById('states').textContent"))
            out.mkdir(parents=True, exist_ok=True)
            for old in out.glob("*.png"):
                old.unlink()
            rows = []
            failures = 0
            for number, state in enumerate(states, start=1):
                name = f"{number:02d}-{slug(state['label'])}.png"
                query = urllib.parse.urlencode({"state": state["label"], "view": "window", "theme": theme,
                                                "size": f"{size[0]}x{size[1]}"})
                try:
                    page.call("Page.navigate", {"url": f"{base}?{query}"})
                    page.wait_until_ready(60)
                    shot = page.call("Page.captureScreenshot", {"format": "png", "clip": {
                        "x": 0, "y": 0, "width": size[0], "height": size[1], "scale": 1}})
                    (out / name).write_bytes(base64.b64decode(shot["data"]))
                    rows.append((number, state["group"], state["label"], name))
                    print(f"{TOOL}: {name}", flush=True)
                except ExportError as error:
                    failures += 1
                    print(f"{TOOL}: {state['label']}: {error}", file=sys.stderr)
            write_index(out, rows, theme, size)
            page.socket.close()
        finally:
            process.terminate()
            process.wait(timeout=10)
            server.shutdown()
    shown = out.relative_to(ROOT) if out.is_relative_to(ROOT) else out
    print(f"{TOOL}: {len(states) - failures} of {len(states)} states exported to {shown}")
    return 1 if failures else 0


def write_index(out: pathlib.Path, rows: list[tuple[int, str, str, str]], theme: str, size: tuple[int, int]) -> None:
    lines = [
        "# Reference screenshots",
        "",
        f"Sideman's window in every state of the clickable prototype (`design/prototype/`), {theme} theme, "
        f"{size[0]} × {size[1]}, approved with the",
        "prototype in P1.4. The UI tasks (P6.5, Phase 7) and the design review (P7.10) compare the plugin with them.",
        "Regenerate with `python3 tools/design/export_reference.py` (needs Chrome or Chromium).",
        "",
        "| # | Group | State | Image |",
        "| --- | --- | --- | --- |",
    ]
    lines += [f"| {number} | {group} | {label} | [{name}]({name}) |" for number, group, label, name in rows]
    (out / "README.md").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--chrome", help="Chrome or Chromium executable (default: found on PATH)")
    parser.add_argument("--theme", choices=("dark", "light"), default="dark")
    parser.add_argument("--size", default="960x640", help="window size WxH (default 960x640)")
    parser.add_argument("--out", type=pathlib.Path, default=REFERENCE)
    args = parser.parse_args(argv)
    match = re.fullmatch(r"(\d+)x(\d+)", args.size)
    if not match:
        print(f"{TOOL}: --size must look like 960x640", file=sys.stderr)
        return 2
    try:
        chrome = find_chrome(args.chrome)
        return export(chrome, args.theme, (int(match[1]), int(match[2])), args.out.resolve())
    except ExportError as error:
        print(f"{TOOL}: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
