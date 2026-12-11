#!/usr/bin/env python3

from __future__ import annotations

import argparse
import posixpath
import re
import sys
from pathlib import Path

import architecture_includes
import architecture_layers
import architecture_sources


# The lowerer entry point other components may include; every other lowerer header is private to compiler/ir/lowerer/
# (TODO-6875). IrLowerer.h itself is public under compiler/ir/include/primec/ir/.
PUBLIC_LOWERER_HEADERS = {"IrLowererLegacyCollectionBranchCounters.h"}
# tests/support/ is the one test seam that may reach into the components' private sources: it forwards private headers to the tests, which
# include them only through tests/support/ (anything else under tests/ needs an allowlist entry).
TEST_SEAM_PREFIX = "tests/support/"
# A component (compiler/<name>/, runtime/<name>/) keeps its public headers in include/primec/ and everything else
# (src/, lowerer/, hir/) private (TODO-6876).
PUBLIC_HEADER_RE = re.compile(r"^(?:compiler|runtime)/.+?/include/primec/")
COMPONENT_ROOTS = ("compiler/", "runtime/")
TARGET_INCLUDE_RE = re.compile(r"target_include_directories\s*\(\s*(\S+)\s+([^)]*)\)")
INCLUDE_KEYWORDS = {"PUBLIC", "PRIVATE", "INTERFACE", "SYSTEM", "BEFORE", "AFTER"}
INCLUDE_RE = re.compile(r'^\s*#include\s*[<"]([^">]+)[">]')
SCANNED_SUFFIXES = {".h", ".hpp", ".cpp", ".cc", ".cxx"}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Check PrimeStruct include-layer guardrails.")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2], help="repository root")
    parser.add_argument(
        "--allowlist",
        type=Path,
        default=Path(__file__).resolve().with_name("include_layer_allowlist.txt"),
        help="allowlist for private include-layer dependencies",
    )
    parser.add_argument(
        "--manifest",
        type=Path,
        default=None,
        help="component dependency manifest (default: architecture.toml under --root)",
    )
    return parser.parse_args()


def is_public_header(rel_path: str) -> bool:
    return PUBLIC_HEADER_RE.match(rel_path) is not None


def is_private_component_path(rel_path: str) -> bool:
    return rel_path.startswith(COMPONENT_ROOTS) and not is_public_header(rel_path)


def normalize_path(path: Path) -> str:
    return path.as_posix()


def load_allowlist(path: Path) -> list[tuple[str, str]]:
    entries: list[tuple[str, str]] = []
    for lineno, raw_line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        if " -> " not in line:
            raise ValueError(f"{path}:{lineno}: expected '<source> -> <target>'")
        source, target = (part.strip() for part in line.split(" -> ", 1))
        entries.append((source, target))
    return entries


def iter_includes(root: Path):
    scan_roots = [root / "compiler", root / "runtime", root / "tests"]
    for scan_root in scan_roots:
        if not scan_root.exists():
            continue
        for path in sorted(scan_root.rglob("*")):
            if path.suffix not in SCANNED_SUFFIXES or not path.is_file():
                continue
            rel_path = normalize_path(path.relative_to(root))
            for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                match = INCLUDE_RE.match(line)
                if match:
                    yield rel_path, lineno, match.group(1)


def matches_allowlist(include_path: str, allow_target: str) -> bool:
    if allow_target.endswith("/"):
        return include_path.startswith(allow_target)
    return include_path == allow_target


def resolve_repo_include_path(rel_path: str, include_path: str) -> str:
    if include_path.startswith("."):
        return posixpath.normpath(posixpath.join(posixpath.dirname(rel_path), include_path))
    if include_path.startswith("semantics/"):
        return posixpath.normpath(posixpath.join("compiler/sema/src", include_path[len("semantics/"):]))
    return include_path


def check_layout(root: Path) -> list[str]:
    """Private headers must not sit in the public include root."""
    violations: list[str] = []
    for testing in sorted([*root.glob("compiler/**/include/primec/testing"), *root.glob("runtime/**/include/primec/testing")]):
        if testing.is_dir() and any(testing.rglob("*.h")):
            violations.append("include/primec/testing/ must not hold headers: test helpers live in tests/support/")
    lowerer = root / "compiler" / "ir" / "include" / "primec" / "ir_lowerer"
    if lowerer.is_dir():
        for header in sorted(lowerer.rglob("*")):
            if header.is_file() and header.name not in PUBLIC_LOWERER_HEADERS:
                violations.append(
                    f"{normalize_path(header.relative_to(root))}: private lowerer header in the public include root; "
                    "move it beside its .cpp under compiler/ir/lowerer/"
                )
    return violations


