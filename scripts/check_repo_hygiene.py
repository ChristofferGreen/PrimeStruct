#!/usr/bin/env python3
"""Fail when generated scratch artifacts are tracked by git (TODO-6870).

Tests write their outputs under the build-local scratch root
(`primec::testing::testScratchPath`, `.primec_test_scratch/`), never into the
repository. This check keeps scratch output from creeping back into the index:
no tracked file may live under a scratch directory (`primec_tests/`,
`.claude-run/`, `.primec_test_scratch/`, `.primec_test_cache/`) or be a
serialized IR dump (`*.psir`) or a Finder `.DS_Store` file.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path, PurePosixPath

SCRATCH_DIRS = ("primec_tests", ".claude-run", ".primec_test_scratch", ".primec_test_cache")
SCRATCH_SUFFIXES = (".psir",)
SCRATCH_NAMES = (".DS_Store",)


def find_violations(paths: list[str]) -> list[str]:
    problems = []
    for path in sorted(paths):
        parts = PurePosixPath(path).parts
        if not parts:
            continue
        name = parts[-1]
        if any(part in SCRATCH_DIRS for part in parts[:-1]):
            problems.append(f"{path}: tracked file under a scratch directory")
        elif name in SCRATCH_NAMES:
            problems.append(f"{path}: tracked {name} file")
        elif name.endswith(SCRATCH_SUFFIXES):
            problems.append(f"{path}: tracked generated IR dump")
    return problems


def tracked_files(root: Path) -> list[str] | None:
    try:
        result = subprocess.run(
            ["git", "-C", str(root), "ls-files", "-z"], capture_output=True, check=False
        )
    except OSError:
        return None
    if result.returncode != 0:
        return None
    return [entry for entry in result.stdout.decode("utf-8", "replace").split("\0") if entry]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    root = parser.parse_args().root.resolve()
    paths = tracked_files(root)
    if paths is None:
        print(f"check_repo_hygiene: {root} is not a git checkout; skipping")
        return 0
    problems = find_violations(paths)
    if problems:
        print("Tracked scratch artifacts (remove them with `git rm` and write test output under the scratch root):")
        for problem in problems:
            print(f"  {problem}")
        return 1
    print(f"check_repo_hygiene: {len(paths)} tracked files, no scratch artifacts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
