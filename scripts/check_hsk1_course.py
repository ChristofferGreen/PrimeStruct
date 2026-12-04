#!/usr/bin/env python3
"""Fast checks of the StepByStep (HSK 1 tutor) course data in examples/apps/hsk1_tutor/course/*.json.

    python3 scripts/check_hsk1_course.py

Checks that every file parses, ids are unique, and references resolve: skills to branches and prerequisites, lessons and
items to skills, item and sentence words to the vocabulary, groups to their words, groups and skills, every vocabulary
character to characters.json and strokes.json, pictures to files. It replaces the VM check programs (owner's decision,
2026-12-04): it runs in well under a second. The app's own validators (course_validate_*.prime) still run when the course
loads. Exit status 0 when the data is consistent, 1 otherwise, with one line per problem.

Sentence tags (TODO-6584, docs/Hsk1SentencePracticePlan.md section 6): every item whose first answer is a sentence and every
group sentence and story line must carry targets, patterns, a length band and, for an item, a meaning; the check refuses a
missing tag, a band that does not match the words, a target that is not in the sentence and a pattern that is not a grammar
point of points.json with a `skill` (the skill whose level 2 unlocks it, one of the skills of the lessons that name it).

    python3 scripts/check_hsk1_course.py --sentences

adds a report: for every word that is a target somewhere, how many sentences each length band has (the sentences the
selector can offer: items with role check, group sentences and story lines).
"""

import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
COURSE = ROOT / "examples" / "apps" / "hsk1_tutor" / "course"
ITEM_FILES = ["items_location.json", "items_reading.json", "items_sentence.json", "items_sound.json", "placement.json"]
ITEM_FIELDS = ["id", "skill", "role", "lesson", "modality", "format", "difficulty", "scoring", "prompt", "answers", "words"]
SCORINGS = {"choice", "typed", "rubric", "order", "pinyin"}
ROLES = {"check", "withheld", "remediation", "placement"}
# Slot-grading categories (docs/Hsk1SentencePracticePlan.md section 4); keep in step with vocabulary_categories() in
# course_validate_structure.prime.
CATEGORIES = set(
    "person animal food drink place time number measure object action quality adverb modal pronoun particle question "
    "expression locative conjunction preposition abstract language media vehicle quantity".split()
)
KINDS = {"origin_lost", "pictograph", "meaning_sound", "idea_compound"}
PUNCT = set("。，、？！：；“”‘’（）《》…—,.?!:;\"'()-")
BANDS = ("short", "medium", "long")
SENTENCE_FORMATS = {"typed", "order", "roleplay"}
SENTENCE_MODALITIES = {"production", "reading"}
NUMERALS = set("零一二三四五六七八九十百千")
ITEM_TAGS = ("sentence", "targets", "patterns", "band", "meaning")
LINE_TAGS = ("targets", "patterns", "band", "difficulty")

problems = []


def problem(where, text):
    problems.append(f"{where}: {text}")


def load(name):
    try:
        with open(COURSE / name, encoding="utf-8") as handle:
            return json.load(handle)
    except (OSError, ValueError) as err:
        problem(name, f"cannot be read as JSON ({err})")
        return None


def unique(where, values, label):
    seen = set()
    for value in values:
        if value in seen:
            problem(where, f"{label} {value!r} appears twice")
        seen.add(value)
    return seen


def is_han(ch):
    return "㐀" <= ch <= "鿿" or "豈" <= ch <= "﫿"


def check_tokens(where, words, vocab, extra=()):
    for token in words.split():
        if token in vocab or token in extra or token.startswith("~") or all(c in PUNCT for c in token):
            continue
        if any(is_han(c) for c in token):
            problem(where, f"word {token!r} is not in vocabulary.json")


def spelled(tokens):
    return "".join(t[1:].split(":")[0] if t.startswith("~") else t for t in tokens)


def segment(text, lexicon):
    """Cuts text into lexicon words (longest first), Latin runs and punctuation; None when it cannot be cut."""
    words = sorted(lexicon, key=len, reverse=True)
    memo = {}

    def cut(at):
        if at == len(text):
            return []
        if at in memo:
            return memo[at]
        found = None
        run = 0
        while at + run < len(text) and text[at + run].isascii() and text[at + run].isalpha():
            run += 1
        if run:
            rest = cut(at + run)
            found = None if rest is None else [text[at:at + run]] + rest
        elif text[at] in PUNCT:
            rest = cut(at + 1)
            found = None if rest is None else [text[at]] + rest
        else:
            for word in words:
                if text.startswith(word, at):
                    rest = cut(at + len(word))
                    if rest is not None:
                        found = [word] + rest
                        break
        memo[at] = found
        return found

    return cut(0)


def is_punct(token):
    return all(c in PUNCT for c in token)


def band_of(tokens):
    """short: up to 5 words, medium: 6 to 9, long: 10 or more, or two clauses (split at commas) of 3 or more words."""
    count = sum(1 for t in tokens if not is_punct(t))
    clauses, current = [], 0
    for t in tokens:
        if t in ("，", "；"):
            clauses.append(current)
            current = 0
        elif not is_punct(t):
            current += 1
    clauses.append(current)
    if count >= 10 or sum(1 for c in clauses if c >= 3) >= 2:
        return "long"
    return "short" if count <= 5 else "medium"


