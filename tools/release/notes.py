#!/usr/bin/env python3
"""Prints the release notes of one version from CHANGELOG.md (plan §11, task P9.1).

    notes.py VERSION [CHANGELOG]

VERSION is the tag without "v" (1.0.0, 1.0.0-rc.2). The notes are the CHANGELOG section "## [VERSION]"; a release
candidate falls back to the section of its release ("## [1.0.0]") and then to "## [Unreleased]". A release without
its own section is an error, so that no release goes out without its notes. Standard library only (plan F-14).
"""

from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
HEADING = re.compile(r"^## \[([^\]]+)\]")


def sections(text: str) -> dict[str, str]:
    """The CHANGELOG's sections by their bracketed name, without the heading line."""
    found: dict[str, list[str]] = {}
    current: list[str] | None = None
    for line in text.splitlines():
        match = HEADING.match(line)
        if match:
            current = found.setdefault(match.group(1), [])
            continue
        if current is not None:
            current.append(line)
    return {name: "\n".join(lines).strip() + "\n" for name, lines in found.items()}


def notes(version: str, text: str) -> str:
    available = sections(text)
    candidates = [version]
    if "-" in version:
        candidates += [version.split("-", 1)[0], "Unreleased"]
    for candidate in candidates:
        if available.get(candidate, "").strip():
            return available[candidate]
    raise SystemExit(f"notes: CHANGELOG.md has no section for {version}")


def main(arguments: list[str]) -> int:
    if len(arguments) not in (1, 2):
        print(__doc__, file=sys.stderr)
        return 2
    changelog = pathlib.Path(arguments[1]) if len(arguments) == 2 else ROOT / "CHANGELOG.md"
    sys.stdout.write(notes(arguments[0], changelog.read_text(encoding="utf-8")))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
