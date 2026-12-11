#!/usr/bin/env python3
"""Self-test for scripts/checks/check_doc_script_paths.py (TODO-7340)."""

from __future__ import annotations

import argparse
import importlib.util
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    repo = parser.parse_args().repo_root.resolve()
    spec = importlib.util.spec_from_file_location("check_doc_script_paths", repo / "scripts" / "checks" / "check_doc_script_paths.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    failures: list[str] = []

    def expect(condition: bool, message: str) -> None:
        if not condition:
            failures.append(message)

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "scripts" / "dev").mkdir(parents=True)
        (root / "docs" / "roadmap" / "todo_archive").mkdir(parents=True)
        (root / "scripts" / "dev" / "real.sh").write_text("#!/bin/sh\n", encoding="utf-8")
        (root / "docs" / "good.md").write_text("Run `scripts/dev/real.sh` or ./scripts/dev/real.sh.\n", encoding="utf-8")
        (root / "docs" / "roadmap" / "todo_finished.md").write_text("old `scripts/gone.sh`\n", encoding="utf-8")
        (root / "docs" / "roadmap" / "todo_archive" / "2026-09.md").write_text("old `scripts/gone.py`\n", encoding="utf-8")
        (root / "docs" / "roadmap" / "todo_log.md").write_text("old `scripts/gone_too.sh`\n", encoding="utf-8")
        expect(module.missing_citations(root) == [], "existing paths and history files pass")

        (root / "docs" / "bad.md").write_text("line one\nSee `scripts/missing.sh` and ./scripts/dev/also_missing.py.\n", encoding="utf-8")
        (root / "README.md").write_text("Use scripts/readme_missing.sh.\n", encoding="utf-8")
        problems = module.missing_citations(root)
        expect(len(problems) == 3, f"three missing citations are reported, got {problems}")
        expect(any(p.startswith("docs/bad.md:2: scripts/missing.sh") for p in problems), "a missing path names file and line")
        expect(any("scripts/dev/also_missing.py" in p for p in problems), "a ./-prefixed path is checked")
        expect(any(p.startswith("README.md:1:") for p in problems), "README.md is a live doc")

    if failures:
        print("doc script path self-test failed:")
        for failure in failures:
            print(f"  {failure}")
        return 1
    print("doc script path self-test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
