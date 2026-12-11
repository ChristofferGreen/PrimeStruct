"""The include directories of each CMake target: its own component's and those of its `depends`.

cmake/PrimeStructComponents.cmake reads architecture.toml and gives `primestructUseComponentIncludeDirs()` the job of
setting PRIMESTRUCT_PUBLIC_INCLUDE_DIRS to the include directories of the component whose directory is being
configured, of the components it depends on and of the targets of its [[exceptions]]. A component's CMakeLists.txt must
call it before it defines a target or adds a subdirectory, and no target of a component may name the include directory
of a component outside that set, or use the list of every component (PRIMESTRUCT_ALL_INCLUDE_DIRS).

Trees that do not define the helper (cmake/PrimeStructComponents.cmake missing) are not checked.
"""

from __future__ import annotations

import re
from pathlib import Path

import architecture_layers
import architecture_sources

HELPER = "primestructUseComponentIncludeDirs"
HELPER_FILE = "cmake/PrimeStructComponents.cmake"
FIRST_COMMANDS = {"add_subdirectory", "add_library", "add_executable", "target_include_directories"}
LITERAL_INCLUDE_RE = re.compile(r"\$\{CMAKE_SOURCE_DIR\}/((?:compiler|runtime)/[A-Za-z0-9_/]+?)/include\b")


def visible_components(manifest, component: str) -> set[str]:
    """The components whose include directories a target of `component` may see."""
    seen = {component, *manifest.depends.get(component, [])}
    seen.update(exception.target for exception in manifest.exceptions if exception.source == component)
    return seen


def check_component_include_dirs(manifest, root: Path, components: list[str]) -> list[str]:
    if not (root / HELPER_FILE).is_file():
        return []
    violations: list[str] = []
    for cmake_file in architecture_layers.cmake_files(root):
        rel = cmake_file.relative_to(root).as_posix()
        component = architecture_layers.component_of(rel, components)
        if component is None:
            continue
        text = architecture_layers.strip_cmake_comments(cmake_file.read_text(encoding="utf-8"))
        commands = architecture_sources.split_commands(text)
        if rel == f"{component}/CMakeLists.txt":
            names = [name for name, _ in commands]
            first = next((index for index, name in enumerate(names) if name in FIRST_COMMANDS), len(names))
            if HELPER.lower() not in names[:first]:
                violations.append(
                    f"{rel}: {component} must call {HELPER}() before it adds a subdirectory or defines a target, so "
                    f"its targets see only its own and its depends' include directories"
                )
        allowed = visible_components(manifest, component)
        for name, arguments in commands:
            if name != "target_include_directories":
                continue
            target = arguments[0] if arguments else "?"
            for token in arguments[1:]:
                if "PRIMESTRUCT_ALL_INCLUDE_DIRS" in token:
                    violations.append(
                        f"{rel}: target {target} uses PRIMESTRUCT_ALL_INCLUDE_DIRS; a component target sees only "
                        f"its own and its depends' include directories ({manifest.path})"
                    )
                for match in LITERAL_INCLUDE_RE.finditer(token):
                    other = match.group(1)
                    if other not in allowed:
                        violations.append(
                            f"{rel}: target {target} ({component}) adds the include directory of {other}, which "
                            f"{component} does not depend on ({manifest.path})"
                        )
    return violations
