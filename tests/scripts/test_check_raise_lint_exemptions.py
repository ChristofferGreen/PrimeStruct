#!/usr/bin/env python3
"""Self-test for scripts/checks/check_raise_lint_exemptions.py."""

from __future__ import annotations

import argparse
import importlib.util
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True


def _write_fixture(root: Path, doc_items: list[str], code_items: list[str]) -> None:
    doc_path = root / "docs" / "guides" / "CodeExamples.md"
    code_path = root / "compiler" / "driver" / "src" / "RaiseLintExemptions.cpp"
    doc_path.parent.mkdir(parents=True, exist_ok=True)
    code_path.parent.mkdir(parents=True, exist_ok=True)
    doc_lines = ["Internal implementation, bridge, or substrate-oriented code:"]
    doc_lines += [f"- `{item}`" for item in doc_items]
    doc_path.write_text("\n".join(doc_lines) + "\n", encoding="utf-8")
    code_lines = [f'    "{item}",' for item in code_items]
    code_path.write_text(
        "constexpr const char *ExemptPatterns[] = {\n" + "\n".join(code_lines) + "\n};\n",
        encoding="utf-8",
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    repo = parser.parse_args().repo_root.resolve()
    script = repo / "scripts" / "checks" / "check_raise_lint_exemptions.py"
    spec = importlib.util.spec_from_file_location("check_raise_lint_exemptions", script)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    failures: list[str] = []

    def expect(condition: bool, message: str) -> None:
        if not condition:
            failures.append(message)

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "stdlib" / "std" / "bench_non_math").mkdir(parents=True)
        (root / "stdlib" / "std" / "gfx").mkdir(parents=True)
        (root / "stdlib" / "std" / "gfx" / "experimental.prime").write_text("", encoding="utf-8")
        (root / "stdlib" / "std" / "misc").mkdir(parents=True)
        (root / "stdlib" / "std" / "misc" / "internal_a.prime").write_text("", encoding="utf-8")

        expect(module.pattern_exists(root, "stdlib/std/bench_non_math/"), "existing dir matches trailing /")
        expect(module.pattern_exists(root, "stdlib/std/gfx/experimental.prime"), "existing file matches exact path")
        expect(module.pattern_exists(root, "stdlib/std/misc/internal_*"), "existing prefix matches trailing *")
        expect(not module.pattern_exists(root, "stdlib/std/missing/"), "missing dir fails")
        expect(not module.pattern_exists(root, "stdlib/std/gfx/missing.prime"), "missing file fails")
        expect(not module.pattern_exists(root, "stdlib/std/misc/nope_*"), "unmatched prefix fails")

        _write_fixture(
            root,
            ["stdlib/std/bench_non_math/*", "stdlib/std/gfx/experimental.prime", "stdlib/std/misc/internal_*"],
            ["stdlib/std/bench_non_math/", "stdlib/std/gfx/experimental.prime", "stdlib/std/misc/internal_*"],
        )
        ok = subprocess.run([sys.executable, str(script), "--root", str(root)], capture_output=True, text=True)
        expect(ok.returncode == 0, f"matching existing exemptions pass: {ok.stderr}")

        _write_fixture(
            root,
            ["stdlib/std/bench_non_math/*", "stdlib/std/gfx/experimental.prime"],
            ["stdlib/std/bench_non_math/"],
        )
        drift = subprocess.run([sys.executable, str(script), "--root", str(root)], capture_output=True, text=True)
        expect(drift.returncode != 0 and "differ" in drift.stderr, "doc/code drift fails")

        _write_fixture(
            root,
            ["stdlib/std/bench_non_math/*", "stdlib/std/collections/internal_*"],
            ["stdlib/std/bench_non_math/", "stdlib/std/collections/internal_*"],
        )
        missing = subprocess.run([sys.executable, str(script), "--root", str(root)], capture_output=True, text=True)
        expect(missing.returncode != 0 and "missing: stdlib/std/collections/internal_*" in missing.stderr,
               "missing exempted pattern fails with diagnostic")

    if failures:
        print("check_raise_lint_exemptions self-test failed:")
        for failure in failures:
            print(f"  {failure}")
        return 1
    print("check_raise_lint_exemptions self-test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