def looks_like_sentence(item, vocab):
    """An item whose first answer is a sentence: typed, order or roleplay, two or more words, not a single word to recall."""
    if item.get("format") not in SENTENCE_FORMATS or item.get("modality") not in SENTENCE_MODALITIES:
        return False
    first = str(item.get("answers", "")).split("|")[0]
    if not any(is_han(c) for c in first) or item.get("prompt", "").startswith(("Complete", "Type the Chinese word")):
        return False
    own = [t for t in item.get("words", "").split() if t in vocab]
    tokens = segment(first, own) or segment(first, vocab)
    words = [t for t in tokens or [] if t in vocab]
    return len(words) >= 2 and not all(w in NUMERALS for w in words)


def check_tags(where, tags, tokens, vocab, patterns, required, counts):
    """Checks the tags of one sentence (a dict) whose words are `tokens`; counts it per target word and band when `counts`."""
    missing = [name for name in required if name not in tags]
    for name in missing:
        problem(where, f"sentence has no {name} tag (TODO-6584)")
    if missing:
        return
    words = [t for t in tokens if t in vocab]
    targets = tags["targets"].split()
    if not targets:
        problem(where, "sentence has no target words")
    for target in targets:
        if target not in words:
            problem(where, f"target {target!r} is not a word of the sentence")
    for pattern in tags["patterns"].split():
        if pattern not in patterns:
            problem(where, f"unknown pattern {pattern!r} (it must be a grammar point of points.json with a skill)")
    expected = band_of(tokens)
    if tags["band"] not in BANDS:
        problem(where, f"band {tags['band']!r} is not short, medium or long")
        return
    if tags["band"] != expected:
        problem(where, f"band {tags['band']} does not fit its words (expected {expected})")
    if "meaning" in required and not str(tags.get("meaning", "")).strip():
        problem(where, "sentence has no English meaning")
    if "difficulty" in required and tags["difficulty"] != BANDS.index(tags["band"]) + 1:
        problem(where, "difficulty is not the number of the band (1 short, 2 medium, 3 long)")
    if counts is not None:
        for target in targets:
            counts.setdefault(target, [0, 0, 0])[BANDS.index(tags["band"])] += 1


def valid_patterns(points, lessons, skills):
    """Grammar points that can tag a sentence: they name a skill that agrees with the lessons that teach them."""
    taught = {}
    for lesson in lessons:
        for point in lesson.get("grammar", "").split():
            taught.setdefault(point, set()).add(lesson.get("skill"))
    valid = set()
    for point in points:
        if point.get("kind") != "grammar" or not point.get("skill"):
            continue
        where = f"points.json {point.get('id')}"
        if point["skill"] not in skills:
            problem(where, f"unknown skill {point['skill']!r}")
        elif point["id"] in taught and point["skill"] not in taught[point["id"]]:
            problem(where, f"skill {point['skill']} is not one of the skills of the lessons that teach it ({' '.join(sorted(taught[point['id']]))})")
        else:
            valid.add(point["id"])
    return valid


def print_sentence_report(counts, vocabulary):
    print("sentences per word:   short medium  long")
    total = [0, 0, 0]
    for entry in vocabulary:
        row = counts.get(entry.get("hanzi"))
        if row:
            print(f"  {entry['hanzi']:<8}{row[0]:>8}{row[1]:>7}{row[2]:>6}")
            for band in range(3):
                total[band] += row[band]
    bare = [e["hanzi"] for e in vocabulary if e.get("hanzi") not in counts]
    print(f"{len(counts)} words are a target (word-sentence pairs: {total[0]} short, {total[1]} medium, {total[2]} long); {len(bare)} have no sentence")
    print("no sentence: " + " ".join(bare))


