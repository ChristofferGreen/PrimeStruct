#!/usr/bin/env python3
"""Checks the HSK 1 tutor's stroke data (examples/apps/hsk1_tutor/course/strokes.json) against characters.json.

The course validator checks characters.json when the server loads the course; strokes.json is large, so the VM never reads it. This script checks it:
one entry per character of characters.json, as many median lines as outlines, as many strokes as characters.json says,
and the licence files that must ship with the derived data. Exit code 0 when sound.
"""
import json
import pathlib
import sys

course = pathlib.Path(__file__).resolve().parent.parent / "examples" / "apps" / "hsk1_tutor" / "course"
problems = []
characters = json.loads((course / "characters.json").read_text(encoding="utf8"))
strokes = json.loads((course / "strokes.json").read_text(encoding="utf8"))
listed = {entry["hanzi"]: entry for entry in characters}
for hanzi in listed:
    if hanzi not in strokes:
        problems.append(f"{hanzi}: no stroke data")
for hanzi in strokes:
    if hanzi not in listed:
        problems.append(f"{hanzi}: stroke data without a character record")
for hanzi, data in strokes.items():
    outlines, medians = data.get("strokes", []), data.get("medians", [])
    if len(outlines) != len(medians) or not outlines:
        problems.append(f"{hanzi}: outlines and median lines differ in number")
    if hanzi in listed and listed[hanzi]["strokes"] != len(outlines):
        problems.append(f"{hanzi}: characters.json says {listed[hanzi]['strokes']} strokes, strokes.json has {len(outlines)}")
    if any(not path.startswith("M ") or not path.endswith("Z") for path in outlines):
        problems.append(f"{hanzi}: an outline is not a closed SVG path")
for name in ("LGPL", "APL-LICENSE", "MAKEMEAHANZI-COPYING", "README.md"):
    if not (course / "licenses" / name).is_file():
        problems.append(f"licenses/{name} is missing")
for problem in problems:
    print(problem)
sys.exit(min(len(problems), 100))
