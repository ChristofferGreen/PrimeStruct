#!/usr/bin/env python3
"""Write examples/apps/hsk1_tutor/course/traditional.json from OpenCC's dictionaries (Apache 2.0, TODO-6673).

Usage: python3 -I examples/apps/hsk1_tutor/scripts/extract_hsk1_traditional.py <dir with OpenCC data/dictionary/*.txt>

The traditional form is Taiwan's standard (OpenCC s2twp: STPhrases, then STCharacters, then TWVariants), the form a learner
meets in Taiwan; OpenCC's plain s2t gives older forms (喫, 牀, 麪). A word whose form is the same in both scripts is left out.
`taiwanWord` is set when Taiwan uses another word (TWPhrases: 出租车 -> 計程車). Per character, `others` lists the other
traditional characters OpenCC maps it to (后 -> 後 and 后): candidates for the merged-characters note, curated by hand.
The file has no stroke counts: run examples/apps/hsk1_tutor/scripts/add_hsk1_traditional_strokes.py afterwards (TODO-6685).
"""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
COURSE = ROOT / "examples/apps/hsk1_tutor/course"


# Corrections to OpenCC's first choice, checked by hand (TODO-6677): the word 只 is the measure word, 隻; the character 钟 is
# 鐘 (a clock, 分鐘), not 鍾 (a family name).
WORD_FIXES = {"只": "隻"}
CHARACTER_FIXES = {"钟": "鐘"}


def load(folder, name):
    table = {}
    for line in (folder / name).read_text(encoding="utf-8").splitlines():
        if "\t" in line and not line.startswith("#"):
            key, values = line.split("\t", 1)
            table[key] = values.split()
    return table


def main():
    folder = pathlib.Path(sys.argv[1])
    chars, phrases = load(folder, "STCharacters.txt"), load(folder, "STPhrases.txt")
    variants, taiwan = load(folder, "TWVariants.txt"), load(folder, "TWPhrases.txt")

    def to_taiwan(text):
        base = phrases[text][0] if text in phrases else "".join(chars.get(c, [c])[0] for c in text)
        return "".join(variants.get(c, [c])[0] for c in base)

    words = []
    for entry in json.loads((COURSE / "vocabulary.json").read_text(encoding="utf-8")):
        hanzi = entry["hanzi"]
        form = WORD_FIXES.get(hanzi, to_taiwan(hanzi))
        other = taiwan.get(form, [""])[0]
        if form != hanzi or other:
            row = {"hanzi": hanzi, "traditional": form}
            if other:
                row["taiwanWord"] = other
            words.append(row)
    characters = []
    for entry in json.loads((COURSE / "characters.json").read_text(encoding="utf-8")):
        c = entry["hanzi"]
        form = CHARACTER_FIXES.get(c, to_taiwan(c))
        others = [t for t in chars.get(c, []) if t != form and variants.get(t, [t])[0] != form]
        if form != c or others:
            characters.append({"hanzi": c, "traditional": form, "others": " ".join(others)})
    out = {"source": "OpenCC (https://github.com/BYVoid/OpenCC), Apache License 2.0; see licenses/OPENCC-LICENSE",
           "words": words, "characters": characters}
    (COURSE / "traditional.json").write_text(json.dumps(out, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"{len(words)} words and {len(characters)} characters differ")


if __name__ == "__main__":
    main()
