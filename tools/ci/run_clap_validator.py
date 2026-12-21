#!/usr/bin/env python3
"""Validate a built Sideman CLAP with clap-validator (plan §10.2, T4).

Runs `clap-validator validate` on the plugin with Sideman's per-user storage folders pointed at a temporary folder, and
afterwards asks any engine that the plugin started to shut down. The gate passes when no test failed or crashed and no
test warned, except for the warnings accepted in docs/DECISIONS.md (ADR-029), which are listed below with their reason.

Exit status: 0 when the gate passes, 1 when it does not, 2 on usage errors or when clap-validator gives no results.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

from engine_storage import stop_engine, storage_environment

TOOL = "run_clap_validator"

# Warnings accepted by ADR-029. Every other warning fails the gate.
ACCEPTED_WARNINGS = {
    "state-invalid-random": "JUCE's setStateInformation cannot reject data; Sideman ignores unreadable state and keeps "
    "its current state (checked by the host-load test)",
    "process-audio-denormals": "clap-validator times its own denormal input fill; Sideman's process() handles "
    "denormal input as fast as normal input",
}


def run_validator(validator: str, plugin: pathlib.Path, environment: dict[str, str]) -> dict | None:
    """Runs clap-validator and returns its JSON report, or None when it produced none."""
    command = [validator, "validate", "--json", "--hide-output", str(plugin)]
    print(f"{TOOL}:", " ".join(command), flush=True)
    result = subprocess.run(command, env=environment, capture_output=True, text=True, check=False)
    # The report is the JSON object on standard output; anything the plugin printed comes before it.
    start = result.stdout.find("{")
    if start < 0:
        print(result.stdout, end="")
        print(result.stderr, end="", file=sys.stderr)
        print(f"{TOOL}: clap-validator exited with {result.returncode} and gave no report", file=sys.stderr)
        return None
    try:
        return json.loads(result.stdout[start:])
    except ValueError as error:
        print(result.stderr, end="", file=sys.stderr)
        print(f"{TOOL}: clap-validator's report is not valid JSON: {error}", file=sys.stderr)
        return None


def test_name(test: dict) -> str:
    """The name of a test in clap-validator's report ({"plugin-library": {"test": …}} or {"plugin-instance": …})."""
    for scope in test.values():
        if isinstance(scope, dict) and "test" in scope:
            return str(scope["test"])
    return json.dumps(test)


def evaluate(report: dict) -> int:
    """Prints the results and returns the number of problems (failures, crashes and warnings not accepted)."""
    counts: dict[str, int] = {}
    problems = 0
    for result in report.get("results", []):
        name = test_name(result.get("test", {}))
        status = result.get("status", {})
        code = status.get("code", "unknown")
        details = status.get("details") or ""
        counts[code] = counts.get(code, 0) + 1
        if code in ("success", "skipped"):
            continue
        if code == "warning" and name in ACCEPTED_WARNINGS:
            print(f"ACCEPTED WARNING {name}: {details}\n  ADR-029: {ACCEPTED_WARNINGS[name]}")
            continue
        problems += 1
        print(f"{code.upper()} {name}: {details}")
    summary = ", ".join(f"{count} {code}" for code, count in sorted(counts.items()))
    print(f"{TOOL}: {sum(counts.values())} tests ({summary}); {problems} problem(s)")
    return problems


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("plugin", type=pathlib.Path, help="the CLAP, e.g. ~/.clap/Sideman/Sideman.clap")
    parser.add_argument("--clap-validator", default=shutil.which("clap-validator"), help="clap-validator executable")
    args = parser.parse_args(argv)

    plugin: pathlib.Path = args.plugin.expanduser().resolve()
    if not plugin.exists():
        print(f"{TOOL}: {plugin} does not exist", file=sys.stderr)
        return 2
    if not args.clap_validator:
        print(f"{TOOL}: clap-validator not found; see tools/dev/check_prereqs.sh", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory(prefix="sideman-clap-validator-") as temporary:
        variables, app_data = storage_environment(pathlib.Path(temporary))
        try:
            report = run_validator(args.clap_validator, plugin, {**os.environ, **variables})
        finally:
            stop_engine(app_data, TOOL)
    if report is None:
        return 2
    return 1 if evaluate(report) > 0 else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
