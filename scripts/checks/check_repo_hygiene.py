#!/usr/bin/env python3
"""Fail when generated scratch artifacts are tracked by git (TODO-6870).

Tests write their outputs under the build-local scratch root
(`primec::testing::testScratchPath`, `.primec_test_scratch/`), never into the
repository. This check keeps scratch output from creeping back into the index:
no tracked file may live under a scratch directory (`primec_tests/`,
`.claude-run/`, `.primec_test_scratch/`, `.primec_test_cache/`) or be a
serialized IR dump (`*.psir`) or a Finder `.DS_Store` file. A BSD `sed -i -e`
backup (`name.ext-e`) is rejected too, and no tracked file under `docs/` may
hold a merge conflict marker line (`<<<<<<<` or `>>>>>>>`). No source or
emitted-output file (`*.cpp`, `*.h`, `*.prime`, ...) may sit at the repository
root, where a stray `--emit` output lands (TODO-7983).
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path, PurePosixPath

SCRATCH_DIRS = ("primec_tests", ".claude-run", ".primec_test_scratch", ".primec_test_cache")
SCRATCH_SUFFIXES = (".psir",)
SCRATCH_NAMES = (".DS_Store",)
SED_BACKUP_SUFFIX = "-e"
CONFLICT_MARKERS = ("<<<<<<<", ">>>>>>>")
CONFLICT_CHECKED_DIRS = ("docs",)
ROOT_SOURCE_SUFFIXES = (".cpp", ".cc", ".c", ".h", ".hpp", ".prime", ".ll", ".s")


def is_sed_backup(name: str) -> bool:
    """`sed -i -e` on BSD/macOS keeps the original as `<name>-e`."""
    if not name.endswith(SED_BACKUP_SUFFIX):
        return False
    stem = name[: -len(SED_BACKUP_SUFFIX)]
    return "." in stem.lstrip(".")


def conflict_marker_lines(text: str) -> list[int]:
    lines = []
    for number, line in enumerate(text.splitlines(), start=1):
        for marker in CONFLICT_MARKERS:
            if line == marker or line.startswith(marker + " "):
                lines.append(number)
                break
    return lines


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
        elif is_sed_backup(name):
            problems.append(f"{path}: tracked sed backup file")
        elif len(parts) == 1 and name.endswith(ROOT_SOURCE_SUFFIXES):
            problems.append(f"{path}: tracked source file at the repository root (likely emitted output)")
    return problems


def find_conflict_markers(root: Path, paths: list[str]) -> list[str]:
    problems = []
    for path in sorted(paths):
        parts = PurePosixPath(path).parts
        if not parts or parts[0] not in CONFLICT_CHECKED_DIRS:
            continue
        try:
            text = (root / path).read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        for number in conflict_marker_lines(text):
            problems.append(f"{path}:{number}: merge conflict marker")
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
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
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
    markers = find_conflict_markers(root, paths)
    if markers:
        print("Merge conflict markers in tracked docs (resolve the conflict):")
        for problem in markers:
            print(f"  {problem}")
    if problems or markers:
        return 1
    print(f"check_repo_hygiene: {len(paths)} tracked files, no scratch artifacts or conflict markers")
    return 0


if __name__ == "__main__":
    sys.exit(main())
