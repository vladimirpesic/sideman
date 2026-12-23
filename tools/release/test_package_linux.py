#!/usr/bin/env python3
"""T6 test of the Linux package (task P9.1, P9.4): builds it from the plugins this build made, installs it for a user
into a temporary home with install.sh, checks the plugins and the engine are in place and executable, and uninstalls.

    test_package_linux.py VST3_BUNDLE CLAP_FOLDER

Standard library only (plan F-14).
"""

from __future__ import annotations

import os
import pathlib
import stat
import subprocess
import sys
import tarfile
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import package_linux  # noqa: E402


def check(name: str, passed: bool, failures: list[str]) -> None:
    print(("PASS " if passed else "FAIL ") + name)
    if not passed:
        failures.append(name)


def main(arguments: list[str]) -> int:
    vst3, clap = (pathlib.Path(argument) for argument in arguments)
    failures: list[str] = []
    with tempfile.TemporaryDirectory() as work:
        root = pathlib.Path(work)
        archive = package_linux.build("1.2.3-rc.4", vst3, clap, root / "out")
        check("the package is named after the version", archive.name == "Sideman-1.2.3-rc.4-linux-x86_64.tar.gz",
              failures)
        with tarfile.open(archive) as tar:
            tar.extractall(root / "unpacked", filter="tar")
        package = root / "unpacked" / "Sideman-1.2.3-rc.4"
        for item in ("install.sh", "README.txt", "LICENSE", "THIRD_PARTY_NOTICES.md", "Sideman.vst3", "Sideman"):
            check(f"the package holds {item}", (package / item).exists(), failures)
        home = root / "home"
        home.mkdir()
        environment = dict(os.environ, HOME=str(home))
        installed = subprocess.run(["sh", str(package / "install.sh")], env=environment, capture_output=True,
                                   text=True, check=False)
        check("install.sh installs for the user", installed.returncode == 0, failures)
        if installed.returncode != 0:
            print(installed.stdout, installed.stderr)
        engines = list((home / ".vst3" / "Sideman.vst3").rglob("sideman-engine")) + list(
            (home / ".clap" / "Sideman").rglob("sideman-engine"))
        check("both plugins carry the sound engine", len(engines) == 2, failures)
        check("the engines are executable", all(e.stat().st_mode & stat.S_IXUSR for e in engines) and engines != [],
              failures)
        plugin = home / ".clap" / "Sideman" / "Sideman.clap"
        check("the CLAP is installed", plugin.is_file(), failures)
        writable = [p for p in (home / ".vst3").rglob("*") if p.stat().st_mode & (stat.S_IWGRP | stat.S_IWOTH)]
        check("nothing is writable by others", not writable, failures)
        removed = subprocess.run(["sh", str(package / "install.sh"), "--uninstall"], env=environment,
                                 capture_output=True, text=True, check=False)
        check("--uninstall removes both plugins", removed.returncode == 0 and not (home / ".vst3" / "Sideman.vst3")
              .exists() and not (home / ".clap" / "Sideman").exists(), failures)
        usage = subprocess.run(["sh", str(package / "install.sh"), "--bogus"], env=environment, capture_output=True,
                               text=True, check=False)
        check("an unknown option is a usage error", usage.returncode == 2, failures)
    print(f"test_package_linux: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