def check_cmake_include_dirs(root: Path) -> list[str]:
    """No library may propagate the repository root, a component source directory or tests/ (PUBLIC/INTERFACE); only the
    components' include/ directories are public."""
    violations: list[str] = []
    cmake_files = [root / "CMakeLists.txt", *sorted(root.glob("cmake/*.cmake")), *sorted(root.glob("tests/*.cmake")),
                   *sorted(root.glob("tests/CMakeLists.txt")), *sorted(root.glob("compiler/**/CMakeLists.txt")),
                   *sorted(root.glob("runtime/**/CMakeLists.txt"))]
    for cmake_file in cmake_files:
        if not cmake_file.is_file():
            continue
        text = re.sub(r"#[^\n]*", "", cmake_file.read_text(encoding="utf-8"))
        for match in TARGET_INCLUDE_RE.finditer(text):
            scope = None
            for token in match.group(2).split():
                if token in INCLUDE_KEYWORDS:
                    scope = token if token in {"PUBLIC", "PRIVATE", "INTERFACE"} else scope
                    continue
                if scope not in {"PUBLIC", "INTERFACE"}:
                    continue
                path = re.sub(r"^\$<BUILD_INTERFACE:|>$", "", token).rstrip("/")
                if path in {"${CMAKE_SOURCE_DIR}", "${PROJECT_SOURCE_DIR}"} or (
                    re.search(r"\$\{CMAKE_SOURCE_DIR\}/(compiler|runtime|tests)(/|$)", path)
                    and not path.endswith("/include")
                ):
                    violations.append(
                        f"{normalize_path(cmake_file.relative_to(root))}: target {match.group(1)} exposes {path} "
                        f"as a {scope} include directory; only the components' include/ directories may be public"
                    )
    return violations


def covered_by_lowerer_rule(rel_path: str, target: str) -> bool:
    """The lowerer -> private semantics include has its own message and allowlist below."""
    return rel_path.startswith("compiler/ir/lowerer/") and target == "compiler/sema"


def check_architecture(root: Path, manifest_path: Path, includes: list[tuple[str, int, str]],
                       violations: list[str]) -> str:
    """Checks the include and CMake link edges between components against architecture.toml; appends to
    `violations` and returns the summary line."""
    components = architecture_layers.discover_components(root)
    manifest, errors = architecture_layers.load_manifest(manifest_path, root, components)
    violations.extend(errors)
    if manifest is None:
        return "No architecture manifest."
    index, index_errors = architecture_layers.public_header_index(root, components)
    violations.extend(index_errors)
    include_violations, excepted_includes = architecture_layers.check_include_edges(
        manifest, components, index, includes, resolve_repo_include_path, covered_by_lowerer_rule)
    targets, edges = architecture_layers.link_edges(root, components)
    link_violations, excepted_links = architecture_layers.check_link_edges(manifest, targets, edges)
    source_violations, excepted_sources = architecture_sources.check_target_sources(manifest, root, components, targets)
    violations.extend(include_violations)
    violations.extend(link_violations)
    violations.extend(source_violations)
    violations.extend(architecture_includes.check_component_include_dirs(manifest, root, components))
    violations.extend(architecture_layers.stale_exceptions(manifest))
    return (f"{len(components)} components, {len(edges)} link edges checked; {excepted_includes} include and "
            f"{excepted_links} link edges and {excepted_sources} sources allowed by manifest exceptions.")


def main() -> int:
    args = parse_args()
    root = args.root.resolve()
    allowlist_path = args.allowlist.resolve()
    allowlist = load_allowlist(allowlist_path)
    used_allowlist: set[tuple[str, str]] = set()
    violations: list[str] = check_layout(root) + check_cmake_include_dirs(root)
    includes = list(iter_includes(root))
    summary = check_architecture(root, (args.manifest or root / "architecture.toml").resolve(), includes, violations)

    for rel_path, lineno, include_path in includes:
        repo_include_path = resolve_repo_include_path(rel_path, include_path)
        if is_public_header(rel_path):
            if is_private_component_path(repo_include_path):
                violations.append(
                    f"{rel_path}:{lineno}: public headers must not include private src headers: {include_path}"
                )
            if repo_include_path.startswith("tests/"):
                violations.append(
                    f"{rel_path}:{lineno}: production headers must not include test headers: {include_path}"
                )
            continue

        if rel_path.startswith(COMPONENT_ROOTS):
            if repo_include_path.startswith("tests/"):
                violations.append(
                    f"{rel_path}:{lineno}: production sources must not include test headers: {include_path}"
                )
            if rel_path.startswith("compiler/ir/lowerer/") and repo_include_path.startswith("compiler/sema/src/"):
                matched = False
                for entry in allowlist:
                    allow_source, allow_target = entry
                    if rel_path == allow_source and matches_allowlist(repo_include_path, allow_target):
                        used_allowlist.add(entry)
                        matched = True
                        break
                if not matched:
                    violations.append(
                        f"{rel_path}:{lineno}: lowerer sources must not include private semantics headers: "
                        f"{include_path}"
                    )
            continue

        if rel_path.startswith(TEST_SEAM_PREFIX):
            continue

        if rel_path.startswith("tests/") and is_private_component_path(repo_include_path):
            matched = False
            for entry in allowlist:
                allow_source, allow_target = entry
                if rel_path == allow_source and matches_allowlist(repo_include_path, allow_target):
                    used_allowlist.add(entry)
                    matched = True
                    break
            if not matched:
                violations.append(
                    f"{rel_path}:{lineno}: direct tests -> src include is not allowlisted: {include_path}"
                )

    stale_entries = [entry for entry in allowlist if entry not in used_allowlist]
    for source, target in stale_entries:
        violations.append(
            f"{normalize_path(allowlist_path.relative_to(root))}: stale allowlist entry should be removed: "
            f"{source} -> {target}"
        )

    if violations:
        print("Include-layer check failed:", file=sys.stderr)
        for violation in violations:
            print(f"  - {violation}", file=sys.stderr)
        return 1

    print(
        "Include-layer check passed. "
        f"{len(used_allowlist)} allowlisted private include-layer dependencies remain. {summary}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
