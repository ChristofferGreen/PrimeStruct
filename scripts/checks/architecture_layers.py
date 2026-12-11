"""The component dependency DAG of architecture.toml and the checks scripts/checks/check_include_layers.py runs against it.

architecture.toml declares every component (a directory under compiler/ or runtime/, with compiler/backends/<name>
counting as one component each) and the components it may depend on. Two kinds of edge are checked:

- `#include` edges: a source or header of component A that includes a header of component B (A != B) needs B in
  A's `depends`, and the header must be one of B's public headers (B/include/); a private header of another component is
  never a legal include.
- CMake link edges: a target defined in a CMakeLists.txt of component A that links a target defined by component B
  needs the same declaration. A target belongs to the component whose directory holds the CMakeLists.txt that
  defines it, whatever sources it compiles.

An edge the manifest does not allow is an error unless a named `[[exceptions]]` or `[[link_exceptions]]` entry
records it. Exceptions are narrow (they name headers or files) and must be used: an unused one is stale.
"""

from __future__ import annotations

import re
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

COMPONENT_ROOTS = ("compiler/", "runtime/")
# compiler/backends/ is a grouping directory: every child of it is its own component.
GROUPING_DIRECTORIES = {"compiler/backends"}
TODO_ID_RE = re.compile(r"^TODO-\d{4,}$")
ADD_TARGET_RE = re.compile(r"\badd_(?:library|executable)\s*\(\s*([A-Za-z_][\w.+-]*)")
LINK_RE = re.compile(r"\btarget_link_libraries\s*\(\s*([A-Za-z_][\w.+-]*)\s+([^)]*)\)")
LINK_KEYWORDS = {"PUBLIC", "PRIVATE", "INTERFACE"}
PLAIN_TARGET_RE = re.compile(r"^[A-Za-z_][\w.+-]*$")


@dataclass
class IncludeException:
    name: str
    source: str
    target: str
    includes: list[str]
    files: list[str]
    reason: str
    todo: str
    used_includes: set[str] = field(default_factory=set)
    used_files: set[str] = field(default_factory=set)


@dataclass
class LinkException:
    name: str
    source_target: str
    link_target: str
    reason: str
    todo: str
    used: bool = False


@dataclass
class Manifest:
    path: str
    depends: dict[str, list[str]]
    exceptions: list[IncludeException]
    link_exceptions: list[LinkException]
    source_exceptions: list = field(default_factory=list)


def discover_components(root: Path) -> list[str]:
    """Every directory that is a component today: a child of compiler/ or runtime/ (children of grouping directories
    instead of the grouping directory itself)."""
    found: list[str] = []
    for component_root in ("compiler", "runtime"):
        base = root / component_root
        if not base.is_dir():
            continue
        for child in sorted(base.iterdir()):
            if not child.is_dir():
                continue
            rel = f"{component_root}/{child.name}"
            if rel in GROUPING_DIRECTORIES:
                found.extend(f"{rel}/{grandchild.name}" for grandchild in sorted(child.iterdir()) if grandchild.is_dir())
            else:
                found.append(rel)
    return found


def component_of(rel_path: str, components: list[str]) -> str | None:
    best: str | None = None
    for component in components:
        if rel_path.startswith(component + "/") and (best is None or len(component) > len(best)):
            best = component
    return best


def _string_list(table: dict, key: str, where: str, errors: list[str]) -> list[str]:
    value = table.get(key, [])
    if not isinstance(value, list) or not all(isinstance(item, str) for item in value):
        errors.append(f"{where}: '{key}' must be a list of strings")
        return []
    return list(value)


def _text(table: dict, key: str, where: str, errors: list[str]) -> str:
    value = table.get(key, "")
    if not isinstance(value, str) or not value.strip():
        errors.append(f"{where}: '{key}' must be a non-empty string")
        return ""
    return value


def _find_cycle(depends: dict[str, list[str]]) -> list[str] | None:
    state: dict[str, int] = {}
    stack: list[str] = []

    def visit(node: str) -> list[str] | None:
        state[node] = 1
        stack.append(node)
        for upstream in sorted(depends.get(node, [])):
            if state.get(upstream, 0) == 1:
                return stack[stack.index(upstream):] + [upstream]
            if state.get(upstream, 0) == 0:
                cycle = visit(upstream)
                if cycle:
                    return cycle
        stack.pop()
        state[node] = 2
        return None

    for node in sorted(depends):
        if state.get(node, 0) == 0:
            cycle = visit(node)
            if cycle:
                return cycle
    return None


