#!/usr/bin/env python3
"""Verify that every git submodule is at the commit pinned in the development plan (§7).

For each pin the script checks, in the repository that owns the submodule:
  * the `.gitmodules` entry exists and points at the pinned URL;
  * the commit recorded for the submodule (the gitlink in the index) is the pinned commit;
  * the checked-out working copy of the submodule is at the pinned commit.
It also fails when the superproject declares a submodule that has no pin, so a dependency cannot be added
without recording its pin here.

Exit status: 0 when every check passes, 1 when any check fails, 2 on usage errors.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import dataclasses
import pathlib
import subprocess
import sys


@dataclasses.dataclass(frozen=True)
class Pin:
    """A submodule pinned to one commit."""

    path: str  # path of the submodule relative to its owner repository
    owner: str  # path of the owner repository relative to the superproject root ("" = superproject)
    url: str
    ref: str  # human-readable pin from the plan (tag, version or short commit)
    commit: str  # full commit SHA the pin resolves to


PINS: tuple[Pin, ...] = (
    Pin("external/JUCE", "", "https://github.com/juce-framework/JUCE.git", "9.0.7",
        "ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a"),
    Pin("external/acestep.cpp", "", "https://github.com/ServeurpersoCom/acestep.cpp.git", "dea01b4",
        "dea01b490beb0a58dfd6d4b8d37bfb8392236176"),
    Pin("ggml", "external/acestep.cpp", "https://github.com/ServeurpersoCom/ggml.git", "9b044a1",
        "9b044a1dabb929ba14444fab3fdff5ddebe067ee"),
    Pin("external/melatonin_blur", "", "https://github.com/sudara/melatonin_blur.git", "4147dba",
        "4147dbac5a2d623f611f90eb44956f6e51d4c995"),
    Pin("external/signalsmith-stretch", "", "https://github.com/Signalsmith-Audio/signalsmith-stretch.git", "1.4.0",
        "a670068d9aeb64913331d5cc29337b19a457a7df"),
    Pin("external/signalsmith-linear", "", "https://github.com/Signalsmith-Audio/linear.git", "0.6.4",
        "de55e6a50ffcf6f8f43f649692d94691c7025151"),
    Pin("external/r8brain-free-src", "", "https://github.com/avaneev/r8brain-free-src.git", "version-6.5",
        "3c930bf6825c0cfea4a813210c83b1a650c820b5"),
    Pin("external/Catch2", "", "https://github.com/catchorg/Catch2.git", "v3.16.1",
        "08092139210881f01a34e60c5f2fd6afa0ea4024"),
    # The owner's fork: upstream 86d8ada plus the clap_host accessor, until the upstream pull request is merged
    # (ADR-055).
    Pin("external/clap-juce-extensions", "", "https://github.com/vladimirpesic/clap-juce-extensions.git", "c1e6aa1",
        "c1e6aa15abe2f9884a902a95ee0cc8a7a6d8ec52"),
    Pin("clap-libs/clap", "external/clap-juce-extensions", "https://github.com/free-audio/clap.git", "1.2.10",
        "195b42a004144fab0b3cf95e9c067187d15365b7"),
    Pin("clap-libs/clap-helpers", "external/clap-juce-extensions", "https://github.com/free-audio/clap-helpers.git",
        "a380c97", "a380c978f429103e08afc1d17e9efbf3e3c96ee2"),
)

GITLINK_MODE = "160000"


class GitError(Exception):
    """A git command failed."""


def git(repo: pathlib.Path, *args: str) -> str:
    """Run a git command in `repo` and return its standard output without the trailing newline."""
    completed = subprocess.run(
        ["git", "-C", str(repo), *args],
        capture_output=True,
        text=True,
        check=False,
    )
    if completed.returncode != 0:
        message = completed.stderr.strip() or f"exit status {completed.returncode}"
        raise GitError(f"git {' '.join(args)}: {message}")
    return completed.stdout.rstrip("\n")


def gitmodules_entries(repo: pathlib.Path) -> dict[str, str]:
    """Return {submodule path: url} from the `.gitmodules` file of `repo` (empty when there is none)."""
    if not (repo / ".gitmodules").is_file():
        return {}
    try:
        output = git(repo, "config", "--file", ".gitmodules", "--get-regexp", r"^submodule\..*\.(path|url)$")
    except GitError:
        return {}
    paths: dict[str, str] = {}
    urls: dict[str, str] = {}
    for line in output.splitlines():
        key, _, value = line.partition(" ")
        name, _, field = key[len("submodule."):].rpartition(".")
        (paths if field == "path" else urls)[name] = value
    return {path: urls.get(name, "") for name, path in paths.items()}


def recorded_commit(owner: pathlib.Path, path: str) -> str | None:
    """Return the commit recorded for submodule `path` in the index of `owner`, or None if it is not a gitlink."""
    output = git(owner, "ls-files", "--stage", "--", path)
    for line in output.splitlines():
        meta, _, entry_path = line.partition("\t")
        fields = meta.split()
        if entry_path == path and len(fields) == 3 and fields[0] == GITLINK_MODE:
            return fields[1]
    return None


def checked_out_commit(owner: pathlib.Path, path: str) -> str | None:
    """Return the commit checked out in submodule `path` of `owner`, or None if it is not initialised."""
    submodule = owner / path
    if not (submodule / ".git").exists():
        return None
    try:
        return git(submodule, "rev-parse", "HEAD")
    except GitError:
        return None


def verify(root: pathlib.Path) -> list[str]:
    """Check every pin under the superproject `root`; return the list of failures (empty when all pass)."""
    failures: list[str] = []
    modules_by_owner: dict[str, dict[str, str]] = {}

    for pin in PINS:
        owner = root / pin.owner if pin.owner else root
        label = f"{pin.owner}/{pin.path}" if pin.owner else pin.path
        if pin.owner and checked_out_commit(root, pin.owner) is None:
            failures.append(f"{label}: owner repository {pin.owner} is not initialised "
                            "(run: git submodule update --init --recursive)")
            continue
        modules = modules_by_owner.setdefault(pin.owner, gitmodules_entries(owner))

        url = modules.get(pin.path)
        if url is None:
            failures.append(f"{label}: no .gitmodules entry")
            continue
        if url != pin.url:
            failures.append(f"{label}: .gitmodules URL is {url}, pinned URL is {pin.url}")

        recorded = recorded_commit(owner, pin.path)
        if recorded is None:
            failures.append(f"{label}: not recorded as a submodule in {pin.owner or 'the repository'}")
        elif recorded != pin.commit:
            failures.append(f"{label}: recorded commit {recorded} differs from pin {pin.ref} ({pin.commit})")

        current = checked_out_commit(owner, pin.path)
        if current is None:
            failures.append(f"{label}: not initialised (run: git submodule update --init --recursive)")
        elif current != pin.commit:
            failures.append(f"{label}: checked out at {current}, pin {pin.ref} is {pin.commit}")

    pinned_top_level = {pin.path for pin in PINS if not pin.owner}
    for path in sorted(set(modules_by_owner.get("", gitmodules_entries(root))) - pinned_top_level):
        failures.append(f"{path}: submodule has no pin in tools/ci/verify_pins.py")

    return failures


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--repo",
        type=pathlib.Path,
        default=pathlib.Path(__file__).resolve().parents[2],
        help="superproject root (default: the repository containing this script)",
    )
    args = parser.parse_args(argv)
    root: pathlib.Path = args.repo.resolve()
    if not (root / ".git").exists():
        print(f"verify_pins: {root} is not a git repository", file=sys.stderr)
        return 2

    try:
        failures = verify(root)
    except GitError as error:
        print(f"verify_pins: {error}", file=sys.stderr)
        return 1

    for failure in failures:
        print(f"FAIL {failure}")
    if failures:
        print(f"verify_pins: {len(failures)} problem(s) found")
        return 1
    print(f"verify_pins: all {len(PINS)} pins verified")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
