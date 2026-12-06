#!/usr/bin/env python3
"""Add the stroke count of each traditional character to examples/apps/hsk1_tutor/course/traditional.json (TODO-6685).

Usage: python3 -I examples/apps/hsk1_tutor/scripts/add_hsk1_traditional_strokes.py <dir with Make Me a Hanzi graphics.txt>

Writes the top-level list `strokes` of {traditional, strokes}: one row for every traditional character the word page can
show, that is every character form in `characters` and every character of a traditional word that differs from the
simplified one (面 is 麵 in 面包 but 面 alone). The count is the number of strokes Make Me a Hanzi
(https://github.com/skishore/makemeahanzi, graphics.txt, from the Arphic fonts, Arphic Public License; see
course/licenses/README.md) draws for the character. Run it after examples/apps/hsk1_tutor/scripts/extract_hsk1_traditional.py, which rewrites the
file without the counts. A character missing from graphics.txt is an error: the count is never typed from memory.
"""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
TRADITIONAL = ROOT / "examples/apps/hsk1_tutor/course/traditional.json"


def needed_characters(data):
    needed = {row["traditional"] for row in data["characters"]}
    for row in data["words"]:
        needed.update(row["traditional"])
    return needed


def main():
    data = json.loads(TRADITIONAL.read_text(encoding="utf-8"))
    needed = needed_characters(data)
    counts = {}
    for line in (pathlib.Path(sys.argv[1]) / "graphics.txt").read_text(encoding="utf-8").splitlines():
        if line.strip():
            entry = json.loads(line)
            if entry["character"] in needed:
                counts[entry["character"]] = len(entry["strokes"])
    missing = sorted(needed - set(counts))
    if missing:
        sys.exit(f"no stroke data for: {' '.join(missing)}")
    data["strokes"] = [{"traditional": c, "strokes": counts[c]} for c in sorted(needed)]
    TRADITIONAL.write_text(json.dumps(data, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"added strokes for {len(needed)} traditional characters")


if __name__ == "__main__":
    main()
