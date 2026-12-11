#!/usr/bin/env python3
"""Self-test for the architecture.toml checks of scripts/checks/check_include_layers.py: component include edges, CMake link
edges, manifest exceptions and manifest errors."""

from __future__ import annotations

import argparse
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_selftest_support import Checks, run, write  # noqa: E402

COMPONENTS = (
    '[components."compiler/low"]\ndepends = []\n'
    '[components."compiler/mid"]\ndepends = ["compiler/low"]\n'
    '[components."runtime/top"]\ndepends = ["compiler/low", "compiler/mid"]\n'
)
REVERSE_INCLUDE_EXCEPTION = (
    '[[exceptions]]\nname = "low-uses-mid"\nfrom = "compiler/low"\nto = "compiler/mid"\n'
    'includes = ["primec/mid/Mid.h"]\nreason = "a test"\ntodo = "TODO-9001"\n'
)
REVERSE_LINK_EXCEPTION = (
    '[[link_exceptions]]\nname = "low-links-mid"\nfrom_target = "low_lib"\nto_target = "mid_lib"\n'
    'reason = "a test"\ntodo = "TODO-9002"\n'
)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    repo = parser.parse_args().repo_root.resolve()
    checks = Checks("architecture layers")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        allow = write(root / "allow.txt", "# empty\n")
        manifest = root / "architecture.toml"
        write(manifest, COMPONENTS)
        write(root / "compiler/low/include/primec/low/Low.h", "#pragma once\n")
        write(root / "compiler/low/src/low.cpp", '#include "primec/low/Low.h"\n')
        write(root / "compiler/low/src/Internal.h", "#pragma once\n")
        write(root / "compiler/mid/include/primec/mid/Mid.h", '#pragma once\n#include "primec/low/Low.h"\n')
        write(root / "compiler/mid/src/mid.cpp", '#include "primec/mid/Mid.h"\n#include "primec/low/Low.h"\n')
        write(root / "runtime/top/src/top.cpp", '#include "primec/mid/Mid.h"\n')
        write(root / "compiler/low/CMakeLists.txt", "add_library(low_lib src/low.cpp)\n")
        write(root / "compiler/mid/CMakeLists.txt",
              "add_library(mid_lib src/mid.cpp)\ntarget_link_libraries(mid_lib PUBLIC low_lib)\n")
        write(root / "runtime/top/CMakeLists.txt",
              "add_executable(top src/top.cpp)\ntarget_link_libraries(top PRIVATE\n  mid_lib low_lib  # comment\n)\n")

        def check():
            return run(repo, "checks/check_include_layers.py", "--root", str(root), "--allowlist", str(allow))

        def fails(result, text: str) -> bool:
            return result.returncode == 1 and text in result.stderr

        result = check()
        checks.expect(result.returncode == 0, f"a layered tree passes: {result.stderr}")

        # A reverse include edge: the lower component includes a public header of the higher one.
        write(root / "compiler/low/src/reverse.cpp", '#include "primec/mid/Mid.h"\n')
        result = check()
        checks.expect(fails(result, "compiler/low/src/reverse.cpp:1: component compiler/low must not depend on compiler/mid"),
                      "a reverse include edge fails")

        # An exception covers exactly the header it names, and only while an edge uses it.
        write(manifest, COMPONENTS + REVERSE_INCLUDE_EXCEPTION)
        result = check()
        checks.expect(result.returncode == 0 and "1 include" in result.stdout, f"a named exception allows it: {result.stderr}")
        write(root / "compiler/low/src/reverse2.cpp", '#include "primec/mid/Other.h"\n')
        write(root / "compiler/mid/include/primec/mid/Other.h", "#pragma once\n")
        checks.expect(fails(check(), "reverse2.cpp:1: component compiler/low must not depend on compiler/mid"),
                      "an exception does not cover another header of the same component")
        (root / "compiler/low/src/reverse2.cpp").unlink()
        (root / "compiler/mid/include/primec/mid/Other.h").unlink()
        (root / "compiler/low/src/reverse.cpp").unlink()
        checks.expect(fails(check(), "stale exception 'low-uses-mid'"), "an exception no edge uses is stale")

        # An exception limited to files does not cover other files.
        write(manifest, COMPONENTS + REVERSE_INCLUDE_EXCEPTION.replace(
            "reason", 'files = ["compiler/low/src/allowed.cpp"]\nreason'))
        write(root / "compiler/low/src/allowed.cpp", '#include "primec/mid/Mid.h"\n')
        checks.expect(check().returncode == 0, "an exception limited to a file allows that file")
        write(root / "compiler/low/src/other.cpp", '#include "primec/mid/Mid.h"\n')
        checks.expect(fails(check(), "compiler/low/src/other.cpp:1: component compiler/low must not depend"),
                      "an exception limited to a file does not allow another file")
        (root / "compiler/low/src/other.cpp").unlink()
        (root / "compiler/low/src/allowed.cpp").unlink()
        write(manifest, COMPONENTS)

        # A reverse include edge through a header of a component that is declared upstream is still caught.
        write(root / "compiler/low/include/primec/low/Bad.h", '#include "primec/mid/Mid.h"\n')
        checks.expect(fails(check(), "compiler/low/include/primec/low/Bad.h:1: component compiler/low must not depend"),
                      "a public header with a reverse include fails")
        (root / "compiler/low/include/primec/low/Bad.h").unlink()

        # A declared dependency still has to go through the public headers.
        write(root / "compiler/mid/src/private.cpp", '#include "../../low/src/Internal.h"\n')
        result = check()
        checks.expect(fails(result, "mid/src/private.cpp:1: ../../low/src/Internal.h is a private header of compiler/low"),
                      "a private header of a declared dependency fails")
        write(manifest, COMPONENTS + (
            '[[exceptions]]\nname = "mid-uses-low-internal"\nfrom = "compiler/mid"\nto = "compiler/low"\n'
            'includes = ["compiler/low/src/Internal.h"]\nreason = "a test"\ntodo = "TODO-9003"\n'))
        checks.expect(check().returncode == 0, "an exception names a private header by its repository path")
        write(manifest, COMPONENTS)
        (root / "compiler/mid/src/private.cpp").unlink()

        # Link edges follow the same declarations.
        checks.expect(check().returncode == 0, "the layered link edges pass")
        write(root / "compiler/low/CMakeLists.txt",
              "add_library(low_lib src/low.cpp)\ntarget_link_libraries(low_lib PUBLIC mid_lib)\n")
        result = check()
        checks.expect(fails(result, "target low_lib (compiler/low) links mid_lib (compiler/mid), which compiler/low must not depend on"),
                      "a reverse link edge fails")
        write(manifest, COMPONENTS + REVERSE_LINK_EXCEPTION)
        result = check()
        checks.expect(result.returncode == 0 and "1 link" in result.stdout, f"a link exception allows it: {result.stderr}")
        write(root / "compiler/low/CMakeLists.txt", "add_library(low_lib src/low.cpp)\n")
        checks.expect(fails(check(), "stale link exception 'low-links-mid'"), "a link exception no edge uses is stale")
        write(manifest, COMPONENTS)
        write(root / "compiler/low/CMakeLists.txt",
              "add_library(low_lib src/low.cpp)\ntarget_link_libraries(low_lib PRIVATE top)\n")
        checks.expect(fails(check(), "target low_lib (compiler/low) links top (runtime/top)"),
                      "a link edge to the highest component fails")
        write(root / "compiler/low/CMakeLists.txt", "add_library(low_lib src/low.cpp)\n")

        # A target compiles only the sources of its own component.
        write(root / "compiler/mid/src/helper.cpp", "\n")
        write(root / "compiler/low/CMakeLists.txt",
              "set(LOW_SOURCES src/low.cpp ${CMAKE_SOURCE_DIR}/compiler/mid/src/helper.cpp)\n"
              "add_library(low_lib ${LOW_SOURCES})\n")
        result = check()
        checks.expect(fails(result, "target low_lib (compiler/low) compiles compiler/mid/src/helper.cpp, which belongs to "
                                    "compiler/mid"), "a target compiling another component's source fails")
        source_exception = ('[[source_exceptions]]\nname = "low-compiles-helper"\ntarget = "low_lib"\n'
                            'files = ["compiler/mid/src/helper.cpp"]\nreason = "a test"\ntodo = "TODO-9004"\n')
        write(manifest, COMPONENTS + source_exception)
        result = check()
        checks.expect(result.returncode == 0 and "1 sources" in result.stdout,
                      f"a source exception allows it: {result.stderr}")
        write(manifest, COMPONENTS + source_exception.replace('files = ["compiler/mid/src/helper.cpp"]',
                                                              'components = ["compiler/mid"]'))
        checks.expect(check().returncode == 0, "a source exception may allow a whole component")
        write(manifest, COMPONENTS + source_exception.replace('target = "low_lib"', 'target = "other_lib"'))
        checks.expect(fails(check(), "target low_lib (compiler/low) compiles compiler/mid/src/helper.cpp"),
                      "a source exception names its target")
        write(root / "compiler/low/CMakeLists.txt",
              'set(LOW_SOURCES src/low.cpp)\nlist(APPEND LOW_SOURCES "src/extra.cpp")\n'
              "list(TRANSFORM LOW_SOURCES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)\nadd_library(low_lib ${LOW_SOURCES})\n")
        write(manifest, COMPONENTS + source_exception)
        checks.expect(fails(check(), "no longer needs file compiler/mid/src/helper.cpp"),
                      "a source exception no source uses is stale")
        write(manifest, COMPONENTS)
        write(root / "compiler/low/CMakeLists.txt",
              "add_library(low_lib ${MISSING_SOURCES})\n")
        checks.expect(fails(check(), "target low_lib: cannot resolve source list ${MISSING_SOURCES}"),
                      "a source list that cannot be resolved fails")
        write(root / "compiler/low/CMakeLists.txt", "add_library(low_lib src/low.cpp)\n")
        (root / "compiler/mid/src/helper.cpp").unlink()

        # A target sees the include directories of its own component and its depends only.
        low_cmake = "add_library(low_lib src/low.cpp)\n"
        mid_cmake = "add_library(mid_lib src/mid.cpp)\ntarget_link_libraries(mid_lib PUBLIC low_lib)\n"
        write(root / "cmake/PrimeStructComponents.cmake", "macro(primestructUseComponentIncludeDirs)\nendmacro()\n")
        result = check()
        checks.expect(fails(result, "compiler/low must call primestructUseComponentIncludeDirs() before"),
                      "a component CMakeLists.txt that does not call the include helper fails")
        write(root / "compiler/low/CMakeLists.txt", "primestructUseComponentIncludeDirs()\n" + low_cmake)
        write(root / "compiler/mid/CMakeLists.txt", "primestructUseComponentIncludeDirs()\n" + mid_cmake)
        write(root / "runtime/top/CMakeLists.txt",
              "primestructUseComponentIncludeDirs()\nadd_executable(top src/top.cpp)\n"
              "target_link_libraries(top PRIVATE\n  mid_lib low_lib  # comment\n)\n")
        result = check()
        checks.expect(result.returncode == 0, f"components that call the include helper first pass: {result.stderr}")
        write(root / "compiler/low/CMakeLists.txt", low_cmake + "primestructUseComponentIncludeDirs()\n")
        checks.expect(fails(check(), "compiler/low must call primestructUseComponentIncludeDirs() before"),
                      "the include helper must come before the first target")
        write(root / "compiler/low/CMakeLists.txt", "primestructUseComponentIncludeDirs()\n" + low_cmake)
        mid_include = "target_include_directories(low_lib PUBLIC ${CMAKE_SOURCE_DIR}/compiler/mid/include)\n"
        write(root / "compiler/low/CMakeLists.txt", "primestructUseComponentIncludeDirs()\n" + low_cmake + mid_include)
        checks.expect(fails(check(), "target low_lib (compiler/low) adds the include directory of compiler/mid"),
                      "a target naming the include directory of a component it does not depend on fails")
        write(manifest, COMPONENTS + REVERSE_INCLUDE_EXCEPTION)
        checks.expect("adds the include directory" not in check().stderr,
                      "an include exception makes the target's component visible")
        write(manifest, COMPONENTS)
        write(root / "compiler/low/CMakeLists.txt",
              "primestructUseComponentIncludeDirs()\n" + low_cmake
              + "target_include_directories(low_lib PUBLIC ${PRIMESTRUCT_ALL_INCLUDE_DIRS})\n")
        checks.expect(fails(check(), "target low_lib uses PRIMESTRUCT_ALL_INCLUDE_DIRS"),
                      "a component target using the list of every component fails")
        write(root / "compiler/low/CMakeLists.txt", low_cmake)
        write(root / "compiler/mid/CMakeLists.txt", mid_cmake)
        write(root / "runtime/top/CMakeLists.txt",
              "add_executable(top src/top.cpp)\ntarget_link_libraries(top PRIVATE\n  mid_lib low_lib  # comment\n)\n")
        (root / "cmake/PrimeStructComponents.cmake").unlink()

        # Manifest errors.
        write(manifest, COMPONENTS.replace('depends = ["compiler/low"]', 'depends = ["compiler/low", "runtime/top"]'))
        checks.expect(fails(check(), "the declared dependencies form a cycle"), "a cyclic manifest fails")
        write(manifest, COMPONENTS.replace('"compiler/low", "compiler/mid"]', '"compiler/low", "compiler/none"]'))
        checks.expect(fails(check(), "depends on undeclared component compiler/none"), "an undeclared dependency fails")
        write(manifest, COMPONENTS + '[components."compiler/ghost"]\ndepends = []\n')
        checks.expect(fails(check(), "declared component compiler/ghost has no directory"),
                      "a component without a directory fails")
        write(root / "compiler/extra/src/e.cpp", "\n")
        write(manifest, COMPONENTS)
        checks.expect(fails(check(), "component directory compiler/extra is not declared"),
                      "a component directory missing from the manifest fails")
        (root / "compiler/extra/src/e.cpp").unlink()
        write(manifest, COMPONENTS + '[[exceptions]]\nname = "n"\nfrom = "compiler/low"\nto = "compiler/mid"\n'
              'includes = ["x.h"]\nreason = ""\ntodo = "soon"\n')
        result = check()
        checks.expect(fails(result, "'reason' must be a non-empty string") and "'todo' must be a TODO-NNNN id" in result.stderr,
                      "an exception needs a reason and a TODO id")
        write(manifest, "components = [")
        result = check()
        checks.expect(result.returncode == 1 and "architecture.toml:" in result.stderr, "an unparsable manifest fails")
        manifest.unlink()
        checks.expect(fails(check(), "the architecture manifest is missing"), "a missing manifest fails")
        write(manifest, COMPONENTS)

        # Two components must not ship the same public header.
        write(root / "compiler/mid/include/primec/low/Low.h", "#pragma once\n")
        checks.expect(fails(check(), "public header primec/low/Low.h exists in both"), "a duplicate public header fails")
    return checks.finish()


if __name__ == "__main__":
    sys.exit(main())
