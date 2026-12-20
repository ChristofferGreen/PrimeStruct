#!/usr/bin/env python3
"""Fail when the checked-in native runtime blob is older than the sources it is generated from.

compiler/backends/native/src/NativeRuntimeBlobData.h holds the machine code of runtime/PrimeRt.c; it records the digest
of its inputs (scripts/codegen/generate_native_runtime_blob.py computes it). This check recomputes the digest, so it
needs no arm64-capable compiler; regenerate with `python3 scripts/codegen/generate_native_runtime_blob.py`.
"""

from __future__ import annotations

import argparse
import hashlib
import re
import sys
from pathlib import Path


def digest(root: Path) -> str:
    runtime = root / "compiler" / "backends" / "native" / "src" / "runtime"
    h = hashlib.sha256()
    for path in sorted(runtime.iterdir()):
        if path.suffix in {".c", ".h"}:
            h.update(path.name.encode())
            h.update(path.read_bytes())
    shared = root / "runtime" / "vm" / "include" / "primec" / "runtime" / "VmTextBlockSize.inc"
    h.update(shared.name.encode())
    h.update(shared.read_bytes())
    h.update((root / "scripts" / "codegen" / "generate_native_runtime_blob.py").read_bytes())
    return h.hexdigest()


def check(header_text: str, expected: str) -> list[str]:
    """The problems of a generated header against the digest of the current sources."""
    match = re.search(r'SourceDigest\[\] = "([0-9a-f]{64})"', header_text)
    if match is None:
        return ["the header has no SourceDigest"]
    if match.group(1) != expected:
        return [
            "the native runtime blob is stale: regenerate it with "
            "`python3 scripts/codegen/generate_native_runtime_blob.py` "
            f"(header {match.group(1)[:12]}, sources {expected[:12]})"
        ]
    return []


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    args = parser.parse_args()
    header = args.root / "compiler" / "backends" / "native" / "src" / "NativeRuntimeBlobData.h"
    problems = check(header.read_text(), digest(args.root))
    for problem in problems:
        print(f"{header}: {problem}", file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
