#!/usr/bin/env python3
"""The raise lint skips the files docs/guides/CodeExamples.md classes as bridge or substrate code.

The list is kept in compiler/driver/src/RaiseLintExemptions.cpp (`ExemptPatterns`). This check fails when it differs from the
document's "Internal implementation, bridge, or substrate-oriented code:" list or when an exempted pattern no longer matches any
file or directory on disk, so the documented boundary and the lint cannot drift apart or retain dead paths.
"""

import argparse
import re
import sys
from pathlib import Path

DOC_HEADING = "Internal implementation, bridge, or substrate-oriented code:"


def documented_patterns(text: str) -> list[str]:
    lines = text.splitlines()
    try:
        start = lines.index(DOC_HEADING)
    except ValueError:
        raise SystemExit(f"docs/guides/CodeExamples.md: heading not found: {DOC_HEADING}")
    patterns = []
    for line in lines[start + 1 :]:
        match = re.fullmatch(r"- `([^`]+)`", line)
        if match is None:
            break
        pattern = match.group(1)
        # The document names a directory as `dir/*`; the lint writes `dir/`.
        if pattern.endswith("/*"):
            pattern = pattern[:-1]
        if pattern not in patterns:
            patterns.append(pattern)
    return patterns


def coded_patterns(text: str) -> list[str]:
    block = re.search(r"ExemptPatterns\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if block is None:
        raise SystemExit("RaiseLintExemptions.cpp: ExemptPatterns not found")
    return re.findall(r'"([^"]+)"', block.group(1))


def pattern_exists(root: Path, pattern: str) -> bool:
    if pattern.endswith("/"):
        target = root / pattern.rstrip("/")
        return target.is_dir()
    if pattern.endswith("*"):
        prefix = pattern[:-1]
        if "/" in prefix:
            parent_rel, name_prefix = prefix.rsplit("/", 1)
            parent = root / parent_rel
        else:
            parent = root
            name_prefix = prefix
        if not parent.is_dir():
            return False
        return any(entry.name.startswith(name_prefix) for entry in parent.iterdir())
    return (root / pattern).is_file()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", default=".")
    args = parser.parse_args()
    root = Path(args.root)
    documented = documented_patterns((root / "docs/guides/CodeExamples.md").read_text())
    coded = coded_patterns((root / "compiler/driver/src/RaiseLintExemptions.cpp").read_text())
    if not documented:
        print("docs/guides/CodeExamples.md: the bridge/substrate list is empty", file=sys.stderr)
        return 1
    if sorted(documented) != sorted(coded):
        print("the raise lint exemptions differ from docs/guides/CodeExamples.md", file=sys.stderr)
        for pattern in sorted(set(documented) - set(coded)):
            print(f"  documented, not in the lint: {pattern}", file=sys.stderr)
        for pattern in sorted(set(coded) - set(documented)):
            print(f"  in the lint, not documented: {pattern}", file=sys.stderr)
        return 1
    missing = [pattern for pattern in coded if not pattern_exists(root, pattern)]
    if missing:
        print("raise lint exemptions match no existing path on disk", file=sys.stderr)
        for pattern in missing:
            print(f"  missing: {pattern}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
