#!/usr/bin/env python3
"""Builds Sideman's Linux release package (plan §9.4, §11, task P9.1).

    package_linux.py VERSION VST3_BUNDLE CLAP_FOLDER OUT_DIR

VST3_BUNDLE is the built Sideman.vst3, CLAP_FOLDER the built Sideman/ folder (Sideman.clap with Resources/ beside it).
Writes OUT_DIR/Sideman-VERSION-linux-x86_64.tar.gz holding Sideman-VERSION/ with both plugins, install.sh, README.txt,
LICENSE and THIRD_PARTY_NOTICES.md, and prints its path. Standard library only (plan F-14).
"""

from __future__ import annotations

import pathlib
import shutil
import sys
import tarfile
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]


def build(version: str, vst3: pathlib.Path, clap: pathlib.Path, out: pathlib.Path) -> pathlib.Path:
    if not (vst3 / "Contents").is_dir():
        raise SystemExit(f"package_linux: {vst3} is not a VST3 bundle")
    if not (clap / "Sideman.clap").is_file():
        raise SystemExit(f"package_linux: {clap} has no Sideman.clap")
    name = f"Sideman-{version}"
    out.mkdir(parents=True, exist_ok=True)
    archive = out / f"{name}-linux-x86_64.tar.gz"
    with tempfile.TemporaryDirectory() as work:
        folder = pathlib.Path(work) / name
        folder.mkdir()
        shutil.copytree(vst3, folder / "Sideman.vst3", symlinks=True)
        shutil.copytree(clap, folder / "Sideman", symlinks=True)
        for source, target in ((ROOT / "installers" / "linux" / "install.sh", "install.sh"),
                               (ROOT / "installers" / "linux" / "README.txt", "README.txt"),
                               (ROOT / "LICENSE", "LICENSE"),
                               (ROOT / "docs" / "THIRD_PARTY_NOTICES.md", "THIRD_PARTY_NOTICES.md")):
            shutil.copy2(source, folder / target)
        (folder / "install.sh").chmod(0o755)
        with tarfile.open(archive, "w:gz") as tar:
            tar.add(folder, arcname=name)
    return archive


def main(arguments: list[str]) -> int:
    if len(arguments) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    version, vst3, clap, out = arguments
    print(build(version, pathlib.Path(vst3), pathlib.Path(clap), pathlib.Path(out)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
