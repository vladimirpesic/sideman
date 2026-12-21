#!/usr/bin/env python3
"""Write the engine's model manifest from the Hugging Face API, without downloading any model (plan §4, F-12, P0.7).

Reads the repository's commit (GET /api/models/<repo> → sha, or --commit) and the size and SHA-256 of every file
(GET /api/models/<repo>/tree/<commit> → size, lfs.oid), then writes engine/models/manifest.json: the model sets with
their user-facing names (plan §5.8: Core, Arranger, Performer, Sketch performer), internal descriptions, licence, the
jobs that use them, and their files with URLs pinned to the commit.

Usage:
  make_manifest.py [--commit SHA] [--out FILE]    write the manifest (default: the repository's current commit)
  make_manifest.py --check [--out FILE]           check that every pinned file still exists with the recorded size
                                                  and SHA-256 (API tree and download headers; nothing is downloaded)

Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import pathlib
import sys
import urllib.error
import urllib.parse
import urllib.request

REPOSITORY = "Serveurperso/ACE-Step-1.5-GGUF"
API = "https://huggingface.co/api/models"
RESOLVE = "https://huggingface.co/{repository}/resolve/{commit}/{name}"
USER_AGENT = "sideman-tools"
TIMEOUT_S = 60
DEFAULT_OUT = pathlib.Path(__file__).resolve().parents[2] / "engine" / "models" / "manifest.json"

GENERATE, ANALYZE, POLISH = "audio.generate", "audio.analyze", "prompt.polish"

# (id, display name, description, licence, jobs, files). Display names are user-facing (plan §5.8); everything else is
# internal.
SETS = (
    ("ace-core", "Core",
     "VAE (BF16) and text encoder (Qwen3-Embedding-0.6B, Q8_0); needed by every audio task.",
     "MIT (repository); the text encoder derives from Qwen3-Embedding-0.6B, Apache-2.0",
     (ANALYZE, GENERATE), ("vae-BF16.gguf", "Qwen3-Embedding-0.6B-Q8_0.gguf")),
    ("ace-lm-0.6B", "Arranger",
     "5 Hz language model, 0.6B parameters, Q8_0: song understanding, audio codes for lego, description polish. "
     "CPU tiers and GPUs with less than 12 GB.",
     "MIT", (ANALYZE, GENERATE, POLISH), ("acestep-5Hz-lm-0.6B-Q8_0.gguf",)),
    ("ace-lm-1.7B", "Arranger",
     "5 Hz language model, 1.7B parameters, Q8_0: as ace-lm-0.6B, for GPUs with at least 12 GB.",
     "MIT", (ANALYZE, GENERATE, POLISH), ("acestep-5Hz-lm-1.7B-Q8_0.gguf",)),
    ("ace-dit-base-Q4_K_M", "Performer",
     "Base DiT, Q4_K_M: lego and extract, and the FSQ codebook for understand. Tiers below 12 GB of VRAM or 24 GB of RAM.",
     "MIT", (ANALYZE, GENERATE), ("acestep-v15-base-Q4_K_M.gguf",)),
    ("ace-dit-base-Q8_0", "Performer",
     "Base DiT, Q8_0: as ace-dit-base-Q4_K_M, for GPUs with at least 12 GB of VRAM and CPUs with at least 24 GB of RAM.",
     "MIT", (ANALYZE, GENERATE), ("acestep-v15-base-Q8_0.gguf",)),
    ("ace-dit-turbo-Q4_K_M", "Sketch performer",
     "Turbo DiT, Q4_K_M: text2music in 8 steps when there is no song (text_then_extract).",
     "MIT", (GENERATE,), ("acestep-v15-turbo-Q4_K_M.gguf",)),
    ("ace-dit-turbo-Q8_0", "Sketch performer",
     "Turbo DiT, Q8_0: as ace-dit-turbo-Q4_K_M, for the tiers that use Q8_0.",
     "MIT", (GENERATE,), ("acestep-v15-turbo-Q8_0.gguf",)),
)


class ManifestError(Exception):
    """The repository does not provide what the manifest needs."""


def get_json(url: str):
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
    with urllib.request.urlopen(request, timeout=TIMEOUT_S) as response:
        return json.load(response)


def current_commit() -> str:
    commit = get_json(f"{API}/{REPOSITORY}").get("sha")
    if not isinstance(commit, str) or len(commit) != 40:
        raise ManifestError("the API returned no commit for the repository")
    return commit


def file_index(commit: str) -> dict[str, dict]:
    """{file name: {"size", "sha256"}} for the files at `commit` that are stored with Git LFS."""
    entries = get_json(f"{API}/{REPOSITORY}/tree/{commit}")
    index = {}
    for entry in entries:
        lfs = entry.get("lfs")
        if entry.get("type") == "file" and isinstance(lfs, dict):
            index[entry["path"]] = {"size": int(lfs["size"]), "sha256": str(lfs["oid"])}
    return index


def build_manifest(commit: str) -> dict:
    index = file_index(commit)
    sets = []
    for set_id, display_name, description, licence, jobs, names in SETS:
        files = []
        for name in names:
            if name not in index:
                raise ManifestError(f"{name} is not in {REPOSITORY} at {commit}")
            files.append({
                "name": name,
                "url": RESOLVE.format(repository=REPOSITORY, commit=commit, name=urllib.parse.quote(name)),
                "size": index[name]["size"],
                "sha256": index[name]["sha256"],
            })
        sets.append({"id": set_id, "display_name": display_name, "description": description, "licence": licence,
                     "used_by": list(jobs), "files": files})
    return {"format": 1, "repository": REPOSITORY, "commit": commit, "sets": sets}


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def download_headers(url: str) -> dict[str, str]:
    """Headers of the pinned download URL (a redirect to the file store); the redirect is not followed."""
    opener = urllib.request.build_opener(NoRedirect)
    request = urllib.request.Request(url, method="HEAD", headers={"User-Agent": USER_AGENT})
    try:
        with opener.open(request, timeout=TIMEOUT_S) as response:
            return {k.lower(): v for k, v in response.headers.items()}
    except urllib.error.HTTPError as error:
        if error.code in (301, 302, 303, 307, 308):
            return {k.lower(): v for k, v in error.headers.items()}
        raise


def check_manifest(path: pathlib.Path) -> int:
    manifest = json.loads(path.read_text(encoding="utf-8"))
    index = file_index(manifest["commit"])
    problems = []
    for model_set in manifest["sets"]:
        for entry in model_set["files"]:
            recorded = index.get(entry["name"])
            if recorded is None:
                problems.append(f"{entry['name']}: no longer in the repository tree at {manifest['commit']}")
                continue
            if (recorded["size"], recorded["sha256"]) != (entry["size"], entry["sha256"]):
                problems.append(f"{entry['name']}: size or SHA-256 differs from the repository tree")
            headers = download_headers(entry["url"])
            if headers.get("x-linked-size") != str(entry["size"]):
                problems.append(f"{entry['name']}: download reports size {headers.get('x-linked-size')}")
            if headers.get("x-linked-etag", "").strip('"') != entry["sha256"]:
                problems.append(f"{entry['name']}: download reports a different SHA-256")
    for problem in problems:
        print(f"FAIL {problem}")
    files = sum(len(s["files"]) for s in manifest["sets"])
    print(f"make_manifest: checked {files} files at {manifest['commit']}, {len(problems)} problem(s)")
    return 1 if problems else 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=pathlib.Path, default=DEFAULT_OUT, help="manifest file")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--commit", help="repository commit to pin (default: the current commit)")
    group.add_argument("--check", action="store_true", help="check the existing manifest against the repository")
    args = parser.parse_args(argv)
    try:
        if args.check:
            return check_manifest(args.out)
        commit = args.commit or current_commit()
        manifest = build_manifest(commit)
    except (urllib.error.URLError, OSError, ValueError, KeyError, ManifestError) as error:
        print(f"make_manifest: {error}", file=sys.stderr)
        return 1
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(manifest, indent=1) + "\n", encoding="utf-8", newline="\n")
    total = sum(f["size"] for s in manifest["sets"] for f in s["files"])
    print(f"make_manifest: {len(manifest['sets'])} sets, {total / 1e9:.2f} GB, commit {commit} -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
