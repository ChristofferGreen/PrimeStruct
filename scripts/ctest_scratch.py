#!/usr/bin/env python3
"""A throwaway CTest directory for a test that has to run `ctest` itself (TODO-6380).

Every `ctest` invocation, even `--show-only` or `-N`, rewrites `Testing/Temporary/LastTest.log` of its build directory,
and a run that executes tests also rewrites `LastTestsFailed.log`. A test that runs `ctest --test-dir <build dir>` while
the gate's own `ctest` is running therefore replaces the gate's log with a file holding only a start and an end line.
`scratch_ctest_dir` copies only the `CTestTestfile.cmake` tree (test lists use absolute paths) into a temporary
directory; running `ctest` there leaves the real build directory's logs alone.
"""

from __future__ import annotations

import contextlib
import shutil
import tempfile
from pathlib import Path

COPIED_FILES = ("CTestTestfile.cmake", "DartConfiguration.tcl")


def copy_ctest_tree(build_dir: Path, target: Path) -> int:
    """Copies the CTest definition files of `build_dir` into `target`; returns the number of files copied."""
    count = 0
    for source in sorted(build_dir.rglob("*")):
        if source.name not in COPIED_FILES or not source.is_file():
            continue
        destination = target / source.relative_to(build_dir)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
        count += 1
    return count


@contextlib.contextmanager
def scratch_ctest_dir(build_dir: Path):
    """Yields a directory that `ctest --test-dir` can use in place of `build_dir`, removed on exit."""
    with tempfile.TemporaryDirectory(prefix="primestruct-ctest-") as name:
        target = Path(name)
        copy_ctest_tree(Path(build_dir), target)
        yield target
