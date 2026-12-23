#!/usr/bin/env python3
"""Generate docs/THIRD_PARTY_NOTICES.md from tools/licenses/notices.yaml (plan §7).

The notices list every third-party component compiled into Sideman's shipped binaries with its version, licence,
copyright, website and the licence text read from the pinned source. They ship in every package (plan §9.5) and are
opened from Settings → About (plan §5.8).

Usage: generate_notices.py [--check]
  --check   compare the generated text with the committed file instead of writing it (CI gate)
Exit status: 0 on success, 1 when --check finds the file out of date, 2 on errors in notices.yaml.
Standard library only (plan F-14). notices.yaml uses a small YAML subset: a `components:` list of flat mappings with
plain scalar values. A component under the Apache License with a NOTICE file names it as notice_file; its text is
shown after the licence.
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE = ROOT / "tools" / "licenses" / "notices.yaml"
OUTPUT = ROOT / "docs" / "THIRD_PARTY_NOTICES.md"
REQUIRED_KEYS = ("name", "version", "licence", "copyright", "website", "used_in", "licence_file")
OPTIONAL_KEYS = ("licence_lines", "notice_file")


class NoticesError(Exception):
    """notices.yaml or a licence file it names is not usable."""


def parse_components(text: str) -> list[dict[str, str]]:
    """Parses the YAML subset of notices.yaml into a list of components."""
    components: list[dict[str, str]] = []
    in_list = False
    for number, raw in enumerate(text.splitlines(), start=1):
        line = raw.rstrip()
        if not line or line.lstrip().startswith("#"):
            continue
        if line == "components:":
            in_list = True
            continue
        match = re.fullmatch(r"  (- |  )([a-z_]+): (.+)", line)
        if not in_list or match is None:
            raise NoticesError(f"notices.yaml:{number}: unexpected line: {raw}")
        starts_item, key, value = match.group(1) == "- ", match.group(2), match.group(3).strip()
        if starts_item:
            components.append({})
        elif not components:
            raise NoticesError(f"notices.yaml:{number}: a key outside a component")
        if key not in REQUIRED_KEYS + OPTIONAL_KEYS:
            raise NoticesError(f"notices.yaml:{number}: unknown key {key}")
        if key in components[-1]:
            raise NoticesError(f"notices.yaml:{number}: duplicate key {key}")
        components[-1][key] = value
    for component in components:
        missing = [key for key in REQUIRED_KEYS if key not in component]
        if missing:
            raise NoticesError(f"notices.yaml: {component.get('name', '?')} lacks {', '.join(missing)}")
    if not components:
        raise NoticesError("notices.yaml lists no components")
    return components


def read_lines(component: dict[str, str], key: str) -> list[str]:
    path = ROOT / component[key]
    try:
        return path.read_text(encoding="utf-8").splitlines()
    except OSError as error:
        raise NoticesError(f"{component['name']}: cannot read {component[key]}: {error}") from error


def normalised(lines: list[str]) -> str:
    """Text for Markdown: no trailing spaces, single blank lines, none at the end."""
    result: list[str] = []
    for line in (line.rstrip() for line in lines):
        if line or (result and result[-1]):
            result.append(line)
    while result and not result[-1]:
        result.pop()
    return "\n".join(result)


def licence_text(component: dict[str, str]) -> str:
    """The licence text of a component."""
    lines = read_lines(component, "licence_file")
    if "licence_lines" in component:
        match = re.fullmatch(r"(\d+)-(\d+)", component["licence_lines"])
        if match is None:
            raise NoticesError(f"{component['name']}: licence_lines must be first-last")
        first, last = int(match.group(1)), int(match.group(2))
        if not 1 <= first <= last <= len(lines):
            raise NoticesError(f"{component['name']}: licence_lines {first}-{last} outside the file")
        lines = lines[first - 1 : last]
    return normalised(lines)


def fenced(text: str) -> list[str]:
    fence = "```"
    while fence in text:
        fence += "`"
    return [f"{fence}text", text, fence]


def autolinks(text: str) -> str:
    """Marks the URLs in `text` as Markdown autolinks."""
    return re.sub(r"https?://\S+", lambda match: f"<{match.group(0)}>", text)


def render(components: list[dict[str, str]]) -> str:
    parts = [
        "# Third-party notices",
        "",
        "Sideman by bass1st includes the third-party software listed below. Each component is shown with its version,",
        "licence, copyright and the licence text published by its authors.",
        "",
        "This file is generated from `tools/licenses/notices.yaml` by `tools/licenses/generate_notices.py`.",
    ]
    for component in components:
        parts += [
            "",
            f"## {component['name']}",
            "",
            f"- Version: {component['version']}",
            f"- Licence: {component['licence']}",
            f"- Copyright: {component['copyright']}",
            f"- Website: {autolinks(component['website'])}",
            f"- Used in: {component['used_in']}",
            "",
            *fenced(licence_text(component)),
        ]
        if "notice_file" in component:
            parts += ["", "Its NOTICE file:", "", *fenced(normalised(read_lines(component, "notice_file")))]
    return "\n".join(parts) + "\n"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail when the committed file is out of date")
    args = parser.parse_args(argv)
    try:
        notices = render(parse_components(SOURCE.read_text(encoding="utf-8")))
    except (OSError, NoticesError) as error:
        print(f"generate_notices: {error}", file=sys.stderr)
        return 2
    relative = OUTPUT.relative_to(ROOT)
    if args.check:
        current = OUTPUT.read_text(encoding="utf-8") if OUTPUT.exists() else ""
        if current != notices:
            print(f"generate_notices: {relative} is out of date; run python3 tools/licenses/generate_notices.py")
            return 1
        print(f"generate_notices: {relative} is up to date")
        return 0
    OUTPUT.write_text(notices, encoding="utf-8", newline="\n")
    print(f"generate_notices: wrote {relative}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
