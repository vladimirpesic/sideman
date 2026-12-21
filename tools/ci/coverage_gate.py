#!/usr/bin/env python3
"""CI gate: line coverage of at least 80 % for engine/src, notation/src and plugins/common (plan §10.5).

Merges the raw profiles that the `coverage` preset's tests wrote (LLVM_PROFILE_FILE, set by the coverage test preset),
finds the instrumented binaries in the build tree, and reports line coverage per area from llvm-cov. Areas without
sources yet are skipped. Exceptions to the threshold need an ADR and are listed in EXCEPTIONS.

Usage: coverage_gate.py [--build DIR] [--profiles DIR] [--llvm DIR] [--threshold PERCENT]
Exit status: 0 when every area meets the threshold, 1 otherwise. Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
AREAS = ("engine/src", "notation/src", "plugins/common")
EXCEPTIONS: dict[str, str] = {}  # area -> ADR that accepts a lower value
COVERAGE_MARKER = b"__llvm_covfun"


def instrumented_binaries(build: pathlib.Path) -> list[pathlib.Path]:
    """Executables and shared objects of the build tree that carry coverage mappings."""
    found = []
    for path in sorted(build.rglob("*")):
        if not path.is_file() or path.is_symlink() or "_deps" in path.parts:
            continue
        if not (os.access(path, os.X_OK) or path.suffix in (".so", ".dylib")):
            continue
        with path.open("rb") as stream:
            if stream.read(4) != b"\x7fELF":
                continue
        if COVERAGE_MARKER in path.read_bytes():
            found.append(path)
    return found


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build", type=pathlib.Path, default=ROOT / "build" / "coverage")
    parser.add_argument("--profiles", type=pathlib.Path, default=ROOT / "build" / "coverage" / "profiles")
    parser.add_argument("--llvm", type=pathlib.Path, default=pathlib.Path("/usr/lib/llvm-21/bin"))
    parser.add_argument("--threshold", type=float, default=80.0)
    args = parser.parse_args(argv)

    profiles = sorted(args.profiles.glob("*.profraw"))
    if not profiles:
        print(f"coverage_gate: no profiles in {args.profiles}; run ctest --preset coverage first", file=sys.stderr)
        return 1
    merged = args.build / "coverage.profdata"
    subprocess.run([str(args.llvm / "llvm-profdata"), "merge", "-sparse", *map(str, profiles), "-o", str(merged)],
                   check=True)
    binaries = instrumented_binaries(args.build)
    if not binaries:
        print(f"coverage_gate: no instrumented binaries in {args.build}", file=sys.stderr)
        return 1
    command = [str(args.llvm / "llvm-cov"), "export", "-summary-only", f"-instr-profile={merged}", str(binaries[0])]
    for binary in binaries[1:]:
        command += ["-object", str(binary)]
    exported = json.loads(subprocess.run(command, check=True, capture_output=True, text=True).stdout)

    totals = {area: [0, 0] for area in AREAS}
    for entry in exported["data"][0]["files"]:
        relative = pathlib.Path(entry["filename"]).resolve()
        try:
            relative = relative.relative_to(ROOT)
        except ValueError:
            continue
        for area in AREAS:
            if str(relative).startswith(area + "/"):
                lines = entry["summary"]["lines"]
                totals[area][0] += lines["covered"]
                totals[area][1] += lines["count"]

    failed = False
    for area, (covered, count) in totals.items():
        if count == 0:
            print(f"  {area:16} no sources yet")
            continue
        percent = 100.0 * covered / count
        limit = args.threshold if area not in EXCEPTIONS else 0.0
        status = "ok" if percent >= limit else "FAIL"
        failed |= status == "FAIL"
        print(f"  {area:16} {percent:6.2f} % of {count} lines  {status}")
    print(f"coverage_gate: threshold {args.threshold:.0f} %, {len(binaries)} binaries, {len(profiles)} profiles")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
