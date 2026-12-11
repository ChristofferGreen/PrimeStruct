import sys
from pathlib import Path

# register_split.py <orig.cpp> <newpart.cpp>... : add parts to CMake files after orig, drop allowlist entry
orig = sys.argv[1]
parts = sys.argv[2:]
candidates = [
    Path("CMakeLists.txt"),
    *sorted(Path("compiler").rglob("CMakeLists.txt")),
    *sorted(Path("runtime").rglob("CMakeLists.txt")),
    Path("tests/CMakeLists.txt"),
    *sorted(Path("tests").glob("*.cmake")),
]
orig_path = Path(orig)
updated = False
for cmake_path in candidates:
    if not cmake_path.is_file():
        continue
    text = cmake_path.read_text(encoding="utf-8")
    for candidate_orig, candidate_parts in (
        (orig, parts),
        (orig_path.name, [Path(part).name for part in parts]) if cmake_path.parent == orig_path.parent else (None, None),
    ):
        if candidate_orig is None:
            continue
        line = f"  {candidate_orig}\n"
        if line in text:
            replacement = line + "".join(f"  {p}\n" for p in candidate_parts if f"  {p}\n" not in text)
            cmake_path.write_text(text.replace(line, replacement, 1), encoding="utf-8")
            updated = True
            break
    if updated:
        break
assert updated, orig
a = Path("scripts/checks/source_file_size_allowlist.txt").read_text(encoding="utf-8").split("\n")
a = [l for l in a if not l.startswith(orig + " ")]
Path("scripts/checks/source_file_size_allowlist.txt").write_text("\n".join(a), encoding="utf-8")
