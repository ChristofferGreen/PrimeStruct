"""Which sources each CMake target compiles, and the rule that a target compiles only its own component's sources.

A target belongs to the component whose directory holds the CMakeLists.txt that defines it (see
architecture_layers.py). Its sources are read from the `add_library` / `add_executable` call, through the
`set(VAR ...)`, `list(APPEND VAR ...)` and `list(TRANSFORM VAR PREPEND ...)` commands that build the source lists, in
the order the top-level CMakeLists.txt adds its subdirectories. Conditions are not evaluated: every branch counts,
so a source that only one configuration compiles is still checked.

A source that lies in another component is an error unless a `[[source_exceptions]]` entry of architecture.toml
names the target and the file (or the whole component), says why, and points at the TODO that removes it.
Sources outside every component (tools/, tests/) belong to no component and are not checked.
"""

from __future__ import annotations

import posixpath
import re
from dataclasses import dataclass, field
from pathlib import Path

import architecture_layers

COMMAND_RE = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
VARIABLE_RE = re.compile(r"\$\{([A-Za-z_]\w*)\}")
TARGET_KEYWORDS = {"STATIC", "SHARED", "MODULE", "OBJECT", "INTERFACE", "EXCLUDE_FROM_ALL", "WIN32", "MACOSX_BUNDLE"}
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".m", ".mm"}


@dataclass
class SourceException:
    name: str
    target: str
    files: list[str]
    components: list[str]
    reason: str
    todo: str
    used_files: set[str] = field(default_factory=set)
    used_components: set[str] = field(default_factory=set)


def load_source_exceptions(data: dict, display: str, depends: dict[str, list[str]], seen_names: set[str],
                           errors: list[str]) -> list[SourceException]:
    found: list[SourceException] = []
    for index, table in enumerate(data.get("source_exceptions", [])):
        where = f"{display}: source_exceptions[{index}]"
        name = architecture_layers._text(table, "name", where, errors)
        where = f"{display}: source exception '{name}'"
        if name in seen_names:
            errors.append(f"{where}: duplicate exception name")
        seen_names.add(name)
        files = architecture_layers._string_list(table, "files", where, errors)
        components = architecture_layers._string_list(table, "components", where, errors)
        if not files and not components:
            errors.append(f"{where}: name at least one file or component")
        for component in components:
            if component not in depends:
                errors.append(f"{where}: {component} is not a declared component")
        todo = architecture_layers._text(table, "todo", where, errors)
        if todo and not architecture_layers.TODO_ID_RE.match(todo):
            errors.append(f"{where}: 'todo' must be a TODO-NNNN id")
        found.append(SourceException(name, architecture_layers._text(table, "target", where, errors), files,
                                     components, architecture_layers._text(table, "reason", where, errors), todo))
    return found


def split_commands(text: str) -> list[tuple[str, list[str]]]:
    """The commands of a CMake file as (lower-case name, arguments); quoted arguments lose their quotes."""
    commands: list[tuple[str, list[str]]] = []
    position = 0
    while True:
        match = COMMAND_RE.search(text, position)
        if match is None:
            return commands
        index = match.end()
        depth = 1
        arguments: list[str] = []
        current = ""
        quoted = False
        while index < len(text) and depth > 0:
            char = text[index]
            if quoted:
                if char == '"':
                    quoted = False
                else:
                    current += char
            elif char == '"':
                quoted = True
            elif char == "(":
                depth += 1
                current += char
            elif char == ")":
                depth -= 1
                if depth > 0:
                    current += char
            elif char.isspace():
                if current:
                    arguments.append(current)
                    current = ""
            else:
                current += char
            index += 1
        if current:
            arguments.append(current)
        commands.append((match.group(1).lower(), arguments))
        position = index


def _expand(token: str, variables: dict[str, list[str]], directory: str) -> list[str] | None:
    """The list a token expands to, or None when it names a variable nobody has set."""
    replaced = token.replace("${CMAKE_CURRENT_SOURCE_DIR}", directory).replace("${CMAKE_SOURCE_DIR}", ".")
    match = VARIABLE_RE.fullmatch(replaced)
    if match:
        return variables.get(match.group(1))
    if VARIABLE_RE.search(replaced):
        return None
    return [replaced]


