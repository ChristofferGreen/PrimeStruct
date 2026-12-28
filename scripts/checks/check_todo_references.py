#!/usr/bin/env python3
"""Audit TODO-id citations in src/ and include/ comments (TODO-5396).

Every `TODO-NNNN` cited in production code must exist in docs/roadmap/todo.md (open
work) or under docs/roadmap/todo_archive/ (finished work), so a citation is always a
resolvable pointer. Citations of finished ids are history; their count may not
grow past BASELINE_CLOSED_CITATIONS (shrinking is fine; lower the baseline when convenient), which pushes comments toward plain
explanations instead of ticket numbers.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

SCAN_DIRS = ("compiler", "runtime")
BASELINE_CLOSED_CITATIONS = 236
ID_RE = re.compile(r"TODO-(\d+)")
OPEN_STATUSES = {"ready", "blocked", "deferred"}
QUEUE_SECTIONS = ("Ready Now", "Immediate Next 10", "Priority Lanes", "Execution Queue")
MAX_READY_NOW = 8


def known_ids(root: Path) -> tuple[set[str], set[str]]:
    # Open work means a task block header, not any mention (queue text and new
    # leaves quote finished ids, which must not change the finished-id count).
    open_ids = set(re.findall(r"^- \[[ ~]\] TODO-(\d+):", (root / "docs" / "roadmap" / "todo.md").read_text(encoding="utf-8"), re.M))
    archived: set[str] = set()
    for path in sorted((root / "docs" / "roadmap" / "todo_archive").glob("*.md")):
        archived |= set(ID_RE.findall(path.read_text(encoding="utf-8", errors="replace")))
    return open_ids, archived


def _split_sections(todo_text: str) -> dict[str, list[str]]:
    sections: dict[str, list[str]] = {}
    current = ""
    for line in todo_text.splitlines():
        if line.startswith("### "):
            current = line[4:].strip()
            sections.setdefault(current, [])
            continue
        if line.startswith("## "):
            current = ""
            continue
        if current:
            sections[current].append(line)
    return sections


def _parse_open_blocks(todo_text: str) -> tuple[dict[str, dict[str, str]], list[str]]:
    blocks: dict[str, dict[str, str]] = {}
    problems: list[str] = []
    current_id: str | None = None
    for line in todo_text.splitlines():
        header = re.match(r"^- \[([ ~])\] (TODO-\d+):", line)
        if header:
            mark, tid = header.group(1), header.group(2)
            if tid in blocks:
                problems.append(f"duplicate open task block: {tid}")
            blocks[tid] = {"mark": mark}
            current_id = tid
            continue
        if current_id is not None:
            if line.startswith("  - "):
                kv = re.match(r"^  - ([a-z_]+):\s*(.*)$", line)
                if kv:
                    blocks[current_id][kv.group(1)] = kv.group(2).strip()
                continue
            if line.startswith("  "):
                continue
            current_id = None
    return blocks, problems


def validate_todo_queues(todo_text: str) -> list[str]:
    sections = _split_sections(todo_text)
    blocks, problems = _parse_open_blocks(todo_text)
    open_ids = set(blocks.keys())

    # Validate each open task block's fields.
    for tid in sorted(open_ids):
        info = blocks[tid]
        status = info.get("status", "")
        if status not in OPEN_STATUSES:
            problems.append(f"{tid}: status must be one of {sorted(OPEN_STATUSES)}, got {status!r}")
        mark = info.get("mark")
        has_claim = bool(info.get("claimed_by", ""))
        if mark == "~" and not has_claim:
            problems.append(f"{tid}: in-progress '[~]' block must have claimed_by")
        if mark == " " and has_claim:
            problems.append(f"{tid}: unclaimed '[ ]' block must not have claimed_by")
        if status == "blocked":
            blocked_on = info.get("blocked_on", "")
            cited = [f"TODO-{num}" for num in ID_RE.findall(blocked_on)]
            if not cited:
                problems.append(f"{tid}: blocked block must cite at least one TODO-NNNN in blocked_on")
            for ref in cited:
                if ref not in open_ids:
                    problems.append(f"{tid}: blocked_on cites {ref}, which is not an open task block")

    # Validate Queue Summary rows match open task blocks exactly.
    summary_lines = sections.get("Queue Summary", [])
    summary_rows: dict[str, tuple[str, str]] = {}
    for line in summary_lines:
        match = re.match(r"^\| (TODO-\d+) \| .+ \| (\w+) \| ([^|]+?) \|$", line)
        if not match:
            continue
        tid, status, track = match.group(1), match.group(2), match.group(3).strip()
        if tid in summary_rows:
            problems.append(f"Queue Summary: duplicate row for {tid}")
        summary_rows[tid] = (status, track)

    for tid in sorted(open_ids - set(summary_rows.keys())):
        problems.append(f"Queue Summary: missing row for open task {tid}")
    for tid in sorted(set(summary_rows.keys()) - open_ids):
        problems.append(f"Queue Summary: extra row for non-open task {tid}")
    for tid in sorted(open_ids & set(summary_rows.keys())):
        row_status, row_track = summary_rows[tid]
        block_status = blocks[tid].get("status", "")
        block_track = blocks[tid].get("parallel_track", "")
        if row_status != block_status:
            problems.append(f"Queue Summary: {tid} status is {row_status!r}, block has {block_status!r}")
        if row_track != block_track:
            problems.append(f"Queue Summary: {tid} track is {row_track!r}, block has {block_track!r}")

    # Validate Ready Now cap and membership.
    ready_lines = sections.get("Ready Now", [])
    ready_ids = []
    for line in ready_lines:
        match = re.match(r"^- (TODO-\d+)\b", line)
        if match:
            ready_ids.append(match.group(1))
    if len(ready_ids) > MAX_READY_NOW:
        problems.append(f"Ready Now: {len(ready_ids)} items exceed cap of {MAX_READY_NOW}")
    for tid in ready_ids:
        if tid not in blocks:
            problems.append(f"Ready Now: {tid} is not an open task block")
            continue
        if blocks[tid].get("status") != "ready":
            problems.append(f"Ready Now: {tid} has status {blocks[tid].get('status')!r}, expected 'ready'")
        if blocks[tid].get("mark") != " ":
            problems.append(f"Ready Now: {tid} is claimed ('[~]') and must not be listed")

    # Validate all queue sections cite only open task blocks.
    for section_name in QUEUE_SECTIONS:
        for line in sections.get(section_name, []):
            for num in ID_RE.findall(line):
                ref = f"TODO-{num}"
                if ref not in open_ids:
                    problems.append(f"{section_name}: cites {ref}, which is not an open task block")

    return problems


def scan(root: Path, open_ids: set[str], archived: set[str]) -> tuple[list[str], int]:
    dangling: list[str] = []
    closed = 0
    for scan_dir in SCAN_DIRS:
        for path in sorted((root / scan_dir).rglob("*")):
            if path.suffix not in {".cpp", ".h"} or not path.is_file():
                continue
            for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                for ident in ID_RE.findall(line):
                    if ident in open_ids:
                        continue
                    if ident in archived:
                        closed += 1
                    else:
                        dangling.append(f"{path.relative_to(root).as_posix()}:{number}: TODO-{ident} is not in docs/roadmap/todo.md or docs/roadmap/todo_archive/")
    return dangling, closed


def evaluate(dangling: list[str], closed: int) -> list[str]:
    problems = list(dangling)
    if closed > BASELINE_CLOSED_CITATIONS:
        problems.append(f"{closed} citations of finished TODO ids exceed the baseline of {BASELINE_CLOSED_CITATIONS}; "
                        "explain the behavior in the comment instead of citing a ticket")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    root = parser.parse_args().root.resolve()
    open_ids, archived = known_ids(root)
    dangling, closed = scan(root, open_ids, archived)
    problems = evaluate(dangling, closed)
    todo_text = (root / "docs" / "roadmap" / "todo.md").read_text(encoding="utf-8")
    if "### Queue Summary" in todo_text:
        problems.extend(validate_todo_queues(todo_text))
    if problems:
        print("todo reference audit failed:")
        for problem in problems:
            print(f"  {problem}")
        return 1
    hint = f"; lower BASELINE_CLOSED_CITATIONS to {closed}" if closed < BASELINE_CLOSED_CITATIONS else ""
    print(f"todo reference audit passed ({closed} citations of finished ids, baseline {BASELINE_CLOSED_CITATIONS}{hint})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
