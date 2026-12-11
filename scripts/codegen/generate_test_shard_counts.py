#!/usr/bin/env python3
"""Regenerate tests/test_shard_counts.json from the built doctest binaries (TODO-6874).

After adding or removing a doctest `TEST_CASE`:

    ./scripts/compile.sh --release --skip-tests          # builds the doctest binaries
    python3 scripts/codegen/generate_test_shard_counts.py --build-dir build-release
    python3 scripts/codegen/generate_test_inventory.py

CMake reads the manifest at configure time and cuts each group into shards of CASES_PER_SHARD cases, so nothing else
needs editing. Entries of groups this configuration does not register (for example the macOS arm64 native-backend
shards on Linux) are kept; `--prune` drops them.

    --check   exit 1 and print the stale entries instead of writing
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "checks"))
import test_shard_manifest as manifest  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--prune", action="store_true")
    args = parser.parse_args()
    build_dir = args.build_dir.resolve()
    path = args.root.resolve() / manifest.MANIFEST_RELATIVE

    keys = manifest.read_queries(build_dir)
    counts = manifest.count_keys(build_dir, keys)
    current = manifest.read_manifest(path)
    if args.check:
        findings = manifest.find_stale(current, counts)
        for finding in findings:
            print(finding)
        return 1 if findings else 0
    updated = {} if args.prune else dict(current)
    updated.update(counts)
    changed = manifest.write_manifest(path, updated)
    print(f"{'updated' if changed else 'unchanged'} {manifest.MANIFEST_RELATIVE}: {len(counts)} groups counted")
    return 0


if __name__ == "__main__":
    sys.exit(main())
