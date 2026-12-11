#!/usr/bin/env python3
"""Audit `scripts/...` citations in live docs (TODO-7340).

A live doc that names `scripts/<path>.sh|py|md` must name a file that exists, so a reader (or an agent) can
run what the doc says. History is exempt: the finished-work log, its archive and the dated progress log
record paths as they were when the work happened.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

EXEMPT = (
    "docs/roadmap/todo_archive/",
    "docs/roadmap/todo_finished.md",
    "docs/roadmap/todo_log.md",
)
ROOT_DOCS = ("README.md", "AGENTS.md")
PATH_RE = re.compile(r"(?<![\w./-])(?:\./)?(scripts/[A-Za-z0-9_./-]*[A-Za-z0-9_]\.(?:sh|py|md))\b")


def live_docs(root: Path) -> list[Path]:
    docs = [root / name for name in ROOT_DOCS if (root / name).is_file()]
    for path in sorted((root / "docs").rglob("*.md")):
        rel = path.relative_to(root).as_posix()
        if not rel.startswith(EXEMPT):
            docs.append(path)
    return docs


def missing_citations(root: Path) -> list[str]:
    problems: list[str] = []
    for path in live_docs(root):
        rel = path.relative_to(root).as_posix()
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            for cited in sorted(set(PATH_RE.findall(line))):
                if not (root / cited).is_file():
                    problems.append(f"{rel}:{number}: {cited} does not exist")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    root = parser.parse_args().root.resolve()
    problems = missing_citations(root)
    if problems:
        print("doc script path audit failed:")
        for problem in problems:
            print(f"  {problem}")
        return 1
    print("doc script path audit passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