def load_manifest(path: Path, root: Path, components_on_disk: list[str]) -> tuple[Manifest | None, list[str]]:
    errors: list[str] = []
    display = path.name
    try:
        display = path.relative_to(root).as_posix()
    except ValueError:
        pass
    if not path.is_file():
        return None, [f"{display}: the architecture manifest is missing"]
    try:
        data = tomllib.loads(path.read_text(encoding="utf-8"))
    except tomllib.TOMLDecodeError as error:
        return None, [f"{display}: {error}"]

    depends: dict[str, list[str]] = {}
    components = data.get("components", {})
    if not isinstance(components, dict):
        return None, [f"{display}: [components] must be a table"]
    for name in sorted(components):
        table = components[name]
        if not isinstance(table, dict):
            errors.append(f"{display}: components.{name} must be a table")
            continue
        depends[name] = _string_list(table, "depends", f"{display}: components.{name}", errors)
    for name in components_on_disk:
        if name not in depends:
            errors.append(f"{display}: component directory {name} is not declared in [components]")
    for name in sorted(depends):
        if name not in components_on_disk:
            errors.append(f"{display}: declared component {name} has no directory")
        for upstream in depends[name]:
            if upstream == name:
                errors.append(f"{display}: component {name} depends on itself")
            elif upstream not in depends:
                errors.append(f"{display}: component {name} depends on undeclared component {upstream}")
    cycle = _find_cycle({name: [up for up in ups if up in depends] for name, ups in depends.items()})
    if cycle:
        errors.append(f"{display}: the declared dependencies form a cycle: {' -> '.join(cycle)}")

    exceptions: list[IncludeException] = []
    seen_names: set[str] = set()
    for index, table in enumerate(data.get("exceptions", [])):
        where = f"{display}: exceptions[{index}]"
        name = _text(table, "name", where, errors)
        where = f"{display}: exception '{name}'"
        if name in seen_names:
            errors.append(f"{where}: duplicate exception name")
        seen_names.add(name)
        source = _text(table, "from", where, errors)
        target = _text(table, "to", where, errors)
        for end in (source, target):
            if end and end not in depends:
                errors.append(f"{where}: {end} is not a declared component")
        includes = _string_list(table, "includes", where, errors)
        if not includes:
            errors.append(f"{where}: 'includes' must name at least one header")
        todo = _text(table, "todo", where, errors)
        if todo and not TODO_ID_RE.match(todo):
            errors.append(f"{where}: 'todo' must be a TODO-NNNN id")
        exceptions.append(IncludeException(name, source, target, includes, _string_list(table, "files", where, errors),
                                           _text(table, "reason", where, errors), todo))

    link_exceptions: list[LinkException] = []
    for index, table in enumerate(data.get("link_exceptions", [])):
        where = f"{display}: link_exceptions[{index}]"
        name = _text(table, "name", where, errors)
        where = f"{display}: link exception '{name}'"
        if name in seen_names:
            errors.append(f"{where}: duplicate exception name")
        seen_names.add(name)
        todo = _text(table, "todo", where, errors)
        if todo and not TODO_ID_RE.match(todo):
            errors.append(f"{where}: 'todo' must be a TODO-NNNN id")
        link_exceptions.append(LinkException(name, _text(table, "from_target", where, errors),
                                             _text(table, "to_target", where, errors),
                                             _text(table, "reason", where, errors), todo))
    import architecture_sources

    source_exceptions = architecture_sources.load_source_exceptions(data, display, depends, seen_names, errors)
    return Manifest(display, depends, exceptions, link_exceptions, source_exceptions), errors


def public_header_index(root: Path, components: list[str]) -> tuple[dict[str, str], list[str]]:
    """Maps the spelling a source uses ("primec/<area>/Header.h") to the component whose include/ holds it."""
    index: dict[str, str] = {}
    errors: list[str] = []
    for component in components:
        include_dir = root / component / "include"
        if not include_dir.is_dir():
            continue
        for header in sorted(include_dir.rglob("*")):
            if not header.is_file():
                continue
            spelling = header.relative_to(include_dir).as_posix()
            if spelling in index:
                errors.append(f"public header {spelling} exists in both {index[spelling]} and {component}")
            else:
                index[spelling] = component
    return index, errors


def resolve_include(rel_path: str, include: str, repo_path: str, index: dict[str, str],
                    components: list[str]) -> tuple[str | None, bool]:
    """The component an include reaches and whether it is one of that component's public headers.
    `repo_path` is the include as a repository path (see check_include_layers.resolve_repo_include_path)."""
    if repo_path == include and include in index:
        return index[include], True
    owner = component_of(repo_path, components)
    if owner is None:
        return None, False
    return owner, repo_path.startswith(owner + "/include/")


def _find_exception(manifest: Manifest, source: str, target: str, rel_path: str, spelling: str, repo_path: str):
    for exception in manifest.exceptions:
        if exception.source != source or exception.target != target:
            continue
        if exception.files and rel_path not in exception.files:
            continue
        for header in (spelling, repo_path):
            if header in exception.includes:
                return exception, header
    return None, ""