def main(report=False):
    course = load("course.json")
    vocabulary = load("vocabulary.json") or []
    characters = load("characters.json") or []
    lessons = load("lessons.json") or []
    groups_doc = load("groups.json") or {}
    points = load("points.json") or []
    load("strokes.json")
    strokes_text = (COURSE / "strokes.json").read_text(encoding="utf-8") if (COURSE / "strokes.json").exists() else ""

    vocab = unique("vocabulary.json", [v.get("hanzi", "") for v in vocabulary], "hanzi")
    for v in vocabulary:
        where = f"vocabulary.json {v.get('hanzi', '?')}"
        for field in ("hanzi", "pinyin", "gloss"):
            if not v.get(field):
                problem(where, f"has no {field}")
        if v.get("illustration") not in ("picture", "contrast"):
            problem(where, "illustration must be picture or contrast")
        tags = str(v.get("categories", "")).split()
        if not tags:
            problem(where, "needs at least one category")
        for tag in tags:
            if tag not in CATEGORIES:
                problem(where, f"unknown category {tag!r}")
        if v.get("image"):
            if not (COURSE / "images" / v["image"]).exists():
                problem(where, f"picture {v['image']} does not exist")
            if not v.get("imageAlt"):
                problem(where, "has a picture but no imageAlt")

    chars = unique("characters.json", [c.get("hanzi", "") for c in characters], "character")
    for c in characters:
        if c.get("kind") not in KINDS:
            problem(f"characters.json {c.get('hanzi', '?')}", f"unknown kind {c.get('kind')!r}")
    for hanzi in sorted(vocab):
        for ch in hanzi:
            if is_han(ch) and ch not in chars:
                problem("characters.json", f"character {ch} of {hanzi} has no record")
            if is_han(ch) and f'"{ch}"' not in strokes_text:
                problem("strokes.json", f"character {ch} of {hanzi} has no strokes")

    skills = set()
    if course:
        branches = unique("course.json", [b["id"] for b in course.get("branches", [])], "branch")
        skills = unique("course.json", [s["id"] for s in course.get("skills", [])], "skill")
        for s in course.get("skills", []):
            if s.get("branch") not in branches:
                problem(f"course.json {s['id']}", f"unknown branch {s.get('branch')!r}")
            for pre in s.get("prerequisites", "").split():
                if pre not in skills:
                    problem(f"course.json {s['id']}", f"unknown prerequisite {pre}")

    numbers = [l.get("number") for l in lessons]
    unique("lessons.json", numbers, "lesson number")
    if sorted(numbers) != list(range(1, len(numbers) + 1)):
        problem("lessons.json", "lesson numbers are not 1 to n")
    unique("lessons.json", [l.get("id") for l in lessons], "lesson id")
    for l in lessons:
        where = f"lessons.json {l.get('number')}"
        if l.get("skill") not in skills:
            problem(where, f"unknown skill {l.get('skill')!r}")
        check_tokens(where, l.get("introduces", ""), vocab)

    unique("points.json", [p.get("id") for p in points], "point id")
    patterns = valid_patterns(points, lessons, skills)
    counts = {}

    items = []
    for name in ITEM_FILES:
        data = load(name)
        if isinstance(data, list):
            items += [(name, item) for item in data]
    unique("items", [item.get("id") for _, item in items], "item id")
    for name, item in items:
        where = f"{name} {item.get('id', '?')}"
        for field in ITEM_FIELDS:
            if field not in item:
                problem(where, f"has no {field}")
        if item.get("skill") not in skills:
            problem(where, f"unknown skill {item.get('skill')!r}")
        if item.get("scoring") not in SCORINGS:
            problem(where, f"unknown scoring {item.get('scoring')!r}")
        if item.get("role") not in ROLES:
            problem(where, f"unknown role {item.get('role')!r}")
        if not 0 <= item.get("lesson", -1) <= len(lessons):
            problem(where, f"lesson {item.get('lesson')} does not exist")
        if not str(item.get("answers", "")).strip():
            problem(where, "has no answer")
        check_tokens(where, item.get("words", ""), vocab, item.get("glossed", "").split())
        if "sentence" in item or looks_like_sentence(item, vocab):
            tokens = item.get("sentence", "").split()
            first = str(item.get("answers", "")).split("|")[0]
            if tokens and spelled(tokens) != first:
                problem(where, f"the sentence words do not spell the first answer {first!r}")
            check_tags(where, item, tokens, vocab, patterns, ITEM_TAGS, counts if item.get("role") == "check" else None)


    groups = groups_doc.get("groups", [])
    group_ids = unique("groups.json", [g.get("id") for g in groups], "group")
    for g in groups:
        where = f"groups.json {g.get('id', '?')}"
        for batch in g.get("batches", "").split("|"):
            check_tokens(where, batch, vocab)
        for req in g.get("requires", "").split():
            if req not in group_ids:
                problem(where, f"requires unknown group {req}")
        for skill in g.get("skills", "").split():
            if skill not in skills:
                problem(where, f"unknown skill {skill}")
        for line in g.get("sentences", []) + g.get("story", []):
            check_tokens(where, line.get("words", ""), vocab)
            joined = "".join(t[1:].split(":")[0] if t.startswith("~") else t for t in line.get("words", "").split())
            if line.get("text") and joined != line["text"]:
                problem(where, f"the words of {line['text']!r} do not spell it")
            for token in line.get("words", "").split():
                if token.startswith("~") and ":" not in token:
                    problem(where, f"name {token!r} has no pinyin (write ~王:wáng)")
            if not line.get("meaning"):
                problem(where, f"{line.get('text', '?')!r} has no meaning")
            check_tags(f"{where} {line.get('text', '?')}", line, line.get("words", "").split(), vocab, patterns, LINE_TAGS, counts)
        for q in g.get("questions", []):
            check_tokens(where, q.get("words", ""), vocab)
            if q.get("kind") == "choice":
                options = [o.strip() for o in q.get("options", "").split("/")]
                if q.get("answers", "").strip() not in options:
                    problem(f"{where} {q.get('id')}", "the answer is not among the options")

    for line in problems:
        print(line)
    if report:
        print_sentence_report(counts, vocabulary)
    print(f"{len(items)} items, {len(vocabulary)} words, {len(groups)} groups checked, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main("--sentences" in sys.argv[1:]))
