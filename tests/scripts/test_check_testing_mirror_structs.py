#!/usr/bin/env python3
"""Self-test for scripts/checks/check_testing_mirror_structs.py (no duplicated lowerer headers)."""

from __future__ import annotations

import argparse
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_selftest_support import Checks, run, write  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    repo = parser.parse_args().repo_root.resolve()
    checks = Checks("testing mirror headers")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        write(root / "compiler/ir/include/primec/ir_lowerer/A.h", "#pragma once\n")
        write(root / "compiler/ir/lowerer/B.h", "#pragma once\n")
        write(root / "tests/support/Umbrella.h", "#pragma once\n")
        result = run(repo, "checks/check_testing_mirror_structs.py", "--root", str(root))
        checks.expect(result.returncode == 0, f"distinct headers pass: {result.stdout}")
        write(root / "tests/support/ir_lowerer/B.h", "// Test seam (TODO-6875)\n#include \"compiler/ir/lowerer/B.h\"\n")
        result = run(repo, "checks/check_testing_mirror_structs.py", "--root", str(root))
        checks.expect(result.returncode == 0, f"a forwarding seam header is not a mirror: {result.stdout}")
        write(root / "tests/support/ir_lowerer_helpers/A.h", "#pragma once\n")
        result = run(repo, "checks/check_testing_mirror_structs.py", "--root", str(root))
        checks.expect(result.returncode == 1 and "A.h exists twice" in result.stdout, "a duplicated basename fails")
    return checks.finish()


if __name__ == "__main__":
    sys.exit(main())
