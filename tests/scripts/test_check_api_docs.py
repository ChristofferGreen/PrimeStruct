#!/usr/bin/env python3
"""Self-test for scripts/checks/check_api_docs.py."""

from __future__ import annotations

import argparse
import importlib.util
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True


def _write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def _make_tree(
    root: Path,
    readme_extra: str = "",
    module_text: str | None = None,
    include_index_row: bool = True,
) -> None:
    _write(root / "stdlib" / "std" / "demo" / "demo.prime", "line1\nline2\nline3\n")
    _write(root / "tools" / "api_doc_viewer" / "index.html", "<!doctype html><title>demo</title>\n")
    _write(root / "docs" / "Doxyfile", "PROJECT_NAME = Demo\n")
    _write(root / "docs" / "api" / "cpp-embed.md", "# C++ Embed\n")
    row = "| [demo](std/demo.md) | 1 | 1 |\n" if include_index_row else ""
    _write(root / "docs" / "api" / "README.md", f"# API\n\n{row}{readme_extra}\n")
    if module_text is None:
        module_text = "# demo\n\n[source](../../../stdlib/std/demo/demo.prime#L2)\n"
    _write(root / "docs" / "api" / "std" / "demo.md", module_text)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    repo = parser.parse_args().repo_root.resolve()
    spec = importlib.util.spec_from_file_location("check_api_docs", repo / "scripts" / "checks" / "check_api_docs.py")
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)

    failures: list[str] = []

    def expect(condition: bool, message: str) -> None:
        if not condition:
            failures.append(message)

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        _make_tree(root)
        expect(module.find_problems(root) == [], "consistent api docs tree passes")

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        _make_tree(root, include_index_row=False)
        problems = module.find_problems(root)
        expect(any("not linked" in p for p in problems), "missing index entry is reported")

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        _make_tree(root, readme_extra="[broken](std/missing.md)")
        problems = module.find_problems(root)
        expect(any("missing" in p for p in problems), "broken link is reported")

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        _make_tree(
            root,
            module_text="# demo\n\n[source](../../../stdlib/std/demo/demo.prime#L99)\n",
        )
        problems = module.find_problems(root)
        expect(any("out of range" in p for p in problems), "out-of-range source line is reported")

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        _make_tree(
            root,
            module_text="# demo\n\n### `/std/demo/__psatomic_load_i64`\n",
        )
        problems = module.find_problems(root)
        expect(any("leaked internal intrinsic" in p for p in problems), "leaked __ps intrinsic is reported")

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        _make_tree(
            root,
            module_text="# demo\n\n### `/std/demo/soaColumns2New`\n",
        )
        problems = module.find_problems(root)
        expect(any("leaked soaColumns substrate symbol" in p for p in problems), "leaked soaColumns symbol is reported")

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        _make_tree(
            root,
            module_text="# demo\n\n### `/std/demo/SoaColumns3`\n",
        )
        problems = module.find_problems(root)
        expect(any("leaked soaColumns substrate symbol" in p for p in problems), "leaked SoaColumns symbol is reported")

    if failures:
        print("api docs self-test failed:")
        for failure in failures:
            print(f"  {failure}")
        return 1
    print("api docs self-test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
