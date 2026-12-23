#!/usr/bin/env python3
"""Check generated API documentation integrity without invoking primec.

Verifies that:
  * docs/api/README.md, docs/api/cpp-embed.md, tools/api_doc_viewer/index.html,
    and docs/Doxyfile exist;
  * every docs/api/std/*.md file is linked from docs/api/README.md and every
    std/*.md link in docs/api/README.md points to an existing file;
  * every relative markdown link in docs/api/README.md, docs/api/cpp-embed.md,
    and docs/api/std/*.md resolves to an existing file;
  * `#L<line>` fragments on source links are within the target file's line count.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

API_DIR = "docs/api"
API_README = "docs/api/README.md"
API_STD_DIR = "docs/api/std"
API_CPP_EMBED = "docs/api/cpp-embed.md"
VIEWER_HTML = "tools/api_doc_viewer/index.html"
DOXYFILE = "docs/Doxyfile"

LINK_RE = re.compile(r"(?<!\!)\[[^\]]*\]\(([^)\s]+)\)")
LINE_FRAG_RE = re.compile(r"^L(\d+)(?:-L?(\d+))?$")
STD_LINK_RE = re.compile(r"\(std/([A-Za-z0-9_./-]+\.md)\)")
LEAKED_INTRINSIC_RE = re.compile(r"(?<![A-Za-z0-9_])__ps[A-Za-z0-9_]*")
LEAKED_SOA_SUBSTRATE_RE = re.compile(r"(?<![A-Za-z0-9_])[Ss]oaColumns\d+[A-Za-z0-9_]*")


def _line_count(path: Path, cache: dict[Path, int]) -> int:
    if path not in cache:
        cache[path] = len(path.read_text(encoding="utf-8", errors="replace").splitlines())
    return cache[path]


def _check_links(path: Path, root: Path, line_cache: dict[Path, int]) -> list[str]:
    problems: list[str] = []
    text = path.read_text(encoding="utf-8")
    in_fence = False
    for number, line in enumerate(text.splitlines(), 1):
        stripped = line.lstrip()
        if stripped.startswith("```"):
            in_fence = not in_fence
            continue
        if in_fence:
            continue
        for target in LINK_RE.findall(line):
            if re.match(r"^[a-z][a-z0-9+.-]*:", target):
                continue
            file_part, _, fragment = target.partition("#")
            resolved = path if not file_part else (path.parent / file_part).resolve()
            where = f"{path.relative_to(root).as_posix()}:{number}"
            if not resolved.exists():
                problems.append(f"{where}: link target does not exist: {target}")
                continue
            if fragment:
                match = LINE_FRAG_RE.match(fragment)
                if match:
                    start_line = int(match.group(1))
                    end_line = int(match.group(2)) if match.group(2) else start_line
                    total = _line_count(resolved, line_cache)
                    if start_line < 1 or start_line > total or end_line < start_line or end_line > total:
                        problems.append(
                            f"{where}: source line fragment #{fragment} out of range "
                            f"(1..{total}) for {target}"
                        )
    return problems


def _check_leaked_internals(path: Path, root: Path) -> list[str]:
    problems: list[str] = []
    text = path.read_text(encoding="utf-8")
    rel = path.relative_to(root).as_posix()
    for number, line in enumerate(text.splitlines(), 1):
        intrinsic = LEAKED_INTRINSIC_RE.search(line)
        if intrinsic:
            problems.append(f"{rel}:{number}: leaked internal intrinsic: {intrinsic.group(0)}")
        soa = LEAKED_SOA_SUBSTRATE_RE.search(line)
        if soa:
            problems.append(f"{rel}:{number}: leaked soaColumns substrate symbol: {soa.group(0)}")
    return problems


def find_problems(root: Path) -> list[str]:
    problems: list[str] = []
    for rel in (API_README, API_CPP_EMBED, VIEWER_HTML, DOXYFILE):
        if not (root / rel).is_file():
            problems.append(f"missing required file: {rel}")

    readme_path = root / API_README
    std_dir = root / API_STD_DIR
    if not readme_path.is_file() or not std_dir.is_dir():
        if not std_dir.is_dir():
            problems.append(f"missing directory: {API_STD_DIR}")
        return problems

    readme_text = readme_path.read_text(encoding="utf-8")
    indexed = set(STD_LINK_RE.findall(readme_text))
    present = {p.relative_to(std_dir).as_posix() for p in sorted(std_dir.rglob("*.md"))}

    for name in sorted(present - indexed):
        problems.append(f"{API_STD_DIR}/{name}: not linked from {API_README}")
    for name in sorted(indexed - present):
        problems.append(f"{API_README}: lists missing std module doc std/{name}")

    line_cache: dict[Path, int] = {}
    pages: list[Path] = [readme_path]
    cpp_path = root / API_CPP_EMBED
    if cpp_path.is_file():
        pages.append(cpp_path)
    std_pages = sorted(std_dir.rglob("*.md"))
    pages.extend(std_pages)

    for page in pages:
        problems.extend(_check_links(page, root, line_cache))
    for page in std_pages:
        problems.extend(_check_leaked_internals(page, root))
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    root = parser.parse_args().root.resolve()
    problems = find_problems(root)
    if problems:
        print("api docs check failed:")
        for problem in problems:
            print(f"  {problem}")
        return 1
    std_count = len(list((root / API_STD_DIR).rglob("*.md")))
    print(f"api docs check passed ({std_count} stdlib module pages)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