def check_include_edges(manifest: Manifest, components: list[str], index: dict[str, str], includes,
                        resolve_repo_path, covered_elsewhere) -> tuple[list[str], int]:
    """Include edges between components. `includes` yields (file, line, spelling); `covered_elsewhere(file, target)`
    is true for a private include another check already reports. Returns the violations and the number of include
    edges an exception allowed."""
    violations: list[str] = []
    excepted = 0
    for rel_path, lineno, spelling in includes:
        source = component_of(rel_path, components)
        if source is None:
            continue
        repo_path = resolve_repo_path(rel_path, spelling)
        target, public = resolve_include(rel_path, spelling, repo_path, index, components)
        if target is None or target == source:
            continue
        declared = target in manifest.depends.get(source, [])
        if declared and public:
            continue
        if declared and covered_elsewhere(rel_path, target):
            continue
        exception, header = _find_exception(manifest, source, target, rel_path, spelling, repo_path)
        if exception is not None:
            exception.used_includes.add(header)
            exception.used_files.add(rel_path)
            excepted += 1
            continue
        if not declared:
            violations.append(
                f"{rel_path}:{lineno}: component {source} must not depend on {target} (includes {spelling}); "
                f"{manifest.path} does not list it in depends"
            )
        else:
            violations.append(
                f"{rel_path}:{lineno}: {spelling} is a private header of {target}; another component may include "
                f"only its include/ headers"
            )
    return violations, excepted


def stale_exceptions(manifest: Manifest) -> list[str]:
    stale: list[str] = []
    for exception in manifest.exceptions:
        if not exception.used_includes:
            stale.append(f"{manifest.path}: stale exception '{exception.name}' allows no include edge any more; "
                         f"remove it")
            continue
        for header in exception.includes:
            if header not in exception.used_includes:
                stale.append(f"{manifest.path}: exception '{exception.name}' no longer needs {header}; remove it")
        for file in exception.files:
            if file not in exception.used_files:
                stale.append(f"{manifest.path}: exception '{exception.name}' no longer needs file {file}; remove it")
    for link_exception in manifest.link_exceptions:
        if not link_exception.used:
            stale.append(f"{manifest.path}: stale link exception '{link_exception.name}' "
                         f"({link_exception.source_target} -> {link_exception.link_target}); remove it")
    import architecture_sources

    return stale + architecture_sources.stale_source_exceptions(manifest)


def cmake_files(root: Path) -> list[Path]:
    found: list[Path] = []
    for component_root in ("compiler", "runtime"):
        found.extend(sorted((root / component_root).glob("**/CMakeLists.txt")))
    return found


def strip_cmake_comments(text: str) -> str:
    return re.sub(r"#[^\n]*", "", text)


def link_edges(root: Path, components: list[str]) -> tuple[dict[str, str], list[tuple[str, str, str]]]:
    """The targets defined under compiler/ and runtime/ (target -> component of the defining CMakeLists.txt) and the
    target_link_libraries edges among them as (file, from target, to target), in a stable order."""
    targets: dict[str, str] = {}
    texts: list[tuple[str, str]] = []
    for cmake_file in cmake_files(root):
        rel = cmake_file.relative_to(root).as_posix()
        text = strip_cmake_comments(cmake_file.read_text(encoding="utf-8"))
        texts.append((rel, text))
        owner = component_of(rel, components)
        if owner is None:
            continue
        for match in ADD_TARGET_RE.finditer(text):
            targets.setdefault(match.group(1), owner)
    edges: list[tuple[str, str, str]] = []
    for rel, text in texts:
        for match in LINK_RE.finditer(text):
            source = match.group(1)
            if source not in targets:
                continue
            for token in match.group(2).split():
                if token in LINK_KEYWORDS or not PLAIN_TARGET_RE.match(token) or token not in targets:
                    continue
                edges.append((rel, source, token))
    return targets, edges


def check_link_edges(manifest: Manifest, targets: dict[str, str],
                     edges: list[tuple[str, str, str]]) -> tuple[list[str], int]:
    violations: list[str] = []
    excepted = 0
    for rel, source, target in edges:
        source_component, target_component = targets[source], targets[target]
        if source_component == target_component or target_component in manifest.depends.get(source_component, []):
            continue
        matched = False
        for exception in manifest.link_exceptions:
            if exception.source_target == source and exception.link_target == target:
                exception.used = True
                matched = True
                excepted += 1
        if not matched:
            violations.append(
                f"{rel}: target {source} ({source_component}) links {target} ({target_component}), which "
                f"{source_component} must not depend on; {manifest.path} does not list it in depends"
            )
    return violations, excepted

