#!/usr/bin/env python3
"""Fetch pinned LVGL and dr_libs sources declared in cmake/Dependencies.cmake.

Populates build/deps-only/_deps/{lvgl-src,dr_libs-src} so ESP-IDF builds can
consume the exact same revisions as desktop CMake without requiring a host
desktop configure (which fails before /opt/esp/idf/export.sh in CI containers).
"""

from __future__ import annotations

import argparse
import pathlib
import re
import shutil
import subprocess
import sys
from typing import Dict, Tuple

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEPS_CMAKE = ROOT / "cmake" / "Dependencies.cmake"

# Required sources and sentinel files matched against esp32s3/resolve_deps.cmake.
REQUIRED_DEPS: Dict[str, str] = {
    "lvgl": "CMakeLists.txt",
    "dr_libs": "dr_mp3.h",
}

DECLARE_RE = re.compile(
    r"FetchContent_Declare\(\s*([A-Za-z0-9_]+)\s*(.*?)\s*\)",
    re.DOTALL,
)
REPO_RE = re.compile(r"\bGIT_REPOSITORY\s+([^\s)]+)")
TAG_RE = re.compile(r"\bGIT_TAG\s+([^\s)]+)")
SHA40_RE = re.compile(r"^[0-9a-fA-F]{40}$")


def parse_dependencies(cmake_path: pathlib.Path) -> Dict[str, Tuple[str, str]]:
    text = cmake_path.read_text(encoding="utf-8")
    deps: Dict[str, Tuple[str, str]] = {}
    for match in DECLARE_RE.finditer(text):
        name, body = match.group(1), match.group(2)
        if name not in REQUIRED_DEPS:
            continue
        repo_match = REPO_RE.search(body)
        tag_match = TAG_RE.search(body)
        if not repo_match or not tag_match:
            raise ValueError(f"{name}: missing GIT_REPOSITORY or GIT_TAG in {cmake_path}")
        deps[name] = (repo_match.group(1), tag_match.group(1))
    missing = [name for name in REQUIRED_DEPS if name not in deps]
    if missing:
        raise ValueError(f"Missing FetchContent declarations in {cmake_path}: {', '.join(missing)}")
    return deps


def run_git(*args: str, cwd: pathlib.Path | None = None) -> None:
    cmd = ["git", *args]
    res = subprocess.run(cmd, cwd=cwd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"Command failed ({res.returncode}): {' '.join(cmd)}")


def fetch_dep(name: str, repo: str, tag: str, dest: pathlib.Path, sentinel: str, force: bool) -> None:
    sentinel_path = dest / sentinel
    if sentinel_path.is_file() and not force:
        print(f"SKIP {name}: already present at {dest} ({tag})")
        return

    if dest.exists():
        shutil.rmtree(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)

    print(f"FETCH {name}: {repo} @ {tag} -> {dest}")
    if SHA40_RE.match(tag):
        dest.mkdir(parents=True, exist_ok=True)
        run_git("init", "-q", cwd=dest)
        run_git("remote", "add", "origin", repo, cwd=dest)
        run_git("fetch", "--depth", "1", "origin", tag, cwd=dest)
        run_git("checkout", "-q", "FETCH_HEAD", cwd=dest)
    else:
        run_git(
            "-c",
            "advice.detachedHead=false",
            "clone",
            "--depth",
            "1",
            "--branch",
            tag,
            repo,
            str(dest),
        )

    if not sentinel_path.is_file():
        raise RuntimeError(f"Expected sentinel missing after fetching {name}: {sentinel_path}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--dest",
        type=pathlib.Path,
        default=ROOT / "build" / "deps-only" / "_deps",
        help="Destination _deps directory (default: build/deps-only/_deps)",
    )
    parser.add_argument(
        "--check-only",
        action="store_true",
        help="Parse and print pinned dependencies without cloning",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Re-fetch even if sentinel files already exist",
    )
    args = parser.parse_args()

    deps = parse_dependencies(DEPS_CMAKE)
    if args.check_only:
        for name, (repo, tag) in deps.items():
            print(f"OK {name}: {repo} @ {tag}")
        return 0

    for name, sentinel in REQUIRED_DEPS.items():
        repo, tag = deps[name]
        fetch_dep(name, repo, tag, args.dest / f"{name}-src", sentinel, args.force)
    print("All pinned ESP32-S3 dependencies are ready.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:  # noqa: BLE001
        print(f"ERROR: {exc}", file=sys.stderr)
        raise SystemExit(1)
