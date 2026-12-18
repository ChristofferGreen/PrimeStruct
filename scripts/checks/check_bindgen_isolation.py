#!/usr/bin/env python3
"""primec and the embedding library must never link libclang or LLVM.

`primec-bindgen` (tools/bindgen) is the one place that reads C headers with libclang; `primec bind` only starts it.
This check fails when a CMake file or source under compiler/ or runtime/ names libclang, LLVM or a clang-c header.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
CMAKE_PATTERN = re.compile(r"libclang|find_package\s*\(\s*(LLVM|Clang)|\bLLVM[A-Z]\w*\b|\bclangBasic\b|PRIMESTRUCT_LIBCLANG")
SOURCE_PATTERN = re.compile(r"#\s*include\s*[<\"]clang-c/|#\s*include\s*[<\"]llvm/|#\s*include\s*[<\"]clang/")
SUFFIXES = {".cpp", ".h", ".hpp", ".cmake", ".txt"}


def main() -> int:
    problems = []
    for tree in ("compiler", "runtime", "cmake"):
        for path in sorted((ROOT / tree).rglob("*")):
            if not path.is_file() or (path.suffix not in SUFFIXES and path.name != "CMakeLists.txt"):
                continue
            for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
                pattern = SOURCE_PATTERN if path.suffix in {".cpp", ".h", ".hpp"} else CMAKE_PATTERN
                if pattern.search(line):
                    problems.append(f"{path.relative_to(ROOT)}:{number}: {line.strip()}")
    root_cmake = (ROOT / "CMakeLists.txt").read_text()
    for number, line in enumerate(root_cmake.splitlines(), 1):
        if CMAKE_PATTERN.search(line):
            problems.append(f"CMakeLists.txt:{number}: {line.strip()}")
    if problems:
        print("libclang or LLVM named outside tools/bindgen (primec must not link it):")
        print("\n".join(problems))
        return 1
    print("bindgen isolation check passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