def target_sources(root: Path, components: list[str]) -> tuple[dict[str, tuple[str, list[str]]], list[str]]:
    """target -> (defining CMakeLists.txt, sources as repository paths), and the sources that could not be resolved."""
    variables: dict[str, list[str]] = {}
    targets: dict[str, tuple[str, list[str]]] = {}
    unresolved: list[str] = []
    visited: set[str] = set()

    def visit(directory: str) -> None:
        if directory in visited:
            return
        visited.add(directory)
        cmake_file = root / directory / "CMakeLists.txt"
        if not cmake_file.is_file():
            return
        rel = f"{directory}/CMakeLists.txt" if directory != "." else "CMakeLists.txt"
        text = architecture_layers.strip_cmake_comments(cmake_file.read_text(encoding="utf-8"))
        for command, arguments in split_commands(text):
            if command == "add_subdirectory" and arguments:
                child = posixpath.normpath(posixpath.join(directory, arguments[0]))
                if child.startswith(architecture_layers.COMPONENT_ROOTS):
                    visit(child)
            elif command == "set" and arguments:
                values: list[str] = []
                for token in arguments[1:]:
                    if token == "PARENT_SCOPE" or token == "CACHE":
                        break
                    values.extend(_expand(token, variables, directory) or [])
                variables[arguments[0]] = values
            elif command == "list" and len(arguments) >= 3 and arguments[0] == "APPEND":
                added: list[str] = []
                for token in arguments[2:]:
                    added.extend(_expand(token, variables, directory) or [])
                variables[arguments[1]] = variables.get(arguments[1], []) + added
            elif command == "list" and len(arguments) >= 4 and arguments[:1] == ["TRANSFORM"] and arguments[2] == "PREPEND":
                prefix = (_expand(arguments[3], variables, directory) or [""])[0]
                variables[arguments[1]] = [prefix + item for item in variables.get(arguments[1], [])]
            elif command in {"add_library", "add_executable"} and arguments and rel.startswith(
                    architecture_layers.COMPONENT_ROOTS):
                sources: list[str] = []
                for token in arguments[1:]:
                    if token in TARGET_KEYWORDS:
                        continue
                    if "$<" in token:
                        continue
                    expanded = _expand(token, variables, directory)
                    if expanded is None:
                        unresolved.append(f"{rel}: target {arguments[0]}: cannot resolve source list {token}")
                        continue
                    sources.extend(posixpath.normpath(item) for item in expanded
                                   if Path(item).suffix in SOURCE_SUFFIXES)
                targets.setdefault(arguments[0], (rel, sources))

    if (root / "CMakeLists.txt").is_file():
        visit(".")
    for cmake_file in architecture_layers.cmake_files(root):
        visit(cmake_file.parent.relative_to(root).as_posix())
    return targets, unresolved


def check_target_sources(manifest, root: Path, components: list[str], targets: dict[str, str]) -> tuple[list[str], int]:
    """Every target compiles only sources of the component that defines it, unless a source exception allows it.
    Returns the violations and the number of sources an exception allowed."""
    sources_of, violations = target_sources(root, components)
    violations = list(violations)
    excepted = 0
    for target in sorted(sources_of):
        rel, sources = sources_of[target]
        owner = targets.get(target) or architecture_layers.component_of(rel, components)
        for source in sources:
            source_component = architecture_layers.component_of(source, components)
            if source_component is None or source_component == owner:
                continue
            allowed = False
            for exception in manifest.source_exceptions:
                if exception.target != target:
                    continue
                if source in exception.files:
                    exception.used_files.add(source)
                    allowed = True
                elif source_component in exception.components:
                    exception.used_components.add(source_component)
                    allowed = True
            if allowed:
                excepted += 1
            else:
                violations.append(
                    f"{rel}: target {target} ({owner}) compiles {source}, which belongs to {source_component}; "
                    f"a target compiles only its own component's sources ({manifest.path} [[source_exceptions]])"
                )
    return violations, excepted


def stale_source_exceptions(manifest) -> list[str]:
    stale: list[str] = []
    for exception in manifest.source_exceptions:
        for file in exception.files:
            if file not in exception.used_files:
                stale.append(f"{manifest.path}: source exception '{exception.name}' no longer needs file {file}; "
                             f"remove it")
        for component in exception.components:
            if component not in exception.used_components:
                stale.append(f"{manifest.path}: source exception '{exception.name}' no longer needs component "
                             f"{component}; remove it")
    return stale
