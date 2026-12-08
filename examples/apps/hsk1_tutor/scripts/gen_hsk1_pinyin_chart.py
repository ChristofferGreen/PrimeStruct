#!/usr/bin/env python3
"""Writes the syllable chart of the pinyin guide (TODO-6955) from course/vocabulary.json.

  examples/apps/hsk1_tutor/scripts/gen_hsk1_pinyin_chart.py [--check]

Every HSK 1 word is cut into one syllable per character (a final r of 儿 goes with the syllable before it), each syllable is
checked against the syllable table of course_syllables.prime, and the chart lists every toneless syllable with its initial,
its final, the tone-marked forms the words use and the words of each form. 不 and 一 are listed with their dictionary tones
(bù, yī): the word list writes the changed tone inside some words (búkèqi, yíxià), which the guide's tone-change drills
practise. The result is web_pinyin_chart_data.prime; with --check nothing is written and the exit code is 1 when that file
is out of date (check_hsk1_course.py runs the check).
"""
import json
import pathlib
import re
import sys
import unicodedata

HERE = pathlib.Path(__file__).resolve().parent
APP = HERE.parent
OUT = APP / "web_pinyin_chart_data.prime"

INITIALS = ["b", "p", "m", "f", "d", "t", "n", "l", "g", "k", "h", "j", "q", "x", "zh", "ch", "sh", "r", "z", "c", "s"]
FINALS = ["a", "o", "e", "-i", "er", "ai", "ei", "ao", "ou", "an", "en", "ang", "eng", "ong",
          "i", "ia", "ie", "iao", "iu", "ian", "in", "iang", "ing", "iong",
          "u", "ua", "uo", "uai", "ui", "uan", "un", "uang", "ueng",
          "ü", "üe", "üan", "ün"]
# Spellings with y or w (no initial) and the final each one writes.
ZERO = {"yi": "i", "ya": "ia", "ye": "ie", "yao": "iao", "you": "iu", "yan": "ian", "yin": "in", "yang": "iang",
        "ying": "ing", "yong": "iong", "wu": "u", "wa": "ua", "wo": "uo", "wai": "uai", "wei": "ui", "wan": "uan",
        "wen": "un", "wang": "uang", "weng": "ueng", "yu": "ü", "yue": "üe", "yuan": "üan", "yun": "ün"}
MARKS = {"ā": ("a", 1), "á": ("a", 2), "ǎ": ("a", 3), "à": ("a", 4), "ē": ("e", 1), "é": ("e", 2), "ě": ("e", 3),
         "è": ("e", 4), "ī": ("i", 1), "í": ("i", 2), "ǐ": ("i", 3), "ì": ("i", 4), "ō": ("o", 1), "ó": ("o", 2),
         "ǒ": ("o", 3), "ò": ("o", 4), "ū": ("u", 1), "ú": ("u", 2), "ǔ": ("u", 3), "ù": ("u", 4), "ǖ": ("v", 1),
         "ǘ": ("v", 2), "ǚ": ("v", 3), "ǜ": ("v", 4), "ü": ("v", 0)}
DICTIONARY = {"不": ("bu", 4, "bù"), "一": ("yi", 1, "yī")}


def syllable_table():
    text = (APP / "course_syllables.prime").read_text(encoding="utf-8")
    body = "".join(re.findall(r'table\.append\("([^"]*)"\)', text))
    return {entry.split(":")[0] for entry in body.split()}


def letters_of(pinyin):
    """The pinyin as (letter, tone, original character) triples: v for ü, tone 0 when unmarked."""
    out = []
    for ch in unicodedata.normalize("NFC", pinyin.lower()):
        if ch in "’' -":
            continue
        if ch in MARKS:
            base, tone = MARKS[ch]
            out.append((base, tone, ch))
        elif "a" <= ch <= "z":
            out.append((ch, 0, ch))
        else:
            raise ValueError(f"unexpected character {ch!r} in {pinyin!r}")
    return out


def cuts(letters, count, table):
    """Every way to cut `letters` into `count` syllables of the table with at most one tone mark each."""
    found = []

    def walk(at, parts):
        if len(parts) == count:
            if at == len(letters):
                found.append(list(parts))
            return
        for end in range(at + 1, min(len(letters), at + 6) + 1):
            piece = letters[at:end]
            key = "".join(p[0] for p in piece)
            if key in table and sum(1 for p in piece if p[1] > 0) <= 1:
                parts.append(piece)
                walk(end, parts)
                parts.pop()

    walk(0, [])
    return found


