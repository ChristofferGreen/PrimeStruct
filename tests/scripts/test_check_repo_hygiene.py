#!/usr/bin/env python3
"""Self-test for scripts/checks/check_repo_hygiene.py (TODO-6870)."""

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
    spec = importlib.util.spec_from_file_location("check_repo_hygiene", repo / "scripts" / "checks" / "check_repo_hygiene.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    failures = []

    def expect(condition, message):
        if not condition:
            failures.append(message)

    expect(module.find_violations(["src/main.cpp", "docs/roadmap/todo.md"]) == [], "ordinary files pass")
    expect(module.find_violations(["primec_tests/out.cpp"]) != [], "a file under primec_tests/ is reported")
    expect(module.find_violations(["a/primec_tests/out.glsl"]) != [], "a nested primec_tests/ dir is reported")
    expect(module.find_violations([".claude-run/log.txt"]) != [], "a file under .claude-run/ is reported")
    expect(module.find_violations([".primec_test_scratch/s/x"]) != [], "a file under the scratch root is reported")
    expect(module.find_violations(["dump.psir"]) != [], "a .psir dump is reported")
    expect(module.find_violations(["docs/.DS_Store"]) != [], "a .DS_Store file is reported")
    expect(module.find_violations(["tests/primec_tests.cpp"]) == [], "a file merely named like a scratch dir passes")
    expect(module.find_violations(["psir_notes.md"]) == [], "a non-.psir name containing psir passes")
    expect(module.find_violations(["docs/roadmap/todo_archive/2026-12.md-e"]) != [], "a sed -i -e backup is reported")
    expect(module.find_violations(["src/x.cpp-e"]) != [], "a sed backup outside docs is reported")
    expect(module.find_violations(["tools/make-e"]) == [], "a name ending in -e without an extension passes")
    expect(module.find_violations(["main.cpp"]) != [], "a source file at the repository root is reported")
    expect(module.find_violations(["out.prime"]) != [], "a .prime file at the repository root is reported")
    expect(module.find_violations(["CMakeLists.txt", "README.md"]) == [], "ordinary root files pass")
    expect(module.conflict_marker_lines("a\n<<<<<<< HEAD\nb\n=======\nc\n>>>>>>> topic\n") == [2, 6],
           "conflict marker lines are reported")
    expect(module.conflict_marker_lines("a\n<<<<<<<\n") == [2], "a bare marker is reported")
    expect(module.conflict_marker_lines("Title\n=======\n  <<<<<<< quoted\n<<<<<<<<x\n") == [],
           "setext underlines, indented and longer runs pass")

    if failures:
        for failure in failures:
            print(f"FAIL: {failure}")
        return 1
    print("check_repo_hygiene self-test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
