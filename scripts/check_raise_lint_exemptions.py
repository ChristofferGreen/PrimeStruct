#!/usr/bin/env python3
"""The raise lint skips the files docs/guides/CodeExamples.md classes as bridge or substrate code.

The list is kept in compiler/driver/src/RaiseLintExemptions.cpp (`ExemptPatterns`). This check fails when it differs from the
document's "Internal implementation, bridge, or substrate-oriented code:" list, so the documented boundary and the lint
cannot drift apart.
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
        # The lint holds the experimental collection files as one prefix.
        pattern = re.sub(r"collections/experimental_[a-z_]+\.prime", "collections/experimental_*", pattern)
        if pattern not in patterns:
            patterns.append(pattern)
    return patterns


def coded_patterns(text: str) -> list[str]:
    block = re.search(r"ExemptPatterns\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if block is None:
        raise SystemExit("RaiseLintExemptions.cpp: ExemptPatterns not found")
    return re.findall(r'"([^"]+)"', block.group(1))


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
    return 0


if __name__ == "__main__":
    sys.exit(main())