def split_initial(key):
    if key in ZERO:
        return "-", ZERO[key]
    for initial in sorted(INITIALS, key=len, reverse=True):
        if key.startswith(initial) and len(key) > len(initial):
            final = key[len(initial):]
            if initial in ("zh", "ch", "sh", "r", "z", "c", "s") and final == "i":
                final = "-i"
            elif initial in ("j", "q", "x") and final[0] == "u":
                final = "ü" + final[1:]
            final = final.replace("v", "ü")
            return initial, final
    return "-", key.replace("v", "ü")


def shown(key):
    """The toneless spelling as written: ü after n and l, plain u elsewhere."""
    return key.replace("v", "ü")


def chart(vocabulary, table):
    forms = {}
    problems = []
    for word in vocabulary:
        hanzi = [c for c in word["hanzi"]]
        # A word with two readings (shéi/shuí) is charted with the first.
        letters = letters_of(word["pinyin"].split("/")[0])
        found = cuts(letters, len(hanzi), table)
        if not found and hanzi[-1] == "儿" and letters and letters[-1][0] == "r":
            hanzi = hanzi[:-1]
            letters = letters[:-1]
            found = cuts(letters, len(hanzi), table)
        if not found:
            problems.append(f"{word['hanzi']} {word['pinyin']}: cannot cut into one syllable per character")
            continue
        # Prefer the cut whose syllables each carry a mark, then the first: the word list writes neutral syllables last.
        parts = found[0]
        for char, piece in zip(hanzi, parts):
            key = "".join(p[0] for p in piece)
            tone = max(p[1] for p in piece)
            marked = "".join(p[2] for p in piece)
            # 不 and 一 written with a changed tone (búkèqi, yíxià) are charted with the dictionary tone; a neutral one
            # (duìbuqǐ) stays neutral.
            if char in DICTIONARY and tone > 0:
                key, tone, marked = DICTIONARY[char]
            forms.setdefault(key, {}).setdefault((tone, marked), [])
            if word["hanzi"] not in forms[key][(tone, marked)]:
                forms[key][(tone, marked)].append(word["hanzi"])
    rows = []
    for key, by_form in forms.items():
        initial, final = split_initial(key)
        if final not in FINALS:
            problems.append(f"{key}: final {final} is not in the chart's list")
            continue
        order = (INITIALS.index(initial) if initial in INITIALS else len(INITIALS), FINALS.index(final), key)
        parts = []
        for (tone, marked) in sorted(by_form, key=lambda f: (f[0] if f[0] > 0 else 5, f[1])):
            parts.append(f"{tone}{marked}=" + ",".join(by_form[(tone, marked)]))
        rows.append((order, f"{initial}/{final}/{shown(key)}:" + ";".join(parts)))
    rows.sort()
    return [r[1] for r in rows], problems


def render(entries):
    lines = [
        "// Generated by examples/apps/hsk1_tutor/scripts/gen_hsk1_pinyin_chart.py from course/vocabulary.json; do not edit.",
        "// The syllables of the HSK 1 words for the chart of the pinyin guide (TODO-6955), one \" <initial>/<final>/<spelling>:<forms>\"",
        "// entry each, in chart order (initial - is none: the spelling starts with y, w or a vowel). <forms> are",
        "// \"<tone><marked>=<word>,<word>\" separated by \";\" (tone 0 is the neutral tone).",
        "",
        "import /std/text/*",
        "",
        "[String effects(heap_alloc)]",
        "pinyin_chart_entries() {",
        "  [String mut] table{String{}}",
    ]
    line = ""
    for entry in entries:
        piece = " " + entry
        if len(line) + len(piece) > 100 and line:
            lines.append(f'  table.append("{line}")')
            line = ""
        line += piece
    if line:
        lines.append(f'  table.append("{line}")')
    lines += ["  return(table)", "}", ""]
    return "\n".join(lines)


def main():
    vocabulary = json.loads((APP / "course" / "vocabulary.json").read_text(encoding="utf-8"))
    entries, problems = chart(vocabulary, syllable_table())
    for p in problems:
        print("problem:", p, file=sys.stderr)
    if problems:
        return 2
    text = render(entries)
    if "--check" in sys.argv[1:]:
        if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
            print(f"{OUT.name} is out of date: run scripts/gen_hsk1_pinyin_chart.py", file=sys.stderr)
            return 1
        return 0
    OUT.write_text(text, encoding="utf-8")
    print(f"wrote {OUT} ({len(entries)} syllables)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
