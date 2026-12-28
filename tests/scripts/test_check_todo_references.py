#!/usr/bin/env python3
"""Self-test for scripts/checks/check_todo_references.py (TODO-5396)."""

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
    spec = importlib.util.spec_from_file_location("check_todo_references", repo / "scripts" / "checks" / "check_todo_references.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    failures: list[str] = []

    def expect(condition: bool, message: str) -> None:
        if not condition:
            failures.append(message)

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "docs" / "roadmap" / "todo_archive").mkdir(parents=True)
        (root / "compiler").mkdir()
        (root / "runtime").mkdir()
        (root / "docs" / "roadmap" / "todo.md").write_text("- [ ] TODO-1: open\n  - mentions TODO-2 in prose\n", encoding="utf-8")
        (root / "docs" / "roadmap" / "todo_archive" / "2026-10.md").write_text("- [x] TODO-2: done\n", encoding="utf-8")
        (root / "compiler" / "a.cpp").write_text("// TODO-1 open\n// TODO-2 done\n// TODO-9 nowhere\n", encoding="utf-8")
        open_ids, archived = module.known_ids(root)
        expect(open_ids == {"1"} and archived == {"2"}, "ids are read from todo.md and the archive")
        dangling, closed = module.scan(root, open_ids, archived)
        expect(len(dangling) == 1 and "TODO-9" in dangling[0], "an unknown id is dangling")
        expect(closed == 1, "an archived id counts as a closed citation")

    expect(module.evaluate([], module.BASELINE_CLOSED_CITATIONS) == [], "the baseline count passes")
    expect(module.evaluate([], module.BASELINE_CLOSED_CITATIONS + 1) != [], "growth past the baseline fails")
    expect(module.evaluate([], module.BASELINE_CLOSED_CITATIONS - 1) == [], "shrinking never fails")
    expect(module.evaluate(["x"], module.BASELINE_CLOSED_CITATIONS) == ["x"], "dangling ids fail")

    valid_todo = """### Queue Summary

| ID | Title | Status | Track |
| --- | --- | --- | --- |
| TODO-1 | One | ready | track-a |
| TODO-2 | Two | blocked | track-b |

### Ready Now

- TODO-1 (track-a): One

### Immediate Next 10

1. TODO-1

### Priority Lanes

- Lane A: ready TODO-1; blocked TODO-2 (after TODO-1)

### Execution Queue

1. TODO-1 -> TODO-2

### Task Blocks

- [ ] TODO-1: One
  - owner: ai
  - status: ready
  - parallel_track: track-a

- [ ] TODO-2: Two
  - owner: ai
  - status: blocked
  - blocked_on: TODO-1
  - parallel_track: track-b
"""
    expect(module.validate_todo_queues(valid_todo) == [], "valid queue passes")

    # Ready Now > 8
    nine_rows = "\n".join(f"| TODO-{i} | T{i} | ready | t{i} |" for i in range(1, 10))
    nine_ready = "\n".join(f"- TODO-{i} (t{i}): T{i}" for i in range(1, 10))
    nine_blocks = "\n".join(
        f"- [ ] TODO-{i}: T{i}\n  - owner: ai\n  - status: ready\n  - parallel_track: t{i}\n" for i in range(1, 10)
    )
    too_many = f"### Queue Summary\n\n| ID | Title | Status | Track |\n| --- | --- | --- | --- |\n{nine_rows}\n\n### Ready Now\n\n{nine_ready}\n\n### Task Blocks\n\n{nine_blocks}\n"
    expect(any("exceed cap of 8" in p for p in module.validate_todo_queues(too_many)), "Ready Now > 8 fails")

    # Claimed item in Ready Now
    claimed_ready = valid_todo.replace(
        "- [ ] TODO-1: One\n  - owner: ai\n  - status: ready",
        "- [~] TODO-1: One\n  - owner: ai\n  - status: ready\n  - claimed_by: worker (branch), 2026-12-28",
    )
    expect(any("claimed" in p for p in module.validate_todo_queues(claimed_ready)), "claimed item in Ready Now fails")

    # Queue Summary mismatch
    summary_mismatch = valid_todo.replace("| TODO-1 | One | ready | track-a |", "| TODO-1 | One | deferred | wrong |")
    mismatch_problems = module.validate_todo_queues(summary_mismatch)
    expect(any("status is 'deferred'" in p for p in mismatch_problems), "Queue Summary status mismatch fails")
    expect(any("track is 'wrong'" in p for p in mismatch_problems), "Queue Summary track mismatch fails")

    # Closed TODO in Priority Lanes / Execution Queue
    closed_lane = valid_todo.replace(
        "- Lane A: ready TODO-1; blocked TODO-2 (after TODO-1)",
        "- Lane A: ready TODO-1; blocked TODO-2 (after TODO-999)",
    ).replace("1. TODO-1 -> TODO-2", "1. TODO-1 -> TODO-2 -> TODO-888")
    lane_problems = module.validate_todo_queues(closed_lane)
    expect(any("Priority Lanes" in p and "TODO-999" in p for p in lane_problems), "closed TODO in Priority Lanes fails")
    expect(any("Execution Queue" in p and "TODO-888" in p for p in lane_problems), "closed TODO in Execution Queue fails")

    # Stale closed blocked_on
    stale_blocked = valid_todo.replace("  - blocked_on: TODO-1", "  - blocked_on: TODO-777")
    expect(any("blocked_on cites TODO-777" in p for p in module.validate_todo_queues(stale_blocked)),
           "stale closed blocked_on fails")

    if failures:
        print("todo reference self-test failed:")
        for failure in failures:
            print(f"  {failure}")
        return 1
    print("todo reference self-test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
