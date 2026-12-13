#!/usr/bin/env python3
"""Self-test for scripts/checks/check_native_runtime_blob.py (TODO-7540)."""

from __future__ import annotations

import argparse
import importlib.util
import sys
from pathlib import Path

sys.dont_write_bytecode = True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    repo = parser.parse_args().repo_root.resolve()
    spec = importlib.util.spec_from_file_location(
        "check_native_runtime_blob", repo / "scripts" / "checks" / "check_native_runtime_blob.py"
    )
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    failures = []

    def expect(condition, message):
        if not condition:
            failures.append(message)

    header = (repo / "compiler/backends/native/src/NativeRuntimeBlobData.h").read_text(encoding="utf-8")
    current = module.digest(repo)
    expect(module.check(header, current) == [], "the checked-in blob matches its sources")
    # Negative tests: a source that changed after the blob was generated, and a header without a digest.
    expect(module.check(header, "0" * 64) != [], "a blob older than its sources fails")
    expect(module.check(header.replace("SourceDigest", "OtherName"), current) != [], "a header without a digest fails")

    for message in failures:
        print(f"FAIL: {message}", file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
