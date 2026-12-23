#!/usr/bin/env python3
"""Keep docs/roadmap/failing_tests.md to current failures only (TODO-5367).

Checks:
  * the file stays short (history belongs in docs/roadmap/todo_archive/);
  * every bullet under `## Open Failures` names an exact ctest test
    (``- `PrimeStruct_...`: note``);
  * each listed test is registered and currently fails - a listed test that
    passes is a stale entry and fails this check;
  * the managed `## Current Failures` block that scripts/compile.sh rewrites lists
    at most MAX_MANAGED_FAILURES cases. A run whose ctest was stopped (a signal, a full disk) leaves the previous
    run's LastTestsFailed.log behind, and compile.sh publishes that file's entries as this run's failures; hundreds of
    entries are such a log, not hundreds of bugs, and the block must be restored with `git checkout` instead of
    committed (TODO-6380).

Usage: check_failing_tests_doc.py --build-dir build-release [--root DIR] [--ctest ctest]
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ctest_scratch import scratch_ctest_dir  # noqa: E402

MAX_LINES = 150
BULLET = re.compile(r"^- `([^`]+)`")
MAX_MANAGED_FAILURES = 25
MANAGED_START = "<!-- compile.sh:failing-tests:start -->"
MANAGED_END = "<!-- compile.sh:failing-tests:end -->"
MANAGED_ENTRY = re.compile(r"^  - `")


def open_failures(text: str) -> list[str]:
    match = re.search(r"^## Open Failures\s*\n(.*?)(?=^## |\Z)", text, re.MULTILINE | re.DOTALL)
    if not match:
        return []
    return [m.group(1) for line in match.group(1).split("\n") if (m := BULLET.match(line))]


def managed_failure_count(text: str) -> int:
    """Number of failing-case entries in the block compile.sh rewrites."""
    start = text.find(MANAGED_START)
    end = text.find(MANAGED_END)
    if start < 0 or end < start:
        return 0
    return sum(1 for line in text[start:end].split("\n") if MANAGED_ENTRY.match(line))


def check(text: str, run_test) -> list[str]:
    """`run_test(name) -> (returncode, output)`; injectable for tests."""
    problems = []
    lines = text.count("\n") + 1
    if lines > MAX_LINES:
        problems.append(f"docs/roadmap/failing_tests.md has {lines} lines (max {MAX_LINES}); move history to docs/roadmap/todo_archive/")
    managed = managed_failure_count(text)
    if managed > MAX_MANAGED_FAILURES:
        problems.append(
            f"the compile.sh block lists {managed} failing cases (max {MAX_MANAGED_FAILURES}); an aborted ctest run "
            "leaves a stale LastTestsFailed.log that compile.sh copies here: restore the file with git checkout")
    if "## Open Failures" not in text:
        problems.append("missing `## Open Failures` section")
    for name in open_failures(text):
        code, output = run_test(name)
        if "No tests were found" in output:
            problems.append(f"{name}: not a registered ctest test")
        elif code == 0:
            problems.append(f"{name}: passes now; remove it from Open Failures")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--ctest", default="ctest")
    args = parser.parse_args()

    def run_test(name: str) -> tuple[int, str]:
        # A scratch copy: ctest rewrites LastTest.log and LastTestsFailed.log of the directory it runs in, which would
        # clobber the log of the gate that is running this check.
        with scratch_ctest_dir(args.build_dir.resolve()) as scratch:
            result = subprocess.run(
                [args.ctest, "--test-dir", str(scratch), "-R", f"^{re.escape(name)}$", "--no-tests=error"],
                text=True, capture_output=True, check=False,
            )
        return result.returncode, result.stdout + result.stderr

    text = (args.root / "docs" / "roadmap" / "failing_tests.md").read_text(encoding="utf-8")
    problems = check(text, run_test)
    if problems:
        print("failing_tests.md check failed:")
        for problem in problems:
            print(f"  {problem}")
        return 1
    print("failing_tests.md lists only current failures")
    return 0


if __name__ == "__main__":
    sys.exit(main())
