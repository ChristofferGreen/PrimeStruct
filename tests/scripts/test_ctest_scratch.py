#!/usr/bin/env python3
"""Self-test for scripts/checks/ctest_scratch.py (TODO-6380).

A ctest run inside the scratch copy must leave the build directory's Testing/Temporary logs untouched, and the copy
must carry the test definitions of nested directories.
"""

from __future__ import annotations

import argparse
import importlib.util
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--ctest", default=shutil.which("ctest") or "ctest")
    args = parser.parse_args()
    repo = args.repo_root.resolve()
    spec = importlib.util.spec_from_file_location("ctest_scratch", repo / "scripts" / "checks" / "ctest_scratch.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    failures = []

    def expect(condition, message):
        if not condition:
            failures.append(message)

    with tempfile.TemporaryDirectory(prefix="ctest-scratch-test-") as name:
        build = Path(name)
        (build / "sub").mkdir()
        (build / "CTestTestfile.cmake").write_text('add_test(top "true")\nsubdirs("sub")\n')
        (build / "sub" / "CTestTestfile.cmake").write_text('add_test(nested "false")\n')
        (build / "unrelated.txt").write_text("not copied\n")
        logs = build / "Testing" / "Temporary"
        logs.mkdir(parents=True)
        (logs / "LastTest.log").write_text("the gate's log\n")
        (logs / "LastTestsFailed.log").write_text("1:the_gates_failure\n")

        with module.scratch_ctest_dir(build) as scratch:
            expect((scratch / "sub" / "CTestTestfile.cmake").is_file(), "nested test definitions are copied")
            expect(not (scratch / "unrelated.txt").exists(), "other files are not copied")
            expect(not (scratch / "Testing").exists(), "the logs are not copied")
            listed = subprocess.run([args.ctest, "--test-dir", str(scratch), "-N"], text=True, capture_output=True)
            expect("Test #1: top" in listed.stdout and "Test #2: nested" in listed.stdout,
                   "the copy lists both tests: %r" % listed.stdout)
            ran = subprocess.run([args.ctest, "--test-dir", str(scratch), "-R", "^nested$"], text=True,
                                 capture_output=True)
            expect(ran.returncode != 0, "a failing test fails in the copy")
            kept = scratch
        expect(not kept.exists(), "the scratch directory is removed on exit")
        expect((logs / "LastTest.log").read_text() == "the gate's log\n", "LastTest.log is untouched")
        expect((logs / "LastTestsFailed.log").read_text() == "1:the_gates_failure\n",
               "LastTestsFailed.log is untouched")

        # The same commands in the build directory itself do replace the log: this is what the scratch copy avoids.
        subprocess.run([args.ctest, "--test-dir", str(build), "-N"], capture_output=True)
        expect((logs / "LastTest.log").read_text() != "the gate's log\n", "ctest -N in place rewrites LastTest.log")

    if failures:
        for failure in failures:
            print(f"FAIL: {failure}", file=sys.stderr)
        return 1
    print("ctest_scratch self-test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
