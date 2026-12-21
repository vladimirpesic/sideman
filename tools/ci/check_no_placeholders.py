#!/usr/bin/env python3
"""CI gate: production code only (plan §0.2 rule 3, §10.6).

Scans the text files under engine/, notation/, plugins/, installers/, cmake/ and tools/ (never external/, licence
texts or this file, which defines the rule) for the case-insensitive whole words of RULE and the phrase "not
implemented", and fails when any is found.

Usage: check_no_placeholders.py [--root DIR]
Exit status: 0 when clean, 1 when a match is found. Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

RULE = re.compile(
    r"\b(TODO|FIXME|XXX|HACK|stub|stubs|stubbed|mock|mocks|mocked|fake|fakes|placeholder|unimplemented|lorem)\b"
    r"|not implemented",
    re.IGNORECASE,
)
SCANNED = ("engine", "notation", "plugins", "installers", "cmake", "tools")
LICENCE_NAMES = re.compile(r"^(LICEN[CS]E|COPYING|NOTICE)([._-].*)?$", re.IGNORECASE)
SKIPPED_FOLDERS = {"external", "build", "__pycache__", ".git"}


def is_text(path: pathlib.Path) -> bool:
    with path.open("rb") as stream:
        return b"\0" not in stream.read(8192)


def scan(root: pathlib.Path) -> list[str]:
    own = pathlib.Path(__file__).resolve()
    findings = []
    for top in SCANNED:
        base = root / top
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if (not path.is_file() or path.resolve() == own or LICENCE_NAMES.match(path.name)
                    or SKIPPED_FOLDERS.intersection(path.relative_to(root).parts) or not is_text(path)):
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            for number, line in enumerate(text.splitlines(), start=1):
                for match in RULE.finditer(line):
                    findings.append(f"{path.relative_to(root)}:{number}: '{match.group(0)}'")
    return findings


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=pathlib.Path, default=pathlib.Path(__file__).resolve().parents[2],
                        help="repository root")
    args = parser.parse_args(argv)
    findings = scan(args.root.resolve())
    for finding in findings:
        print(f"FAIL {finding}")
    print(f"check_no_placeholders: {len(findings)} finding(s)")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
