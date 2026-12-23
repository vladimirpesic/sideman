#!/usr/bin/env python3
"""CI gate: Sideman-only UI language (plan F-17, §5.8, §10.6).

Whatever a user can read must never name the models, libraries or techniques behind Sideman. Scanned, when present:
  plugins/sideman/ui/Strings.h            every string literal (UI copy)
  engine/prompts/*.json                   the user-visible fields (USER_VISIBLE_KEYS) of the content library
  engine/models/manifest.json             the sets' display names
  installers/**                           installer and package texts
  docs/USER_GUIDE.md, docs/DAW_SETUP.md, docs/TROUBLESHOOTING.md   the user documents of plan §14
Matching is case-insensitive on whole words (FORBIDDEN, kept in this file).

Usage: check_ui_terms.py [--root DIR]
Exit status: 0 when clean, 1 when a forbidden term is found. Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import sys

FORBIDDEN = re.compile(
    r"ace-step|acestep|\bACE\b|stepfun|qwen|gguf|\bDiT\b|\bLM\b|\bLLM\b|\bVAE\b|\blego\b|basic[ -]?pitch|spotify"
    r"|onnx|ggml|\bvulkan\b|\bcuda\b|\bsycl\b|\bopencl\b|hugging ?face|diffusion|\btokens?\b|\blora\b"
    r"|chain[- ]of[- ]thought|\bJUCE\b|\bFSQ\b|\bembedding\b|transformer",
    re.IGNORECASE,
)
USER_VISIBLE_KEYS = {"title", "caption", "label", "text", "alternatives", "message", "hint", "ghost_text", "tooltip",
                     "tip", "examples", "works_well", "avoid", "display_name", "name", "description_user",
                     # the vocabulary's chip menus and their example (shown in the editor's menus, plan §6.8)
                     "sound", "playing", "feel", "style", "example", "phrase", "vague", "specific"}
USER_DOCUMENTS = ("docs/USER_GUIDE.md", "docs/DAW_SETUP.md", "docs/TROUBLESHOOTING.md")
STRING_LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')


def check_text(label: str, text: str, findings: list[str]) -> None:
    for match in FORBIDDEN.finditer(text):
        findings.append(f"{label}: '{match.group(0)}' in \"{text.strip()[:100]}\"")


def strings_header(path: pathlib.Path, findings: list[str]) -> None:
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        for literal in STRING_LITERAL.findall(line):
            check_text(f"{path.name}:{number}", literal, findings)


def visible_values(node, key: str | None = None):
    """String values found under user-visible keys, at any depth."""
    if isinstance(node, dict):
        for child_key, value in node.items():
            yield from visible_values(value, child_key)
    elif isinstance(node, list):
        for item in node:
            yield from visible_values(item, key)
    elif isinstance(node, str) and key in USER_VISIBLE_KEYS:
        yield node


def content_json(path: pathlib.Path, findings: list[str]) -> None:
    for value in visible_values(json.loads(path.read_text(encoding="utf-8"))):
        check_text(path.name, value, findings)


def manifest(path: pathlib.Path, findings: list[str]) -> None:
    for model_set in json.loads(path.read_text(encoding="utf-8")).get("sets", []):
        check_text(f"{path.name} ({model_set.get('id')})", str(model_set.get("display_name", "")), findings)


def plain_text(path: pathlib.Path, root: pathlib.Path, findings: list[str]) -> None:
    with path.open("rb") as stream:
        if b"\0" in stream.read(8192):
            return
    for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), start=1):
        check_text(f"{path.relative_to(root)}:{number}", line, findings)


def scan(root: pathlib.Path) -> tuple[list[str], int]:
    findings: list[str] = []
    scanned = 0
    strings = root / "plugins/sideman/ui/Strings.h"
    if strings.is_file():
        strings_header(strings, findings)
        scanned += 1
    for path in sorted((root / "engine/prompts").glob("*.json")):
        content_json(path, findings)
        scanned += 1
    model_manifest = root / "engine/models/manifest.json"
    if model_manifest.is_file():
        manifest(model_manifest, findings)
        scanned += 1
    installers = root / "installers"
    if installers.is_dir():
        for path in sorted(p for p in installers.rglob("*") if p.is_file()):
            plain_text(path, root, findings)
            scanned += 1
    for document in USER_DOCUMENTS:
        path = root / document
        if path.is_file():
            plain_text(path, root, findings)
            scanned += 1
    return findings, scanned


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=pathlib.Path, default=pathlib.Path(__file__).resolve().parents[2],
                        help="repository root")
    args = parser.parse_args(argv)
    findings, scanned = scan(args.root.resolve())
    for finding in findings:
        print(f"FAIL {finding}")
    print(f"check_ui_terms: {scanned} file(s) scanned, {len(findings)} finding(s)")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
