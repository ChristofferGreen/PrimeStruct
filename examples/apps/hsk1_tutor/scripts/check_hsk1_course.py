#!/usr/bin/env python3
"""Fast checks of the StepByStep (HSK 1 tutor) course data in examples/apps/hsk1_tutor/course/*.json.

    python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py

Checks that every file parses, ids are unique, and references resolve: skills to branches and prerequisites, lessons and
items to skills, item and sentence words to the vocabulary, groups to their words, groups and skills, every vocabulary
character to characters.json and strokes.json, pictures to files, slot rules and approved pairs to the vocabulary and its
categories (and no slot rule refuses a pair the course's own sentences use). It replaces the VM check programs (owner's decision,
2026-12-04): it runs in well under a second. The app's own validators (course_validate_*.prime) still run when the course
loads. Exit status 0 when the data is consistent, 1 otherwise, with one line per problem.

Mirrored rules of the app's startup validator (TODO-6799): course_validate_leaks.prime (listening script, quick-lesson
example, centroid, pronunciation words), _levels (three level-4 checks per asked modality), _wording (no hear/listen in a
lesson while the app has no audio), _images (picture fields and complete-group pictures), the pinyin-option rule of _options
(its syllable table is read from course_syllables.prime) and the item rules of _items (tags, vocabulary, annotation, points,
items per skill) and _forms (assessment forms A, B and C per skill, the two scenarios). The app is the authority and still refuses to start on anything the script misses: check_hsk1_startup.py runs the app itself,
and ctest PrimeStruct_hsk1_native_course (check_hsk1_native.py) fails when this script and the app's validators disagree on
broken copies of the course.
What stays app-only: the picture files (examples/apps/hsk1_tutor/scripts/check_hsk1_images.py) and the other validate files not listed here.

Sentence tags (TODO-6584, examples/apps/hsk1_tutor/docs/Hsk1SentencePracticePlan.md section 6): every item whose first answer is a sentence and every
group sentence and story line must carry targets, patterns, a length band and, for an item, a meaning; the check refuses a
missing tag, a band that does not match the words, a target that is not in the sentence and a pattern that is not a grammar
point of points.json with a `skill` (the skill whose level 2 unlocks it, one of the skills of the lessons that name it).

    python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py --sentences

adds a report: for every word that is a target somewhere, how many sentences each length band has (the sentences the
selector can offer: items with role check, group sentences and story lines).

Sentence templates (TODO-6593, examples/apps/hsk1_tutor/docs/Hsk1SentencePracticePlan.md section 7, templates.json): a template is a frame whose slots
are `[category]` or `[word/word]`. The check enumerates every fill the slots allow (minus the template's excluded words) and
mirrors the grader of engine_slots.prime without attested pairs: it fails a template when some fill has a pair a slot rule
refuses or a broken pattern (two actions, 吗 not last, a measure word its noun refuses), and when fewer than three fills are
right. A fill the rules do not cover is "unsure" at run time and is never offered, so it is not an error.

The English of a template (TODO-6660) is built from `{...}` markers by engine_template_english.prime; `template_english` below
mirrors it, and the check fails a fill whose English keeps a marker, a "(s)" or "/" alternative, a bracket, a comma or a
double space. `--sentences` prints the English of one fill per template.

    python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py --gaps

adds the content-gap tables (examples/apps/hsk1_tutor/docs/Hsk1ContentGaps.md): what each file holds against what the plans promise (pictures,
character origins, groups, sentence bands, slot rules, usage notes, items per skill, templates, traditional and Taiwan data).
The plain check is unchanged; the tables only measure.
"""

import collections
import json
import os
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
# COURSE_DIR checks another folder (a scratch copy of the course), as for the app.
COURSE = pathlib.Path(os.environ.get("COURSE_DIR") or ROOT / "examples" / "apps" / "hsk1_tutor" / "course")
ITEM_FILES = ["items_location.json", "items_reading.json", "items_sentence.json", "items_sound.json", "placement.json"]
ITEM_FIELDS = ["id", "skill", "role", "lesson", "modality", "format", "difficulty", "scoring", "prompt", "answers", "words"]
SCORINGS = {"choice", "typed", "rubric", "order", "pinyin"}
ROLES = {"check", "withheld", "remediation", "placement"}
# Slot-grading categories (examples/apps/hsk1_tutor/docs/Hsk1SentencePracticePlan.md section 4); keep in step with vocabulary_categories() in
# course_validate_structure.prime.
CATEGORIES = set(
    "person animal food drink place time number measure object action quality adverb modal pronoun particle question "
    "expression locative conjunction preposition abstract language media vehicle quantity".split()
)
# Parts of speech of a vocabulary entry's `pos` (TODO-6555); keep in step with part_of_speech_tokens() in
# course_validate_structure.prime.
PART_OF_SPEECH = set(
    "noun verb modal adjective adverb pronoun question number quantity measure particle affix conjunction preposition "
    "locative interjection phrase".split()
)
TEMPLATE_FIELDS = {"id", "frame", "english", "excluded", "band", "patterns", "note"}
MAX_TEMPLATE_SLOTS = 4
MIN_RIGHT_FILLS = 3
SLOT_FIELDS = {"words", "before", "beforeNot", "after", "afterNot", "beforeHint", "afterHint", "phrase"}
KINDS = {"origin_lost", "pictograph", "meaning_sound", "idea_compound"}
PUNCT = set("。，、？！：；“”‘’（）《》…—,.?!:;\"'()-")
BANDS = ("short", "medium", "long")
# The landscapes web_path_art.prime draws (course/path.json `landscape`).
LANDSCAPES = {"rice-terraces", "river-bridge", "clock-tower", "market-street", "old-town", "mountain-pass"}
SENTENCE_FORMATS = {"typed", "order", "roleplay"}
SENTENCE_MODALITIES = {"production", "reading"}
NUMERALS = set("零一二三四五六七八九十百千")
ITEM_TAGS = ("sentence", "targets", "patterns", "band", "meaning")
LINE_TAGS = ("targets", "patterns", "band", "difficulty", "kind")
# What a group line is (TODO-6610): only a "sentence" is offered for use practice; a "phrase" is a fragment (a number such as
# 十一) and a "list" an enumeration (我，你，他，她。). A sentence needs a word that can carry it: an action, a quality or an
# expression (谢谢！ is a complete utterance).
LINE_KINDS = {"sentence", "phrase", "list"}
SENTENCE_CARRIERS = {"action", "quality", "expression"}
# Words that carry a sentence although their category is not one of those: 怎么样 is a predicate (他怎么样？).
# 想 (我想你), 要 (我要这个), 不要 (我不要这个) and 可以 (可以！) are the main verb or the whole answer when no other verb follows.
# (多 and 少 are qualities and 病 and 下 actions in vocabulary.json since TODO-6786, so they need no entry here.)
SENTENCE_CARRIER_WORDS = {"怎么样", "想", "要", "不要", "可以"}
# Words the sentence-count check leaves out: the grammar particles are practised as contrasts (TODO-6556), not by counting
# sentences (examples/apps/hsk1_tutor/docs/Hsk1SentencePracticePlan.md section 7).
PARTICLES = set("的 了 吗 呢 吧 们".split())
# How many sentences of each length band a content word of a complete group needs (TODO-6611, plan section 7).
MIN_PER_BAND = 3
ONLY_IN_ZAIJIAN = (
    "stands alone only with a verb (再说, 再来, 见面) of a later group; in groups 1 to 5 it is natural only inside 再见, "
    "and 再见 is a farewell, not a verb (TODO-6637)"
)
# Words that cannot reach the minimum in a band yet, by the plan's rule: a content word of a complete group needs three
# sentences of every band, except where the building order leaves no natural sentence. Every entry is {word: {band: reason}};
# the check reports an exemption that is no longer needed, so the list shrinks as later groups complete.
EXEMPT = {
    "再": {"short": ONLY_IN_ZAIJIAN},
    # The stories of TODO-6948 use 见 as a verb of meeting (明天见, 星期天见, 十点半见) in short lines.
    "见": {b: ONLY_IN_ZAIJIAN for b in ("medium", "long")},
    "口": {
        "short": "counts only the people of a family (三口人), and a sentence with it has six words or more (我家有四口人); "
        "三口人 alone has no verb and so is a phrase"
    },
    "些": {
        b: "does not stand alone at this level: it appears only inside 一些, 这些, 那些, 有些 and 哪些, which are words of "
        "their own" for b in BANDS
    },
    "外": {
        b: "does not stand alone at this level: it appears only inside 外国, 国外 and 外边, which are words of their own "
        "(TODO-6808)" for b in BANDS
    },
    "遍": {
        b: "needs a verb of speaking, reading or listening (再说一遍), and 说 is in a group (8) that the group of 遍 does not "
        "require" for b in ("short", "long")
    },
    "没": {
        b: "alone it needs a past-tense verb of a later group (没去, 没吃); before that it appears only inside 没有 and 没事, "
        "which are words of their own" for b in BANDS
    },
    "岁": {
        "short": "an age with no verb (我二十岁) is a phrase, and 有 or 是 would be wrong in it; a sentence with a carrier "
        "(我弟弟十岁，是学生) needs a second clause, so the sentences with 岁 start at medium"
    },
    "日": {
        "short": "is the written form of 号 and stands after a month (五月三日), so a sentence with it has six words or more; "
        "a bare 三日 is said 三号"
    },
    "年": {
        "short": "a year is read digit by digit (二零二六年), so every sentence that names one has six words or more, and "
        "一年有十二个月 needs 有 and 个, which the days-dates group does not require"
    },
    "分": {
        "short": "a time with minutes (三点十分) needs 现在是 in front of it, which makes six words, and 分 alone is not a time"
    },
}

# Words that usually carry a pitfall a learner meets (examples/apps/hsk1_tutor/docs/Hsk1WordPagePlan.md section 2); the gap report counts the ones
# with no usage note. Categories whose words are small grammar words, plus the plan's named cases.
PITFALL_CATEGORIES = {"measure", "modal", "particle", "adverb", "question", "preposition", "conjunction", "locative", "pronoun"}
PITFALL_NAMED = set(
    "不 一 没 二 两 想 要 认识 知道 会 能 可以 看 看见 再 您 喂 请 请问 你好 谢谢 不客气 对不起 没关系 再见 是 有 在 了".split()
)
# What the word page plan lists for the Advanced section (sections 3 and 5).
PLAN_PATTERN_IDS = "yan jin shi bei men che jian".split()
PLAN_MERGED = "后 发 面 系 只 几 里 钟 干".split()
PLAN_LOOKALIKES = ["人入八", "大太犬", "天夫", "土士", "日曰", "买卖", "己已"]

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


def check_tags(where, tags, tokens, vocab, patterns, required, counts, categories=None):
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
    if "kind" in required:
        kind = tags["kind"]
        if kind not in LINE_KINDS:
            problem(where, f"kind {kind!r} is not sentence, phrase or list")
        elif kind == "sentence" and categories is not None and not any(SENTENCE_CARRIERS & categories.get(w, set()) or w in SENTENCE_CARRIER_WORDS for w in words):
            problem(where, "is tagged a sentence but has no verb, adjective or expression (a list or a phrase?)")
    if counts is not None and tags.get("kind", "sentence") == "sentence":
        text = tags.get("text") or spelled(tokens)
        for target in targets:
            counts.setdefault(target, [set(), set(), set()])[BANDS.index(tags["band"])].add(text)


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


def group_scopes(groups):
    """For each group id, the words a line of that group may use: the group's own and those of the groups it requires."""
    by_id = {g.get("id"): g for g in groups}
    scopes = {}
    for gid in by_id:
        seen, todo = {gid}, [gid]
        while todo:
            for req in by_id[todo.pop()].get("requires", "").split():
                if req in by_id and req not in seen:
                    seen.add(req)
                    todo.append(req)
        scopes[gid] = {w for s in seen for batch in by_id[s].get("batches", "").split("|") for w in batch.split()}
    return scopes


def check_band_coverage(groups, counts):
    """The plan's course check (section 7): every content word of a group with contentComplete has at least MIN_PER_BAND
    sentences in every band, except the words and bands listed in EXEMPT. Reports a shortfall as a problem, and an exemption
    that is no longer needed (the word reaches the minimum, or is in no complete group) as a problem too, so the list shrinks.
    Returns the shortfalls as (word, band, count, exempt reason or None) for the report."""
    shortfalls = []
    words = []
    for g in groups:
        if g.get("contentComplete"):
            for batch in g.get("batches", "").split("|"):
                words += [w for w in batch.split() if w not in PARTICLES and w not in words]
    for word in words:
        row = counts.get(word, [set(), set(), set()])
        for band, name in enumerate(BANDS):
            have = len(row[band])
            reason = EXEMPT.get(word, {}).get(name)
            if have < MIN_PER_BAND:
                shortfalls.append((word, name, have, reason))
                if reason is None:
                    problem("groups.json", f"{word} has {have} {name} sentences, {MIN_PER_BAND} are needed (TODO-6611)")
            elif reason is not None:
                problem("examples/apps/hsk1_tutor/scripts/check_hsk1_course.py", f"EXEMPT lists {word} {name}, but it has {have} sentences: remove the exemption")
    for word, bands in EXEMPT.items():
        if word not in words:
            problem("examples/apps/hsk1_tutor/scripts/check_hsk1_course.py", f"EXEMPT lists {word}, which is in no group with contentComplete")
    return shortfalls


def print_shortfalls(shortfalls):
    print(f"content words of complete groups below {MIN_PER_BAND} sentences in a band (exempt ones give the reason):")
    for word, band, have, reason in shortfalls:
        print(f"  {word:<8}{band:<7}{have}  {'exempt: ' + reason if reason else 'MISSING'}")


def print_sentence_report(counts, vocabulary):
    print("sentences per word:   short medium  long")
    total = [0, 0, 0]
    for entry in vocabulary:
        row = counts.get(entry.get("hanzi"))
        if row:
            print(f"  {entry['hanzi']:<8}{len(row[0]):>8}{len(row[1]):>7}{len(row[2]):>6}")
            for band in range(3):
                total[band] += len(row[band])
    bare = [e["hanzi"] for e in vocabulary if e.get("hanzi") not in counts]
    print(f"{len(counts)} words are a target (word-sentence pairs: {total[0]} short, {total[1]} medium, {total[2]} long); {len(bare)} have no sentence")
    print("no sentence: " + " ".join(bare))


def side_of(rule, side, token, cats):
    """What one side of a slot rule says about a neighbour: yes, no or unsure (mirrors side_verdict in engine_slots.prime)."""
    allowed = rule.get(side, "").split()
    refused = rule.get(side + "Not", "").split()
    if token in refused:
        return "no"
    if token in allowed or any(c in allowed for c in cats):
        return "yes"
    if any(c in refused for c in cats):
        return "no"
    return "unsure"


def check_slots(slots, approved, vocabulary, groups, items):
    """slots.json and approved_pairs.json against the vocabulary and the categories, and the rules against the sentences."""
    vocab = {v["hanzi"]: str(v.get("categories", "")).split() for v in vocabulary}
    if not isinstance(slots, list):
        problem("slots.json", "must be a JSON array")
        return
    sets = {"before": {}, "after": {}}
    for i, rule in enumerate(slots):
        words = str(rule.get("words", "")).split()
        where = f"slots.json {words[0] if words else '#' + str(i + 1)}"
        for key in rule:
            if key not in SLOT_FIELDS:
                problem(where, f"unknown field {key!r}")
        for key in SLOT_FIELDS:
            if key in rule and not isinstance(rule[key], str):
                problem(where, f"field {key!r} must be a string")
        if not words:
            problem(where, "has no words")
        if not any(rule.get(k) for k in ("before", "beforeNot", "after", "afterNot")):
            problem(where, "sets no list (before, beforeNot, after or afterNot)")
        if rule.get("phrase", "") not in ("", "yes", "unit"):
            problem(where, "phrase must be yes, unit or left out")
        for word in words:
            if word not in vocab:
                problem(where, f"word {word!r} is not in vocabulary.json")
        for key in ("before", "beforeNot", "after", "afterNot"):
            for piece in str(rule.get(key, "")).split():
                if piece not in CATEGORIES and piece not in vocab:
                    problem(where, f"{key} has {piece!r}, which is neither a category nor a vocabulary word")
            if rule.get(key):
                side = "before" if key.startswith("before") else "after"
                for word in words:
                    if sets[side].get(word, i) != i:
                        problem(where, f"word {word!r} has two {side} rules")
                    sets[side][word] = i
    # A time word gets the sentence-initial slot frames of the use track (今天 ＿＿ 喝 茶, TODO-6650), which judge the word after
    # it by its after rule: every time word that is not a describing word (早, 晚) needs one.
    for word, cats in vocab.items():
        if "time" in cats and "quality" not in cats and word not in sets["after"]:
            problem("slots.json", f"the time word {word} has no rule for the word after it")
    seen = set()
    for i, pair in enumerate(approved if isinstance(approved, list) else []):
        where = f"approved_pairs.json entry {i + 1}"
        for side in ("left", "right"):
            if pair.get(side) not in vocab:
                problem(where, f"{side} {pair.get(side)!r} is not in vocabulary.json")
        key = (pair.get("left"), pair.get("right"))
        if key in seen:
            problem(where, f"pair {key[0]} {key[1]} is listed twice")
        seen.add(key)
    if not isinstance(approved, list):
        problem("approved_pairs.json", "must be a JSON array")
    # A rule must not refuse a pair the course's own sentences use (the grader accepts such a pair anyway, so a refusal
    # means the rule is wrong).
    lines = []
    for group in groups:
        lines += [line.get("words", "") for line in group.get("sentences", []) + group.get("story", [])]
    for _, item in items:
        for answer in str(item.get("answers", "")).split("|"):
            if item.get("words") and "".join(item["words"].split()) == answer:
                lines.append(item["words"])

    reported = set()
    for line in lines:
        tokens = line.split()
        for i, (left, right) in enumerate(zip(tokens, tokens[1:])):
            if vocab.get(left) is None and not left.startswith("~"):
                continue
            if vocab.get(right) is None and not right.startswith("~"):
                continue
            if (left, right) in reported:
                continue
            # A word after a `phrase` word and its place is not judged against that word (grade_slots in engine_slots.prime).
            if slot_pair_state_at(slots, vocab, tokens, i) == "no":
                reported.add((left, right))
                problem("slots.json", f"the course sentence pair {left} {right} is refused by a slot rule")


PHRASE_LINK_CATEGORIES = {"place", "locative", "pronoun", "person", "object", "number", "measure", "quality", "question"}


def phrase_absorbs(slots, vocab, before, current):
    """Whether `current` is the word a `phrase` word (在, 去) takes (mirrors absorbed_view in engine_slots.prime)."""
    rule = slot_rule_for(slots, before, "after")
    return bool(rule) and rule.get("phrase") == "yes" and slot_after_state(slots, vocab, before, current) == "yes"


def phrase_absorbs_at(slots, vocab, tokens, index):
    """Whether tokens[index] ends a place a `phrase` word takes (mirrors phrase_absorbs_at in engine_slots.prime): the word
    the phrase word accepts, or a place or locative word that follows the phrase word through link words only."""
    if index < 1:
        return False
    if phrase_absorbs(slots, vocab, tokens[index - 1], tokens[index]):
        return True
    if not {"place", "locative"} & set(slot_cats(vocab, tokens[index])):
        return False
    for k in range(index - 1, -1, -1):
        word = tokens[k]
        if word not in vocab and not word.startswith("~"):
            return False
        if k < index - 1:
            rule = slot_rule_for(slots, word, "after")
            if rule and rule.get("phrase") == "yes":
                return True
        if word != "的" and not PHRASE_LINK_CATEGORIES & set(slot_cats(vocab, word)):
            return False
    return False


def slot_rule_for(slots, word, side):
    for rule in slots:
        if word in str(rule.get("words", "")).split() and (rule.get(side) or rule.get(side + "Not")):
            return rule
    return None


def slot_cats(vocab, token):
    """A word's categories; a name is a person, or a place when written ~name:pinyin:place (token_categories)."""
    if token.startswith("~"):
        return ["place"] if token[1:].split(":")[2:3] == ["place"] else ["person"]
    return vocab.get(token, [])


def name_before_place(vocab, tokens, index):
    """Whether tokens[index] is a person's name followed by a place word (李明 家), mirroring name_before_place_at."""
    if index < 0 or index + 1 >= len(tokens) or not tokens[index].startswith("~"):
        return False
    return slot_cats(vocab, tokens[index]) == ["person"] and "place" in slot_cats(vocab, tokens[index + 1])


def slot_pair_state(slots, vocab, left, right, skip_right):
    """The verdict of the pair (left, right), mirroring pair_verdict in engine_slots.prime without attested pairs. A person's
    name right after a place word (家 李明) is refused: the name goes before the place (name_after_place, TODO-7021)."""
    if right.startswith("~") and slot_cats(vocab, right) == ["person"] and "place" in slot_cats(vocab, left):
        return "no"
    a_rule = slot_rule_for(slots, left, "after")
    a = side_of(a_rule, "after", right, slot_cats(vocab, right)) if a_rule else "none"
    b = "yes"
    if not skip_right:
        b_rule = slot_rule_for(slots, right, "before")
        b = side_of(b_rule, "before", left, slot_cats(vocab, left)) if b_rule else "none"
    if a == "no" or b == "no":
        return "no"
    if (a == "yes" and b != "unsure") or (b == "yes" and a != "unsure"):
        return "yes"
    return "unsure"


def unit_word_before(slots, vocab, tokens, index):
    """The word (星期) whose number tokens[index] is, when that word has `phrase` unit: the number ends a time phrase."""
    if index < 1 or "number" not in slot_cats(vocab, tokens[index]):
        return None
    rule = slot_rule_for(slots, tokens[index - 1], "after")
    return tokens[index - 1] if rule and rule.get("phrase") == "unit" else None


def slot_pair_state_at(slots, vocab, tokens, index):
    """The verdict of the pair (tokens[index], tokens[index + 1]) with the phrase rules of engine_slots.prime (pair_at): a word
    after a place a `phrase` word takes skips the before side of the next word, and a number after a `unit` word (星期 一)
    that the plain rules refuse is judged as that word instead, by the before side of the next word only. A word that takes a
    place before a name and its place (去 李明 家) is judged against the place (TODO-6984)."""
    if name_before_place(vocab, tokens, index + 1) and slot_after_state(slots, vocab, tokens[index], tokens[index + 2]) == "yes":
        return "yes"
    state = slot_pair_state(slots, vocab, tokens[index], tokens[index + 1], phrase_absorbs_at(slots, vocab, tokens, index))
    unit = unit_word_before(slots, vocab, tokens, index)
    if state != "no" or unit is None:
        return state
    b_rule = slot_rule_for(slots, tokens[index + 1], "before")
    b = side_of(b_rule, "before", unit, slot_cats(vocab, unit)) if b_rule else "none"
    return "no" if b == "no" else "unsure" if b == "unsure" else "yes"


def slot_after_state(slots, vocab, left, right):
    rule = slot_rule_for(slots, left, "after")
    return side_of(rule, "after", right, slot_cats(vocab, right)) if rule else "none"


def fill_state(slots, vocab, tokens, is_open):
    """right, unsure or a reason (text) for the filled frame `tokens`, mirroring grade_slots in engine_slots.prime."""
    size = len(tokens)

    unsure = False
    for i in range(size - 1):
        if not (is_open[i] or is_open[i + 1]):
            continue
        state = slot_pair_state_at(slots, vocab, tokens, i)
        if state == "no":
            return f"{tokens[i]} {tokens[i + 1]} is refused by a slot rule"
        unsure = unsure or state == "unsure"
    if "吗" in tokens and tokens.index("吗") != size - 1:
        return "吗 is not last"
    # An action right before 的 is a verb of a relative clause (吃 我 做 的 饺子), not a second action of the sentence.
    actions = [i for i, t in enumerate(tokens) if "action" in vocab.get(t, []) and not (i + 1 < size and tokens[i + 1] == "的")]
    kept = [i for i in actions if len(actions) < 2 or tokens[i] != "在"]
    for first, second in zip(kept, kept[1:]):
        if (is_open[first] or is_open[second]) and slot_after_state(slots, vocab, tokens[first], tokens[second]) == "no":
            return f"two actions, {tokens[first]} and {tokens[second]}, do not go together"
    for i, token in enumerate(tokens):
        if "measure" in vocab.get(token, []) and slot_rule_for(slots, token, "after"):
            j = i + 1
            while j < size and "quality" in vocab.get(tokens[j], []):
                j += 1
            if j < size and any(is_open[i : j + 1]) and slot_after_state(slots, vocab, token, tokens[j]) == "no":
                return f"measure word {token} does not go with {tokens[j]}"
    return "unsure" if unsure else "right"


# Regression lists of the slot rules (TODO-6727, 6736, 6777, 6779, 6780, 6787, 6710 to 6712): frames written as the segmented words of a
# sentence, every word judged as if it were an open slot. A frame in SLOT_ACCEPT must not be refused by a slot rule (unsure is
# fine: a pair no rule covers); a frame in SLOT_REFUSE must stay refused. Each natural pair a group line once avoided is in
# the first list, each odd pair a rule refused before in the second.
SLOT_ACCEPT = [
    "去 商店 买 东西",
    "去 饭店 吃 饭",
    "去 医院 看 朋友",
    "我 在 外边 吃 饭",
    "去 学校 要 十",
    "我 去 那个 店 买 东西",
    "我 回 家 吃 饭",
    "你 来 我 家 吃 饭",
    "我们 去 学校 前面 的 商店 买 水",
    "你 认识 吗",
    "你 怎么 不 和 朋友 说话",
    "我 不 和 他 去",
    "星期 一 我 不 高兴",
    "老师 星期 日 也 不 工作",
    "星期 一 去 中国",
    "星期 一 都 来 吗",
    "星期 一 工作",
    "这个 电脑 要 五 千 块",
    "饭 好 了",
    "饭 做 好 了",
    "来 吃 我 做 的 饺子",
    "吃 中国 菜",
    "我 哥哥 上 大学",
    "你 想 上 大学 吗",
    "我 在 椅子 上 吃 饭",
    "外边 在 下 雨",
    "她 喜欢 在 家",
    "我 想 问 老师 一 个 问题",
    "我 姐姐 在 一 个 饭店 上班",
    "下班 后 去 看 电影",
    "我 家 有 很 多 书",
    "我 想 买 很 多 水果",
    "商店 里 人 很 多",
    "那 件 小 的 也 很 好看",
    "坐 火车 去 太 慢 了",
    "我 想 要 小 的",
    "我们 买 那 件 吧",
    "穿 新 衣服 去 看 电影",
    "你 能 和 我 去 吗",
    "病 好 了 一点儿",
    "你 想 看 吗",
    "外边 有点儿 冷",
    "老师 月",
    "他 天",
    "我 星期 一 不 去",
    "这些 水果 要 二 十 块",
    "手机 要 五 千 块",
    "我们 回 学校 吃 饭",
    "我 在 哪个 公司 工作",
    "我 坐 出租车 上学",
    "我 买 了 新 衣服",
    "苹果 卖 五 块",
    "你 看见 他 了 吗",
    "我 哥哥 二 十 岁",
    "外边 下雨 了",
    "今天 晚上 外边 很 冷",
    "那 天 我 很 高兴",
    "我 觉得 外边 很 冷",
    "你 觉得 呢",
    "星期 一 下午 做 什么",
    "我 要 茶",
    "我们 大家 都 不 太 说话",
    "六 点 半 起床",
    "他 是 外国 人",
    "我 姐姐 在 国外 工作",
    "我 想 去 外国",
    "你 吃 了 饭 吗",
    "我 要 多 休息",
    "我 喜欢 吃 苹果",
    "你 会 说 汉语",
    "我 家 有 三 口 人",
    # The sentence-initial frames of a time word (TODO-6650): 今天 ＿＿ 喝 茶, 今天 ＿＿ 不 喝 ＿＿.
    "今天 我 喝 茶",
    "明天 我们 不 去 学校",
    "现在 他 在 家",
    # Pairs of the graded stories (TODO-6948): thanks to a person, 有没有 questions, dates before 是, meeting at a time
    # with 见 and the 是……的 of a past event.
    "谢谢 老师",
    "你 有 没有 猫",
    "星期天 是 十 一 号",
    "十 号 是 星期天",
    "我们 星期天 见",
    "十 点 见",
    "我们 是 去年 认识 的",
    "我 能 做 吗",
    "这 本 书 是 你 的 吗",
    "这里 有 吗",
    "上面 的 是 书",
    "我们 去 外边 喝 茶",
    "你 会 是 一 个 好 老师",
    "我 上 汉语 课",
    "同学 们 好",
    "我 写 对 了 吗",
    "爸爸 唱 中国 歌",
    "谢谢 爸爸",
    "你 怎么 了",
    "我 玩 雪",
    "好 一点儿 了",
    "八 块 吧",
    # A name before a place stands for whose place it is, and a name marked as a place is one (TODO-6984).
    "我 去 ~李明:lǐmíng 家",
    "我 在 ~王:wáng 家 吃 饭",
    "我 去 ~北京:běijīng:place",
]

SLOT_REFUSE = [
    "学校 买",
    "桌子 上 吃",
    "学校 吃",
    "家 喝",
    "学校 看",
    "学校 做",
    "学校 要",
    "再 吃 水",
    "个 书",
    "个 水",
    "个 衣服",
    "三 我",
    "老师 个",
    "我 很 买",
    "他 的 去",
    "吗 我",
    "杯子 要 水",
    "水 要 喝",
    "三 去",
    "他 上 个",
    "我 听 苹果",
    "我 说 水",
    "我 唱 苹果",
    "我 穿 手机",
    "我 写 苹果",
    "他 住 苹果",
    "他 坐 苹果",
    "我 给 苹果",
    "我 会 苹果",
    "一 口 苹果",
    "我 爸爸 苹果",
    "苹果 起床",
    "第 苹果",
    "一些 去",
    "哪 书",
    "这 书",
    "我 很 这里",
    "我 外",
    "他 很 外",
    "外 书",
    "是 外",
    "去 外",
    "她 苹果 工作",
    "今天 一 去",
    "现在 个 喝",
    "我 去 ~李明:lǐmíng",
    "我 去 ~李明:lǐmíng 吃",
    # A name goes before the place it owns, never after it (TODO-7021).
    "我 去 家 ~李明:lǐmíng",
    "我 回 家 ~李明:lǐmíng",
    "我 在 学校 ~李明:lǐmíng",
]


def check_slot_cases(slots, vocabulary):
    """SLOT_ACCEPT frames are not refused and SLOT_REFUSE frames are, by the rules of engine_slots.prime (mirrored here)."""
    vocab = {v["hanzi"]: str(v.get("categories", "")).split() for v in vocabulary}
    for frame, accepted in [(f, True) for f in SLOT_ACCEPT] + [(f, False) for f in SLOT_REFUSE]:
        tokens = frame.split()
        for token in tokens:
            if token not in vocab and not token.startswith("~"):
                problem("slots.json", f"the regression frame {frame!r} names {token!r}, which is not in vocabulary.json")
        refused = fill_state(slots, vocab, tokens, [True] * len(tokens)) not in ("right", "unsure")
        if accepted and refused:
            problem("slots.json", f"the natural frame {frame!r} is refused by a slot rule")
        if not accepted and not refused:
            problem("slots.json", f"the odd frame {frame!r} is no longer refused by a slot rule")


def template_candidates(piece, vocab, excluded):
    """The words a slot piece (a category or words separated by /) may be filled with."""
    if piece in CATEGORIES:
        words = [w for w, cats in vocab.items() if piece in cats]
    else:
        words = piece.split("/")
    return [w for w in words if w not in excluded]


def check_template_frame(where, entry, vocab, patterns):
    """The shape of one template; returns (fixed tokens with None for a slot, the word list of each slot) or None."""
    excluded = set(str(entry.get("excluded", "")).split())
    for word in excluded:
        if word not in vocab:
            problem(where, f"excluded word {word!r} is not in vocabulary.json")
    for pattern in str(entry.get("patterns", "")).split():
        if pattern not in patterns:
            problem(where, f"pattern {pattern!r} is not a grammar point with a skill")
    frame = str(entry.get("frame", "")).split()
    pieces, fixed = [], []
    for token in frame:
        if token.startswith("[") and token.endswith("]"):
            pieces.append(token[1:-1])
            fixed.append(None)
        else:
            if token not in vocab:
                problem(where, f"word {token!r} is not in vocabulary.json")
            fixed.append(token)
    if not 1 <= len(pieces) <= MAX_TEMPLATE_SLOTS:
        problem(where, f"needs 1 to {MAX_TEMPLATE_SLOTS} slots")
        return None
    english = str(entry.get("english", ""))
    used = {int(token) for marker in re.findall(r"\{([^}]*)\}", english) for token in marker.split() if token.isdigit()}
    for number in range(1, len(pieces) + 1):
        if number not in used:
            problem(where, f"the English template does not use slot {number}")
    if any(number > len(pieces) for number in used):
        problem(where, "the English template uses a slot the frame does not have")
        return None
    lists = []
    for piece in pieces:
        words = template_candidates(piece, vocab, excluded)
        for word in words:
            if word not in vocab:
                problem(where, f"slot [{piece}] names {word!r}, which is not in vocabulary.json")
        if not words:
            problem(where, f"slot [{piece}] has no words")
        lists.append([w for w in words if w in vocab])
    if any(not words for words in lists):
        return None
    if entry.get("band") != band_of(frame):
        problem(where, f"band {entry.get('band')!r} does not match the frame ({band_of(frame)})")
    return fixed, lists


# English of template sentences: a mirror of engine_template_english.prime (keep the two in step).
PRONOUNS = {"我": "I", "他": "he", "她": "she", "我们": "we", "他们": "they", "她们": "they", "你": "you", "你们": "you",
            "您": "you", "大家": "everyone"}
KIN = set("爸爸 妈妈 哥哥 姐姐 弟弟 妹妹 儿子 女儿 男朋友 女朋友 家人".split())
NO_ARTICLE = set(("cooked rice|bread|noodles|fruit|dinner|lunch|breakfast|water|tea|milk|clothes|money|home|school|university|"
                  "primary school|secondary school|China").split("|"))
BASE_VERB_SUBJECTS = set("你 你们 您 我们 他们 她们 家人".split())
TEMPLATE_SAMPLES = []


def short_gloss(gloss, hanzi):
    text = gloss.get(hanzi)
    if text is None:
        return hanzi
    head = re.split(r"[,;(]", text, maxsplit=1)[0].strip()
    return head[3:].strip() if head.startswith("to ") else head


def subject_kind(hanzi):
    """0 is I, 1 is you, we, they and plurals, 2 is he, she, a name or a single noun."""
    if hanzi == "我":
        return 0
    return 1 if hanzi in BASE_VERB_SUBJECTS else 2


def noun_phrase(word, definite):
    if word in NO_ARTICLE:
        return word
    if definite:
        return "the " + word
    return ("an " if word[:1] in "aeiou" else "a ") + word


def expand_marker(gloss, marker, fills):
    parts = marker.split()
    head = parts[0] if parts else ""

    def fill(token):
        return fills[int(token) - 1]

    if head.isdigit():
        return short_gloss(gloss, fill(head))
    if head == "who":
        word = fill(parts[1])
        if word in PRONOUNS:
            return PRONOUNS[word]
        return ("my " if word in KIN else "the ") + short_gloss(gloss, word)
    if head in ("a", "the"):
        return noun_phrase(short_gloss(gloss, fill(parts[1])), head == "the")
    if head == "lang":
        name = short_gloss(gloss, fill(parts[1]))
        return name[: -len(" language")] if name.endswith(" language") else name
    if head == "num":
        number = fill(parts[1])
        noun = short_gloss(gloss, fill(parts[2])) if parts[2].isdigit() else parts[2]
        if number != "一":
            noun = "children" if noun == "child" else noun + "s"
        return short_gloss(gloss, number) + " " + noun
    kind = subject_kind(fills[0])
    verbs = {"s": ("s", ""), "es": ("es", ""), "do": ("does", "do"), "have": ("has", "have")}
    if head in verbs:
        return verbs[head][0 if kind == 2 else 1]
    if head == "be":
        return ("am", "are", "is")[kind]
    return "{" + marker + "}"


def template_english(gloss, english, fills):
    out, at = "", 0
    for m in re.finditer(r"\{([^}]*)\}", english):
        out += english[at:m.start()]
        at = m.end()
        # {s} after a verb that ends in a consonant and y writes "ies": study, studies (TODO-6811)
        if m.group(1) == "s" and subject_kind(fills[0]) == 2 and re.search(r"[^aeiou]y$", out):
            out = out[:-1] + "ies"
        else:
            out += expand_marker(gloss, m.group(1), fills)
    text = out + english[at:]
    return text[:1].upper() + text[1:]


def english_problem(text):
    """What is wrong with the English of one fill, or None."""
    if "{" in text or "}" in text:
        return "keeps a marker"
    if "(" in text or ")" in text or "/" in text or "," in text:
        return "keeps a bracket, a slash or a comma"
    if "  " in text or text != text.strip() or not text.endswith("."):
        return "has stray spaces or no full stop"
    if not text[:1].isupper():
        return "does not start with a capital"
    return None


def check_templates(templates, slots, vocabulary, patterns):
    """templates.json: well-formed, and no fill of any template breaks a slot rule (see the module docstring)."""
    if not isinstance(templates, list):
        problem("templates.json", "must be a JSON array")
        return
    vocab = {v["hanzi"]: str(v.get("categories", "")).split() for v in vocabulary}
    gloss = {v["hanzi"]: str(v.get("gloss", "")) for v in vocabulary}
    seen = set()
    for i, entry in enumerate(templates):
        where = f"templates.json {entry.get('id', '#' + str(i + 1))}"
        for key in entry:
            if key not in TEMPLATE_FIELDS:
                problem(where, f"unknown field {key!r}")
        for key in ("id", "frame", "english", "band"):
            if not isinstance(entry.get(key), str) or not entry.get(key):
                problem(where, f"has no {key}")
        if not str(entry.get("id", "")).startswith("T-") or " " in str(entry.get("id", "")):
            problem(where, "id must start with T- and have no space (the selector remembers generated sentences by it)")
        if entry.get("id") in seen:
            problem(where, "id is used twice")
        seen.add(entry.get("id"))
        shape = check_template_frame(where, entry, vocab, patterns)
        if shape is None:
            continue
        fixed, lists = shape
        is_open = [f is None for f in fixed]
        picks = [[]]
        for words in lists:
            picks = [pick + [w] for pick in picks for w in words]
        right, wrong, bad_english = 0, [], []
        for pick in picks:
            iterator = iter(pick)
            tokens = [next(iterator) if f is None else f for f in fixed]
            state = fill_state(slots, vocab, tokens, is_open)
            if state == "right":
                right += 1
                english = template_english(gloss, str(entry.get("english", "")), pick)
                if right == 1:
                    TEMPLATE_SAMPLES.append((entry.get("id"), " ".join(tokens), english))
                why = english_problem(english)
                if why:
                    bad_english.append(f"{' '.join(tokens)} -> {english!r} ({why})")
            elif state != "unsure":
                wrong.append(f"{' '.join(tokens)} ({state})")
        if wrong:
            problem(where, f"{len(wrong)} fills break a slot rule, e.g. {'; '.join(wrong[:3])}")
        if bad_english:
            problem(where, f"{len(bad_english)} fills have bad English, e.g. {'; '.join(bad_english[:3])}")
        if right < MIN_RIGHT_FILLS:
            problem(where, f"only {right} fills are right; at least {MIN_RIGHT_FILLS} are needed")


SCRIPT_NOTE_KINDS = {"pattern", "merged", "use"}
CONFUSABLE_KINDS = {"look", "sound"}


def check_traditional(traditional, vocab, characters):
    """traditional.json: words are vocabulary words, characters are course characters, forms keep the word's length."""
    if not isinstance(traditional, dict):
        problem("traditional.json", "must be a JSON object with words and characters")
        return {}
    for entry in traditional.get("words", []):
        where = f"traditional.json word {entry.get('hanzi', '?')}"
        if entry.get("hanzi") not in vocab:
            problem(where, "is not a vocabulary word")
        form = entry.get("traditional", "")
        if len(form) != len(entry.get("hanzi", "")) or not form:
            problem(where, f"form {form!r} must have the same number of characters")
        if form == entry.get("hanzi") and not entry.get("taiwanWord"):
            problem(where, "is the same in both scripts and has no Taiwan word: leave it out")
    forms = {}
    for entry in traditional.get("characters", []):
        where = f"traditional.json character {entry.get('hanzi', '?')}"
        if entry.get("hanzi") not in characters:
            problem(where, "is not a course character")
        if len(entry.get("traditional", "")) != 1:
            problem(where, "traditional must be one character")
        forms[entry.get("hanzi")] = entry.get("traditional", "")
    counts = {}
    for entry in traditional.get("strokes", []):
        form, strokes = entry.get("traditional"), entry.get("strokes")
        where = f"traditional.json strokes {form}"
        if not isinstance(strokes, int) or isinstance(strokes, bool) or not 1 <= strokes <= 40:
            problem(where, "strokes must be a whole number between 1 and 40")
        if form in counts:
            problem(where, "has two stroke counts")
        counts[form] = strokes
    shown = [e.get("traditional", "") for e in traditional.get("characters", [])]
    shown += [e.get("traditional", "") for e in traditional.get("words", [])]
    for text in shown:
        for ch in text:
            if ch not in counts:
                problem(f"traditional.json {text}", f"{ch!r} has no stroke count")
    return forms


def check_script_notes(notes, forms, characters):
    """script_notes.json: simplification patterns, merged-character notes and the one line on where traditional is used."""
    if not isinstance(notes, list):
        problem("script_notes.json", "must be a JSON array")
        return
    ids, merged, uses = set(), set(), 0
    for i, entry in enumerate(notes):
        kind = entry.get("kind")
        where = f"script_notes.json {kind} {entry.get('id') or entry.get('chars') or '#' + str(i + 1)}"
        if kind not in SCRIPT_NOTE_KINDS:
            problem(where, "kind must be pattern, merged or use")
            continue
        if not entry.get("note"):
            problem(where, "has no note")
        if kind == "use":
            uses += 1
        elif kind == "pattern":
            for field in ("id", "simplified", "traditional", "chars"):
                if not entry.get(field):
                    problem(where, f"has no {field}")
            if entry.get("id") in ids:
                problem(where, "id appears twice")
            ids.add(entry.get("id"))
            for ch in entry.get("chars", "").split():
                if ch not in characters:
                    problem(where, f"{ch!r} is not a course character")
                elif forms.get(ch, ch) == ch:
                    problem(where, f"{ch} has no different traditional form in traditional.json")
        else:
            ch = entry.get("chars", "")
            if ch not in characters or ch not in forms:
                problem(where, "must be one course character that has a traditional form")
                continue
            if ch in merged:
                problem(where, "appears twice")
            merged.add(ch)
            if forms[ch] not in entry.get("note", ""):
                problem(where, f"the note must name the traditional form {forms[ch]}")
    if uses != 1:
        problem("script_notes.json", f"needs exactly one use note, has {uses}")


TAIWAN_KINDS = {"word", "reading", "friend"}


def check_taiwan(notes, vocab):
    """taiwan.json: curated notes on course words (other Taiwan words, readings and false friends), each with its line."""
    if not isinstance(notes, list):
        problem("taiwan.json", "must be a JSON array")
        return
    seen = set()
    for i, entry in enumerate(notes):
        where = f"taiwan.json {entry.get('kind')} {entry.get('hanzi', '#' + str(i + 1))}"
        if entry.get("hanzi") not in vocab:
            problem(where, "is not a vocabulary word")
        if entry.get("kind") not in TAIWAN_KINDS:
            problem(where, "kind must be word, reading or friend")
        if not entry.get("taiwan") or not entry.get("note"):
            problem(where, "needs the Taiwan form and the note")
        if entry.get("kind") == "word" and not entry.get("pinyin"):
            problem(where, "a Taiwan word needs its pinyin")
        key = (entry.get("hanzi"), entry.get("kind"), entry.get("taiwan"))
        if key in seen:
            problem(where, "appears twice")
        seen.add(key)


def check_group_word_scope(where, words, group, groups, scopes, vocab, skip_names=False):
    """course_validate_group_content.prime check_word_in_scope: a word is a vocabulary word, is in a group and that group
    is the group's own or one it requires (directly or not), or the group borrows it (`borrows`, TODO-6560). Names (~) and
    punctuation are skipped in lines."""
    borrows = group.get("borrows", "").split()
    owners = {}
    for other in groups:
        for batch in other.get("batches", "").split("|"):
            for w in batch.split():
                owners.setdefault(w, other.get("id"))
    for token in words.split():
        if skip_names and token.startswith("~"):
            continue
        if is_punct(token):
            continue
        if token not in vocab:
            problem(where, f"uses {token!r}, a token that is no vocabulary word, name or punctuation mark")
        elif token not in owners:
            problem(where, f"uses {token!r}, a word that is in no group")
        elif token not in scopes[group.get("id")] and token not in borrows:
            problem(where, f"uses a word of a group it neither requires nor borrows: {token}")


# The size of a group's story (TODO-6948, TODO-6949): a graded dialogue or narrative of 15 to 25 lines with 4 or 5
# comprehension questions.
STORY_LINES = (15, 25)
STORY_QUESTIONS = (4, 5)


def check_story_size(where, group):
    lines, questions = len(group.get("story", [])), len(group.get("questions", []))
    if not STORY_LINES[0] <= lines <= STORY_LINES[1]:
        problem(where, f"has a story of {lines} lines (it needs {STORY_LINES[0]} to {STORY_LINES[1]})")
    if not STORY_QUESTIONS[0] <= questions <= STORY_QUESTIONS[1]:
        problem(where, f"has {questions} story questions (it needs {STORY_QUESTIONS[0]} to {STORY_QUESTIONS[1]})")


def check_story_speaker(where, group, line, groups, scopes, vocab):
    """course_validate_group_content.prime check_line_speaker: a story line's speaker is empty, a `~name:pinyin` name or a
    vocabulary word the group may use."""
    speaker = line.get("speaker", "")
    if not speaker:
        return
    if speaker.startswith("~"):
        parts = speaker[1:].split(":")
        if len(parts) != 2 or not parts[0] or not parts[1]:
            problem(where, f"speaker {speaker!r} has no pinyin (write ~name:pinyin)")
        return
    check_group_word_scope(f"{where} speaker", speaker, group, groups, scopes, vocab)


# The most words a group may borrow (course_validate_group_content.prime borrow_limit, TODO-6560).
BORROW_LIMIT = 6


def check_group_borrows(where, group, groups, scopes, vocab):
    """course_validate_group_content.prime check_group_borrows and check_line_borrowed_targets: at most BORROW_LIMIT
    borrowed words, each a vocabulary word of another group that the group does not already require, and never a target
    of the group's lines (a borrowed word is taught in its own group)."""
    borrows = group.get("borrows", "").split()
    if len(borrows) > BORROW_LIMIT:
        problem(where, f"borrows more than {BORROW_LIMIT} words")
    owners = {w for g in groups for b in g.get("batches", "").split("|") for w in b.split()}
    for word in borrows:
        if word not in vocab or word not in owners:
            problem(where, f"borrows a word that is in no group: {word}")
        elif word in scopes[group.get("id")]:
            problem(where, f"borrows a word of its own or of a group it requires: {word}")
    for line in group.get("sentences", []) + group.get("story", []):
        for target in line.get("targets", "").split():
            if target in borrows:
                problem(where, f"has a line whose target is a borrowed word: {target}")


def check_group_contrasts(g, groups, scopes, vocab, illustration):
    """course_validate_contrast.prime (TODO-6556): a contrast pair belongs to a word that is marked contrast and is of its
    own group or of an earlier one (the word's own group may have no words to show it with, TODO-6809, and then has no
    pair of its own); both lines pass the rules of a sentence (words in scope, the segmentation spells the text, a meaning), differ, and the
    word is in at least one of them."""
    own = {w for batch in g.get("batches", "").split("|") for w in batch.split()}
    seen = set()
    for pair in g.get("contrasts", []):
        word = pair.get("word", "")
        where = f"groups.json {g.get('id', '?')} contrast {word}"
        if word not in vocab:
            problem(where, "is for a word that is not in the vocabulary")
            continue
        if illustration.get(word) != "contrast":
            problem(where, "is for a word that is not marked contrast")
        if word not in own:
            owner = next((o for o in groups if any(word in b.split() for b in o.get("batches", "").split("|"))), None)
            order = [o.get("id") for o in groups]
            if owner is None or order.index(owner.get("id")) > order.index(g.get("id")):
                problem(where, "is for a word of a later group")
            elif any(p.get("word") == word for p in owner.get("contrasts", [])):
                problem(where, "is for a word that its own group has a pair for")
        if word in seen:
            problem(where, "has two pairs for the same word")
        seen.add(word)
        lines = [pair.get("a", {}), pair.get("b", {})]
        for line in lines:
            if not line.get("text") or not line.get("meaning") or not line.get("words"):
                problem(where, "has a line without text, words or meaning")
                continue
            check_tokens(where, line["words"], vocab)
            joined = "".join(t[1:].split(":")[0] if t.startswith("~") else t for t in line["words"].split())
            if joined != line["text"]:
                problem(where, f"the words of {line['text']!r} do not spell it")
            for token in line["words"].split():
                # ~name:pinyin, or ~name:pinyin:place for a name that is a place (TODO-6984).
                if token.startswith("~") and (token.split(":")[2:] not in ([], ["place"]) or not token.split(":")[1]):
                    problem(where, f"name {token!r} has no pinyin (write ~王:wáng)")
            check_group_word_scope(f"{where} {line['text']}", line["words"], g, groups, scopes, vocab, True)
        if lines[0].get("text") == lines[1].get("text"):
            problem(where, "has two lines that are the same")
        if not any(word in line.get("text", "") for line in lines):
            problem(where, "has no line that uses the word")


def story_core(vocab, line):
    """line_core: the story text without a closing mark (the last token when it is no vocabulary word and no name)."""
    tokens = line.get("words", "").split()
    text = line.get("text", "")
    if tokens:
        last = tokens[-1]
        if last not in vocab and not last.startswith("~") and len(text) > len(last):
            return text[: len(text) - len(last)]
    return text


def check_group_question(where, group, q, groups, scopes, vocab):
    """course_validate_group_content.prime check_group_question and check_question_copies_story."""
    qwhere = f"{where} {q.get('id', '?')}"
    kind = q.get("kind")
    choice = kind == "choice"
    if not choice and kind != "typed":
        problem(qwhere, "has a kind that is not choice or typed")
    if not q.get("prompt") or not q.get("answers"):
        problem(qwhere, "has no prompt or answers")
    answers = q.get("answers", "").split("|")
    for line in group.get("story", []):
        core = story_core(vocab, line)
        if core and kind == "typed" and core in answers:
            problem(qwhere, "is a typed question whose answer is a story line")
        if core and choice and core in q.get("prompt", ""):
            problem(qwhere, "is a choice question whose prompt quotes a story line")
    if not q.get("why"):
        problem(qwhere, "has no why")
    options = [o for o in q.get("options", "").split(" / ") if o]
    if choice and not 3 <= len(options) <= 4:
        problem(qwhere, "is a choice question without three or four options")
    if choice and answers[0] not in options:
        problem(qwhere, "is a choice question whose answer is not an option")
    if not choice and options:
        problem(qwhere, "is a typed question with options")
    text = f"{q.get('prompt', '')} {q.get('options', '')} {q.get('answers', '')}"
    words = q.get("words", "")
    check_group_word_scope(qwhere, words, group, groups, scopes, vocab)
    for token in words.split():
        if token not in text:
            problem(qwhere, f"lists the question word {token!r}, which its text does not use")
    listed = set(words)
    if any("\u4e00" <= c <= "\u9fff" and c not in listed for c in text):
        problem(qwhere, "has Chinese text that its words do not list")


# The code points of the pinyin vowels with a tone mark (engine_text.prime pinyin_tone) and of the punctuation the app counts
# (is_punct_cp); the choice-option rules read them.
TONE_MARKED = {257, 275, 299, 333, 363, 470, 225, 233, 237, 243, 250, 472, 462, 283, 464, 466, 468, 474, 224, 232, 236, 242, 249, 476}
PUNCT_CP = (set(range(33, 48)) | set(range(58, 65)) | set(range(91, 97)) | set(range(123, 127))
            | {12290, 65292, 65281, 65311, 12289, 65307, 65306, 8220, 8221, 8216, 8217, 8230, 65288, 65289, 12298, 12299, 183})


def has_hanzi(text):
    return any(19968 <= ord(c) <= 40959 for c in text)


def choice_options(prompt):
    """course_choices.prime choice_options: the options written after the question, as "A x B y" or "x / y / z"."""
    ascii_mark, wide_mark = prompt.rfind("?"), prompt.rfind("？")
    if ascii_mark >= 0 and ascii_mark + 1 > wide_mark:
        rest = prompt[ascii_mark + 1:]
    elif wide_mark >= 0:
        rest = prompt[wide_mark + 1:]
    else:
        rest = ""
    rest = rest.lstrip(" ")
    if rest.startswith("A ") and " B " in rest:
        options, start, letter = [], 2, ord("A")
        while True:
            marker = f" {chr(letter + 1)} "
            nxt = rest.find(marker, start)
            options.append(rest[start: len(rest) if nxt < 0 else nxt])
            if nxt < 0:
                return options
            start, letter = nxt + 3, letter + 1
    if " / " in rest:
        return rest.split(" / ")
    return []


def check_choice_item(where, item, vocab):
    """course_validate_choices.prime and course_validate_options.prime, and its pinyin options (check_pinyin_options below)."""
    answers = str(item.get("answers", "")).split("|")
    prompt = str(item.get("prompt", ""))
    scoring = item.get("scoring")
    if scoring not in ("choice", "order"):
        for answer in answers:
            if (has_hanzi(answer) or len(answer) >= 3) and answer in prompt:
                problem(where, "the typed prompt contains its own answer")
    if scoring != "choice":
        return
    options = choice_options(prompt)
    answer = options.index(answers[0]) if answers[0] in options else -1
    if len(options) >= 2 and answer < 0:
        problem(where, "the answer is not one of the written options")
    if len(options) == 2 and item.get("modality") != "listening":
        problem(where, "a choice item that is not a listening item has only two options")
    if len(options) >= 2:
        for n, first in enumerate(options):
            if first in options[n + 1:]:
                problem(where, "two options are the same")
        check_pinyin_options(where, prompt, options)
        if prompt.startswith(("Which word", "Which character")):
            for option in options:
                is_part = len(option) == 1 and any(option in word for word in vocab)
                if has_hanzi(option) and option not in vocab and not is_part:
                    problem(where, "a word option is not a vocabulary entry")
    if len(options) >= 3 and answer >= 0:
        features = (has_hanzi, lambda t: any(ord(c) in TONE_MARKED for c in t), lambda t: any(ord(c) in PUNCT_CP for c in t))
        for feature in features:
            mine = feature(options[answer])
            if not any(feature(o) == mine for n, o in enumerate(options) if n != answer):
                problem(where, "the answer is the only option that differs in script, tone marking or punctuation")
        others = [len(o) for n, o in enumerate(options) if n != answer]
        shortest, longest, mine = min(others, default=1000), max(others, default=0), len(options[answer])
        if (mine * 2 < shortest and shortest - mine >= 3) or (mine > longest * 2 and mine - longest >= 3):
            problem(where, "the answer is the only option of its length class")


def check_answer_positions(items, skills):
    """check_answer_positions: more than half of a skill's choice answers (four or more) in one written position."""
    for skill in skills:
        places = [0] * 6
        total = 0
        for _, item in items:
            if item.get("skill") == skill and item.get("scoring") == "choice":
                options = choice_options(str(item.get("prompt", "")))
                answer = str(item.get("answers", "")).split("|")[0]
                if answer in options and options.index(answer) < 6:
                    places[options.index(answer)] += 1
                    total += 1
        if total >= 4 and any(count * 2 > total for count in places):
            problem(f"skill {skill}", "more than half of its choice answers are written in one position")


def check_artifacts(doc, vocab, regions, groups):
    """artifacts.json (TODO-6964): everyday reading pieces, two or more per path region. Mirrors course_artifacts.prime and
    also checks that a piece uses only the words of the groups of its region and of the regions before it."""
    pieces = (doc or {}).get("artifacts")
    if not isinstance(pieces, list):
        problem("artifacts.json", "must be an object with an array \"artifacts\"")
        return
    by_group = {g["id"]: g for g in groups}
    scope, scopes = set(), {}
    for r in regions or []:
        for gid in r.get("groups", "").split():
            g = by_group.get(gid)
            if g:
                scope.update(g.get("batches", "").replace("|", " ").split())
        scopes[r.get("id")] = set(scope)
    kinds = {"chat", "note", "sign", "schedule", "menu", "weather"}
    counts = collections.Counter()
    seen = set()
    for piece in pieces:
        pid = piece.get("id", "?")
        where = f"artifacts.json {pid}"
        if pid in seen:
            problem(where, "is the id of two pieces")
        seen.add(pid)
        for field in ("id", "region", "kind", "title", "place"):
            if not piece.get(field):
                problem(where, f"needs a {field}")
        if piece.get("kind") not in kinds:
            problem(where, f"has an unknown kind {piece.get('kind')!r}")
        region = piece.get("region")
        if region not in scopes:
            problem(where, f"names no region of the path: {region!r}")
        counts[region] += 1
        lines = piece.get("lines", [])
        if len(lines) < 3:
            problem(where, "has fewer than three lines")
        for line in lines:
            words, text = line.get("words", ""), line.get("text", "")
            if not words or not text or not line.get("meaning"):
                problem(where, "has a line without its text, words or meaning")
                continue
            joined = ""
            for token in words.split(" "):
                if token.startswith("~"):
                    joined += token[1:].split(":")[0]
                    continue
                joined += token
                if has_hanzi(token):
                    if token not in vocab:
                        problem(where, f"uses a token that is no vocabulary word: {token}")
                    elif region in scopes and token not in scopes[region]:
                        problem(where, f"uses {token}, which its region and the regions before it do not teach")
            if joined != text:
                problem(where, f"has a line whose words do not spell its text: {text}")
            if piece.get("kind") == "chat" and not line.get("speaker", "").startswith("~"):
                problem(where, f"has a chat line without a ~name speaker: {text}")
        questions = piece.get("questions", [])
        if not 3 <= len(questions) <= 4:
            problem(where, "needs three or four questions")
        for q in questions:
            if q.get("kind") != "choice" or not q.get("id") or not q.get("prompt") or not q.get("why"):
                problem(where, "has a question that is not a choice with an id, a prompt and a why")
            options = q.get("options", "").split(" / ")
            if len(options) < 2:
                problem(where, f"has a question with fewer than two options: {q.get('id')}")
            if q.get("answers") not in options:
                problem(where, f"has a question whose answer is not one of its options: {q.get('id')}")
    for r in regions or []:
        if counts[r.get("id")] < 2:
            problem("artifacts.json", f"region {r.get('id')} has fewer than two pieces")


def check_path(regions, groups, skills):
    """path.json: the learning path (examples/apps/hsk1_tutor/docs/Hsk1PathPlan.md section 2): regions in order, each with its groups and gate skills."""
    if not isinstance(regions, list):
        problem("path.json", "must be a JSON array")
        return
    group_ids = [g.get("id") for g in groups]
    position = {}
    seen_regions = set()
    for r in regions:
        where = f"path.json {r.get('id', '?')}"
        if not r.get("id") or not r.get("title") or not r.get("landscape"):
            problem(where, "needs an id, a title and a landscape")
        if r.get("landscape") and r.get("landscape") not in LANDSCAPES:
            problem(where, f"landscape {r.get('landscape')} has no art in web_path_art.prime")
        if r.get("id") in seen_regions:
            problem(where, "appears twice")
        seen_regions.add(r.get("id"))
        if not r.get("groups", "").split():
            problem(where, "has no groups")
        side = r.get("side")
        if side is not None:
            if not isinstance(side, dict) or not all(side.get(k) for k in ("after", "title", "icon", "link")):
                problem(where, "side quest needs after, title, icon and link")
            elif regions.index(r) != 0 or side["after"] != (r.get("groups", "").split() or [None])[0]:
                problem(where, "side quest must hang off the first group of the first region")
        for skill in r.get("gates", "").split():
            if skill not in skills:
                problem(where, f"gate skill {skill} does not exist")
        for gid in r.get("groups", "").split():
            if gid not in group_ids:
                problem(where, f"lists unknown group {gid}")
            elif gid in position:
                problem(where, f"group {gid} is in more than one region")
            else:
                position[gid] = len(position)
    for gid in group_ids:
        if gid not in position:
            problem("path.json", f"group {gid} is in no region")
    for g in groups:
        for req in g.get("requires", "").split():
            if g.get("id") in position and req in position and position[req] > position[g["id"]]:
                problem(f"path.json {g['id']}", f"comes before {req}, which it requires")


def check_confusables(groups, characters):
    """confusables.json: groups of two or more course characters, each with one line on telling them apart."""
    if not isinstance(groups, list):
        problem("confusables.json", "must be a JSON array")
        return
    seen = set()
    for i, entry in enumerate(groups):
        where = f"confusables.json {entry.get('kind')} {entry.get('chars', '#' + str(i + 1))}"
        if entry.get("kind") not in CONFUSABLE_KINDS:
            problem(where, "kind must be look or sound")
        members = entry.get("chars", "").split()
        if len(members) < 2 or len(set(members)) != len(members):
            problem(where, "needs two or more different characters")
        for ch in members:
            if ch not in characters:
                problem(where, f"{ch!r} is not a course character")
        if not entry.get("note"):
            problem(where, "has no note")
        key = (entry.get("kind"), tuple(members))
        if key in seen:
            problem(where, "appears twice")
        seen.add(key)


def check_sound_alikes(groups, vocabulary):
    """Every set of one-character course words with the same toned pinyin (他 她 它, 前 钱) sits in one sound group of
    confusables.json, so a learner who misses one is shown the others (TODO-6953)."""
    by_sound = {}
    for entry in vocabulary:
        hanzi, pinyin = entry.get("hanzi", ""), str(entry.get("pinyin", "")).strip().lower()
        if len(hanzi) == 1 and pinyin:
            by_sound.setdefault(pinyin, set()).add(hanzi)
    sound_groups = [set(g.get("chars", "").split()) for g in groups if isinstance(g, dict) and g.get("kind") == "sound"]
    for pinyin, chars in sorted(by_sound.items()):
        if len(chars) > 1 and not any(chars <= group for group in sound_groups):
            problem("confusables.json", f"no sound group holds all of {' '.join(sorted(chars))} ({pinyin})")


def han_runs(text):
    """The runs of Han characters in a piece of prose."""
    return re.findall("[㐀-鿿豈-﫿]+", text)


def check_usage_text(where, text, lexicon):
    """Every Chinese run in a note must be cut into words of the course (a word the learner has not met is not shown)."""
    for run in han_runs(text):
        if segment(run, lexicon) is None:
            problem(where, f"{run!r} is not made of course words")


def check_usage_sentence(where, text, words, vocab):
    """A wrong or right sentence: its `words` (spaces between words) spell the text and are all course words."""
    if not text or not words:
        problem(where, "needs the sentence and its words")
        return
    if words.replace(" ", "") != text:
        problem(where, f"the words {words!r} do not spell {text!r}")
    check_tokens(where, words, vocab)


def check_usage(usage, vocab):
    """usage.json (examples/apps/hsk1_tutor/docs/Hsk1WordPagePlan.md section 2): notes per word (mistakes, sound, register) and comparison notes
    naming words. Every word exists and every Chinese sentence or run uses only course words."""
    if not isinstance(usage, dict) or not isinstance(usage.get("notes"), list) or not isinstance(usage.get("compare"), list):
        problem("usage.json", 'must be an object with "compare" and "notes" arrays')
        return
    ids = unique("usage.json", [c.get("id", "") for c in usage["compare"]], "compare id")
    for c in usage["compare"]:
        where = f"usage.json compare {c.get('id')}"
        for field in ("id", "words", "title", "note"):
            if not c.get(field):
                problem(where, f"has no {field}")
        names = c.get("words", "").split()
        if len(names) < 2:
            problem(where, "must name two or more words")
        for name in names:
            if name not in vocab:
                problem(where, f"names {name!r}, which is not in vocabulary.json")
        for field in ("title", "note"):
            check_usage_text(f"{where} {field}", c.get(field, ""), vocab)
    unique("usage.json", [n.get("word", "") for n in usage["notes"]], "word")
    for n in usage["notes"]:
        where = f"usage.json {n.get('word')}"
        if n.get("word") not in vocab:
            problem(where, "is not in vocabulary.json")
        if not (n.get("mistakes") or n.get("sound") or n.get("register")):
            problem(where, "has no mistakes, sound or register note")
        for field in ("sound", "register"):
            check_usage_text(f"{where} {field}", n.get(field, ""), vocab)
        for i, m in enumerate(n.get("mistakes", [])):
            at = f"{where} mistake {i + 1}"
            check_usage_sentence(f"{at} (wrong)", m.get("wrong", ""), m.get("wrongWords", ""), vocab)
            check_usage_sentence(f"{at} (right)", m.get("right", ""), m.get("rightWords", ""), vocab)
            if m.get("wrong") == m.get("right"):
                problem(at, "the wrong and the right sentence are the same")
            if not m.get("why"):
                problem(at, "has no reason")
            check_usage_text(f"{at} reason", m.get("why", ""), vocab)
    return ids


def gap_row(label, have, need, note=""):
    print(f"  {label:<46}{have:>4} of {need:<4} {note}")


def gap_groups(d, words_of, pictures):
    """The per-group table: words, sentences per band, story, questions, pictures, review."""
    print("groups.json: words, sentences short/medium/long, story lines, questions, pictures drawn/needed, state")
    for g in d["groups"]:
        ws = words_of[g["id"]]
        bands = [0, 0, 0]
        for line in g.get("sentences", []):
            if line.get("kind") == "sentence" and line.get("band") in BANDS:
                bands[BANDS.index(line["band"])] += 1
        pic = [v for v in pictures if v["hanzi"] in ws]
        state = ("complete" if g.get("contentComplete") else "-") + ("/reviewed" if g.get("reviewedBy") else "")
        print(f"  {g['id']:<18}{len(ws):>3}w {bands[0]:>3}/{bands[1]:>3}/{bands[2]:>3} story {len(g.get('story', [])):>2} "
              f"q {len(g.get('questions', [])):>2} pics {sum(1 for v in pic if v.get('image'))}/{len(pic)} {state}")


def gap_usage(d, vocab):
    usage = d["usage"]
    noted = {n.get("word") for n in usage.get("notes", [])} | {w for c in usage.get("compare", []) for w in c.get("words", "").split()}
    classes = {}
    for v in vocab:
        for c in set(str(v.get("categories", "")).split()) & PITFALL_CATEGORIES:
            classes.setdefault(c, []).append(v["hanzi"])
        if v["hanzi"] in PITFALL_NAMED:
            classes.setdefault("named", []).append(v["hanzi"])
    print(f"usage.json: {len(noted)} words have a note or comparison (plan: 80 to 120); pitfall-class words with none:")
    for c, ws in sorted(classes.items()):
        print(f"  {c:<14}{sum(1 for w in ws if w not in noted):>3} of {len(ws):<3}")
    pit = {w for ws in classes.values() for w in ws}
    gap_row("pitfall-class words with a note", len(pit & noted), len(pit))


def gap_items(d):
    by = {}
    for _, item in d["items"]:
        by.setdefault(item.get("skill"), collections.Counter())[item.get("role")] += 1
    thin = [s for s, c in sorted(by.items()) if c["check"] < 2 or c["remediation"] < 1 or c["withheld"] < 2]
    print("items per skill as checks/remediation/withheld (the guide wants 2/1/2 at least):")
    print("  " + " ".join(f"{s}:{c['check']}/{c['remediation']}/{c['withheld']}" for s, c in sorted(by.items())))
    gap_row("skills with items", len(by), d["skill_count"], f"below the minimum: {' '.join(thin) or 'none'}")
    per = collections.Counter(item.get("lesson") for _, item in d["items"] if item.get("role") == "check")
    print("  checks per lesson: " + " ".join(f"{n}:{per[n]}" for n in range(1, len(d["lessons"]) + 1)))
    place = [item for _, item in d["items"] if item.get("role") == "placement"]
    gap_row("placement: skills probed", len({i["skill"] for i in place}), d["skill_count"], f"{len(place)} items")
    unlinked = [p["id"] for p in d["points"] if p.get("kind") == "grammar" and not grammar_point_linked(p, d)]
    total = sum(1 for p in d["points"] if p.get("kind") == "grammar")
    gap_row("grammar points taught and practised", total - len(unlinked), total,
            " ".join(unlinked))


def grammar_point_linked(point, d):
    """A grammar point is taught and practised (TODO-6946) when it has a skill, a lesson names it, a check item names it in
    `grammar` (so /coverage counts it) and a group line carries it in `patterns`."""
    ident = point["id"]
    if not point.get("skill") or not any(ident in l.get("grammar", "").split() for l in d["lessons"]):
        return False
    if not any(i.get("role") == "check" and ident in i.get("grammar", "").split() for _, i in d["items"]):
        return False
    return any(ident in line.get("patterns", "").split()
               for g in d["groups"] for line in g.get("sentences", []) + g.get("story", []))


def gap_script(d, t, pictures):
    ids = {n.get("id") for n in d["script_notes"]}
    merged = {c for n in d["script_notes"] if n.get("kind") == "merged" for c in n.get("chars", "").split()}
    look = [c.get("chars", "").replace(" ", "") for c in d["confusables"] if c.get("kind") == "look"]
    gap_row("traditional words (plan 139) / characters (89)", len(t.get("words", [])), 139, f"{len(t.get('characters', []))} chars")
    miss = [i for i in PLAN_PATTERN_IDS if i not in ids]
    gap_row("planned simplification patterns present", len(PLAN_PATTERN_IDS) - len(miss), len(PLAN_PATTERN_IDS), f"missing: {' '.join(miss) or 'none'}")
    miss = [c for c in PLAN_MERGED if c not in merged]
    gap_row("planned merged characters present", len(PLAN_MERGED) - len(miss), len(PLAN_MERGED), f"missing: {' '.join(miss) or 'none'}")
    found = [g for g in PLAN_LOOKALIKES if any(sum(ch in l for ch in g) >= 2 for l in look)]
    gap_row("planned look-alike groups present", len(found), len(PLAN_LOOKALIKES), f"missing: {' '.join(g for g in PLAN_LOOKALIKES if g not in found) or 'none'}")
    gap_row("sound-alike notes (他她它, 在再, 是事试)", len([c for c in d["confusables"] if c.get("kind") == "sound"]), 3)
    gap_row("Taiwan notes (course words that differ)", len(d["taiwan"]), len(t.get("words", [])), "only certain ones are wanted")
    gap_row("picture files in images/", len(list((COURSE / "images").glob("*.svg"))), len(pictures))


def print_gaps(d):
    """Measures what is filled against what the plans promise (examples/apps/hsk1_tutor/docs/Hsk1ContentGaps.md); one table per file family."""
    vocab, counts = d["vocabulary"], d["counts"]
    total = len(vocab)
    words_of = {g["id"]: [w for b in g.get("batches", "").split("|") for w in b.split()] for g in d["groups"]}
    pictures = [v for v in vocab if v.get("illustration") == "picture"]
    chars = d["characters"]
    lost = sum(1 for c in chars if c.get("kind") == "origin_lost")
    print("vocabulary.json and characters.json")
    gap_row("pictures drawn (of picture words)", sum(1 for v in pictures if v.get("image")), len(pictures))
    gap_row("words with categories", sum(1 for v in vocab if v.get("categories")), total)
    gap_row("words with a part of speech", sum(1 for v in vocab if v.get("pos")), total)
    paired = {pair.get("word") for g in d["groups"] for pair in g.get("contrasts", [])}
    gap_row("contrast words with a contrast pair", len(paired), total - len(pictures), "TODO-6556: groups 1 to 5 first")
    # TODO-6886: the particles are never targets (SentencePracticePlan section 6) and a word EXEMPT in every band never
    # stands alone, so the row counts the other words and names those it leaves out.
    by_design = [v["hanzi"] for v in vocab if v["hanzi"] in PARTICLES or set(EXEMPT.get(v["hanzi"], {})) == set(BANDS)]
    content = [v["hanzi"] for v in vocab if v["hanzi"] not in by_design]
    gap_row("content words that are the target of a sentence", sum(1 for w in content if w in counts), len(content),
            "left out by design: " + " ".join(by_design))
    used = {t for _, i in d["items"] for t in i.get("words", "").split()}
    used |= {t for g in d["groups"] for line in g.get("sentences", []) + g.get("story", []) for t in line.get("words", "").split()}
    gap_row("words in no item and in no group line", len([v for v in vocab if v["hanzi"] not in used]), total, "TODO-6408, TODO-6409")
    gap_row("characters with a told origin", len(chars) - lost, len(chars), f"{lost} say origin lost")
    gap_groups(d, words_of, pictures)
    groups = d["groups"]
    gap_row("groups contentComplete", sum(1 for g in groups if g.get("contentComplete")), len(groups))
    gap_row("words in groups with content", sum(len(words_of[g["id"]]) for g in groups if g.get("contentComplete")), total)
    gap_row("groups read by a native speaker", sum(1 for g in groups if g.get("reviewedBy")), len(groups), "TODO-6563")
    short = d["shortfalls"]
    gap_row("band shortfalls of complete groups (not exempt)", len([s for s in short if not s[3]]), len(short), "the rest are exempt")
    ruled = {w for rule in d["slots"] for w in str(rule.get("words", "")).split()}
    print("slots.json: words with no rule, by group")
    for g in groups:
        bare = [w for w in words_of[g["id"]] if w not in ruled]
        print(f"  {g['id']:<18}{len(bare):>3} of {len(words_of[g['id']]):<3}" + (" ".join(bare) if 0 < len(bare) < 8 else ""))
    gap_row("words with a slot rule", len(ruled & set(vocab_words(vocab))), total, f"{len(d['slots'])} rules, {len(d['approved'])} approved pairs")
    gap_usage(d, vocab)
    gap_items(d)
    cats = collections.Counter(c for t in d["templates"] for c in re.findall(r"\[([a-z]+)\]", t["frame"]))
    print(f"templates.json: {len(d['templates'])} templates; slots by category: " + " ".join(f"{c}:{cats[c]}" for c in sorted(cats)))
    gap_row("grading categories no template slot uses", len([c for c in CATEGORIES if not cats[c]]), len(CATEGORIES), " ".join(sorted(c for c in CATEGORIES if not cats[c])))
    gap_script(d, d["traditional"], pictures)


# ---- Mirror of the startup validator rules (TODO-6799): course_validate_leaks, _levels, _wording, _images, the pinyin
# option rule of _options and the item rules of _items. The messages follow the .prime ones; each function reads the same
# JSON key the app reads. The app stays the authority (examples/apps/hsk1_tutor/scripts/check_hsk1_startup.py).
# check_pinyin_options reads the syllable table out of course_syllables.prime (so the two cannot drift); the picture files
# themselves are checked by examples/apps/hsk1_tutor/scripts/check_hsk1_images.py, as in the app.

SYLLABLE_SOURCE = ROOT / "examples" / "apps" / "hsk1_tutor" / "course_syllables.prime"
GUIDE_WORDS = "妈 三 十 人 我 好 是 四 吗 的".split()
ITEM_MODALITIES = {"listening", "reading", "production", "speech"}
ITEM_FORMATS = {"audio-choice", "audio-typed", "choice", "typed", "order", "roleplay", "explain", "contour-card"}
COURSE_HAS_AUDIO = False  # course_has_audio() in course_validate_wording.prime
MAX_IMAGE_ALT_BYTES = 140
# The vowels of a pinyin letter with a mark (engine_text.prime pinyin_base / pinyin_tone): code point -> (letter, tone).
MARKED_VOWELS = {}
for _letter, _tones in (("a", "āáǎà"), ("e", "ēéěè"), ("i", "īíǐì"), ("o", "ōóǒò"), ("u", "ūúǔù"), ("v", "ǖǘǚǜ")):
    for _tone, _mark in enumerate(_tones, 1):
        MARKED_VOWELS[ord(_mark)] = (_letter, _tone)
MARKED_VOWELS[ord("ü")] = ("v", 0)
_syllable_table = []


def pieces(text, separator):
    """list_count / list_piece: the non-empty pieces of text split at separator."""
    return [piece for piece in str(text).split(separator) if piece]


def first_answer(item):
    found = pieces(item.get("answers", ""), "|")
    return found[0] if found else ""


def syllable_table():
    """The syllable table of course_syllables.prime as {letters: tones}."""
    if not _syllable_table:
        table = {}
        try:
            source = SYLLABLE_SOURCE.read_text(encoding="utf-8")
        except OSError as err:
            problem(str(SYLLABLE_SOURCE), f"cannot be read ({err}); the pinyin option rule has no syllable table")
            source = ""
        for entry in "".join(re.findall(r'table\.append\("([^"]*)"\)', source)).split():
            letters, _, tones = entry.partition(":")
            table[letters] = tones
        _syllable_table.append(table)
    return _syllable_table[0]


def emit_syllable(letters, tone):
    last = max((k for k, c in enumerate(letters) if c in "aeiouv"), default=-1)
    out = []
    for k, c in enumerate(letters):
        out.append(c)
        if k == last and tone > 0:
            out.append(str(tone))
    if last < 0 and tone > 0:
        out.append(str(tone))
    return "".join(out)


def syllable_cut(letters):
    tail = max((k for k, c in enumerate(letters) if c in "aeiouv"), default=-1) + 1
    rest = len(letters) - tail
    if rest >= 3 and letters[tail] == "n" and letters[tail + 1] == "g":
        return tail + 2
    if rest >= 2 and letters[tail] == "n" and letters[tail + 1] != "g":
        return tail + 1
    if rest >= 2 and letters[tail] == "r":
        return tail + 1
    return tail


def pinyin_canonical(text):
    """engine_text.prime pinyin_canonical: lower case, tone digit after the last vowel, u-umlaut as v, no spaces."""
    out, letters, tone = [], "", 0
    for n in range(len(text) + 1):
        cp = 32
        if n < len(text):
            cp = ord(text[n])
            if 65281 <= cp <= 65374:
                cp -= 65248
            if 65 <= cp <= 90:
                cp += 32
        base, marked = MARKED_VOWELS.get(cp, ("", -1))
        digit = 48 <= cp <= 57
        if 97 <= cp <= 122 or base:
            if marked > 0 and tone > 0:
                cut = syllable_cut(letters)
                out.append(emit_syllable(letters[:cut], tone))
                letters, tone = letters[cut:], 0
            if base:
                letters += base
                if marked > 0:
                    tone = marked
            else:
                letters += chr(cp)
        else:
            if digit and 49 <= cp <= 52:
                tone = cp - 48
            if digit or cp in (32, 9, 10, 13, 12, 160, 12288) or cp in PUNCT_CP or n == len(text):
                if letters:
                    out.append(emit_syllable(letters, tone))
                    letters, tone = "", 0
    return "".join(out)


def syllable_letters(text):
    return "".join(c for c in pinyin_canonical(text) if not "0" <= c <= "9")


def syllable_tone(text):
    for c in text:
        if MARKED_VOWELS.get(ord(c), ("", -1))[1] > 0:
            return MARKED_VOWELS[ord(c)][1]
        if "1" <= c <= "4":
            return int(c)
    return 0


def check_pinyin_options(where, prompt, options):
    """check_pinyin_options: a pronunciation option is a syllable of standard Mandarin with a tone it takes."""
    if "pinyin of" not in prompt and "spelling" not in prompt:
        return
    table = syllable_table()
    for option in options:
        for syllable in pieces(option, " "):
            if has_hanzi(option):
                continue
            letters = syllable_letters(syllable)
            tone = syllable_tone(syllable)
            if not letters or letters not in table:
                problem(where, "a pronunciation option is not a syllable of standard Mandarin")
            elif tone > 0 and str(tone) not in table[letters]:
                problem(where, "a pronunciation option is a syllable with a tone it does not take")


def question_stem(prompt):
    ascii_mark, wide_mark = prompt.rfind("?"), prompt.rfind("？")
    if ascii_mark >= 0 and ascii_mark + 1 > wide_mark:
        return prompt[:ascii_mark + 1]
    if wide_mark >= 0:
        return prompt[:wide_mark + 1]
    return prompt


def option_tokens(option):
    return option.split(" ") if " " in option else list(option)


def introduced_in(lessons, word):
    for lesson in lessons:
        if word in pieces(lesson.get("introduces", ""), " "):
            return lesson.get("number", 0)
    return 0


def check_leak_rules(where, item, vocab, lessons):
    """course_validate_leaks.prime: listening script, lesson example, centroid and pronunciation words of one item."""
    listening = item.get("modality") == "listening"
    script = str(item.get("script", ""))
    prompt = str(item.get("prompt", ""))
    if not listening and script:
        problem(where, "only a listening item has a script")
    elif listening and not script:
        problem(where, "a listening item has no script")
    elif listening:
        stem = question_stem(prompt)
        for piece in pieces(script, "; "):
            if len(piece) >= 2 and piece in stem:
                problem(where, "the prompt prints the script of a listening item")
    number = item.get("lesson", 0)
    if item.get("role") != "placement" and isinstance(number, int) and 1 <= number <= len(lessons):
        answer = first_answer(item)
        copyable = len(answer) >= 2 and (answer not in vocab if has_hanzi(answer) else any(ord(c) in TONE_MARKED for c in answer))
        if copyable and answer in str(lessons[number - 1].get("model", "")):
            problem(where, "the quick lesson before it contains its model answer")
    if item.get("scoring") == "choice":
        options = choice_options(prompt)
        answer = first_answer(item)
        at = options.index(answer) if answer in options else -1
        if len(options) >= 3 and at >= 0:
            mine, places = option_tokens(options[at]), []
            for n, other in enumerate(options):
                if n == at:
                    continue
                tokens = option_tokens(other)
                diff = [k for k in range(len(mine)) if mine[k] != tokens[k]] if len(tokens) == len(mine) else []
                if len(diff) != 1 or diff[0] in places:
                    break
                places.append(diff[0])
            else:
                problem(where, "the answer is the centroid of its options: each wrong option changes another detail")
    if "pinyin of" in prompt:
        for word in pieces(item.get("glossed", ""), " "):
            introduced = introduced_in(lessons, word)
            if word not in GUIDE_WORDS and (introduced < 1 or introduced > number):
                problem(where, f"asks for the pinyin of a word the learner has not met: {word}")


def check_level_four(skills, items):
    """course_validate_levels.prime: a modality a skill asks needs three checks that can support level 4."""
    for skill in sorted(skills):
        mine = [item for _, item in items if item.get("skill") == skill]
        for modality in ["reading", "production"] + (["listening"] if COURSE_HAS_AUDIO else []):
            asked = any(i.get("modality") == modality and i.get("role") not in ("placement", "remediation") for i in mine)
            support = sum(1 for i in mine if i.get("modality") == modality and i.get("role") == "check"
                          and i.get("scoring") not in ("choice", "pinyin") and i.get("difficulty", 0) >= 3)
            if asked and support < 3:
                problem(f"skill {skill}", f"has fewer than three checks that support level 4 for: {modality}")


def uses_verb(text, verb):
    parts = text.split(verb)
    return any(not parts[n].endswith("to ") for n in range(len(parts) - 1))


def asks_to_hear(text):
    return any(uses_verb(text, v) for v in ("hear", "Hear", "listen", "Listen")) or "by ear" in text


def check_lesson_wording(lessons):
    """course_validate_wording.prime: while the app has no audio, no lesson tells the learner to hear or listen."""
    if COURSE_HAS_AUDIO:
        return
    for lesson in lessons:
        if asks_to_hear(str(lesson.get("objective", ""))) or asks_to_hear(str(lesson.get("model", ""))):
            problem(f"lesson {lesson.get('id', lesson.get('number'))}",
                    "tells the learner to hear or listen but the app has no audio")


def image_name_valid(name):
    return (name.endswith(".svg") and 5 <= len(name.encode("utf-8")) <= 48
            and all(c in "abcdefghijklmnopqrstuvwxyz0123456789-_" for c in name[:-4]))


def check_pictures(vocabulary, groups):
    """course_validate_images.prime: the picture fields of an entry, and the pictures of a content-complete group."""
    seen = set()
    for entry in vocabulary:
        where = f"vocabulary {entry.get('hanzi', '')}"
        image, alt, mark = entry.get("image", ""), entry.get("imageAlt", ""), entry.get("illustration", "")
        if mark not in ("", "picture", "contrast"):
            problem(where, "illustration is not picture or contrast")
        if (image or alt) and mark != "picture":
            problem(where, "has an image or alt text but is not marked picture")
        if bool(image) != bool(alt):
            problem(where, "image and imageAlt go together")
        if image and not image_name_valid(image):
            problem(where, "image is not a file name of lower-case letters, digits, - and _ ending in .svg")
        if len(alt.encode("utf-8")) > MAX_IMAGE_ALT_BYTES:
            problem(where, "imageAlt is longer than 140 bytes")
        if image:
            if image in seen:
                problem(where, f"uses an image another entry uses: {image}")
            seen.add(image)
    by_word = {entry.get("hanzi"): entry for entry in vocabulary}
    for g in groups:
        if not g.get("contentComplete"):
            continue
        where = f"group {g.get('id', '?')}"
        for word in pieces(str(g.get("batches", "")).replace("|", " "), " "):
            entry = by_word.get(word)
            if entry is None:
                continue
            mark = entry.get("illustration", "")
            if not mark:
                problem(where, f"is complete but has a word marked neither picture nor contrast: {word}")
            if mark == "picture" and not entry.get("image"):
                problem(where, f"is complete but a picture word has no image: {word}")
            if mark == "picture" and not entry.get("imageAlt"):
                problem(where, f"is complete but a picture word has no alt text: {word}")


def check_picture_fillers(vocabulary, slots):
    """The fillers of the picture frame (frame I, TODO-6590; course_validate_images.prime): only an action lists them, each is
    a vocabulary word other than the word, and each fits the slot after the word by the slot rules, so a filler that matches
    the picture is never refused there. An action with a picture lists what its picture shows; an action with no picture
    lists pictured words only, because the frame then shows the filler's picture (TODO-6952)."""
    vocab = {v["hanzi"]: str(v.get("categories", "")).split() for v in vocabulary}
    pictured = {v["hanzi"] for v in vocabulary if v.get("image")}
    for entry in vocabulary:
        fillers = str(entry.get("imageFillers", ""))
        if not fillers:
            continue
        word = entry.get("hanzi", "")
        where = f"vocabulary {word}"
        if not entry.get("image"):
            for filler in fillers.split():
                if filler not in pictured:
                    problem(where, f"has no picture, so every imageFillers word needs one: {filler}")
        if "action" not in vocab.get(word, []) or not slot_rule_for(slots, word, "after"):
            problem(where, "has imageFillers but is not an action with a slot rule for the word after it")
        for filler in fillers.split():
            if filler not in vocab or filler == word:
                problem(where, f"imageFillers has {filler!r}, which is not another vocabulary word")
            elif slot_pair_state(slots, vocab, word, filler, False) != "yes":
                problem(where, f"imageFillers has {filler!r}, which the slot rules do not accept after {word}")
        if len(fillers.split()) != len(set(fillers.split())):
            problem(where, "imageFillers lists a word twice")


def check_item_rules(where, item, lessons, vocabulary, points):
    """course_validate_items.prime: tags, vocabulary, annotation and points of one item (those not checked elsewhere)."""
    if not item.get("id"):
        problem(where, "has no id")
    if item.get("modality") not in ITEM_MODALITIES:
        problem(where, "modality is not listening, reading, production or speech")
    if item.get("format") not in ITEM_FORMATS:
        problem(where, "format is not a known format")
    difficulty = item.get("difficulty")
    if not isinstance(difficulty, int) or not 1 <= difficulty <= 5:
        problem(where, "difficulty is outside 1 to 5")
    if not (item.get("prompt") and item.get("answers") and item.get("rationales")):
        problem(where, "prompt, answers and rationales are required")
    number = item.get("lesson", 0)
    placement = item.get("role") == "placement"
    if placement and number != 0:
        problem(where, "a placement item runs before every lesson")
    if not placement and not (isinstance(number, int) and 1 <= number <= len(lessons)):
        problem(where, "lesson does not exist")
    if not placement and item.get("probed"):
        problem(where, "only a placement item probes words")
    vocab = {v.get("hanzi") for v in vocabulary}
    glossed, probed = pieces(item.get("glossed", ""), " "), pieces(item.get("probed", ""), " ")
    for word in pieces(item.get("words", ""), " "):
        if word not in vocab:
            problem(where, f"uses a word the inventory lacks: {word}")
            continue
        introduced = introduced_in(lessons, word)
        if not (0 < introduced <= number) and not (word in glossed or (placement and word in probed)):
            problem(where, f"uses a word not introduced yet: {word}")
    tokens = str(item.get("words", ""))
    for text in (str(item.get("prompt", "")), first_answer(item), str(item.get("script", ""))):
        for ch in text:
            if 0x4000 <= ord(ch) <= 0x9FFF and ch not in tokens:
                problem(where, f"has a Hanzi no word token covers: {ch}")
    kinds = {p.get("id"): p.get("kind") for p in points}
    for field, kind, label in (("grammar", "grammar", "grammar point"), ("tasks", "task", "task")):
        for ident in pieces(item.get(field, ""), " "):
            if kinds.get(ident) != kind:
                problem(where, f"names an unknown {label}: {ident}")


def check_skill_items(skills, items):
    """check_skill_items: items per skill and role, and exactly five placement items."""
    for skill in sorted(skills):
        mine = [i for _, i in items if i.get("skill") == skill]
        checks = [i for i in mine if i.get("role") == "check"]
        if len(checks) < 2:
            problem(f"skill {skill}", "has fewer than two check items")
        if sum(1 for i in checks if i.get("modality") not in ("listening", "speech")) < 2:
            problem(f"skill {skill}", "has fewer than two check items that need no audio")
        if not any(i.get("role") == "remediation" for i in mine):
            problem(f"skill {skill}", "has no remediation item")
        if sum(1 for i in mine if i.get("role") == "withheld") < 2:
            problem(f"skill {skill}", "has fewer than two withheld items")
    if sum(1 for _, i in items if i.get("role") == "placement") != 5:
        problem("placement items", "there must be exactly five placement items")


# The integrative scenarios of the final assessment (course_validate_forms.prime scenario_forms). A retry takes the least
# exposed one (engine_assessment.prime assessment_scenario_form), which groups the steps by the id prefix.
SCENARIO_FORMS = ("SC1", "SC2", "SC3", "SC4")


def check_form_rules(items, skills):
    """course_validate_forms.prime: form tags, no withheld item that is also a check, forms A, B and C per skill and the
    four integrative scenarios SC1 to SC4, whose step ids start with the form."""
    for name, item in items:
        where = f"{name} {item.get('id', '?')}"
        withheld = item.get("role") == "withheld"
        form = item.get("form", "")
        if withheld and not form:
            problem(where, "a withheld item has no form")
        elif not withheld and form:
            problem(where, "only a withheld item has a form")
        elif withheld and form not in ("A", "B", "C") + SCENARIO_FORMS:
            problem(where, "form is not A, B, C, SC1, SC2, SC3 or SC4")
        elif withheld and form in SCENARIO_FORMS and not item.get("id", "").startswith(form + "-"):
            problem(where, f"a step of scenario {form} must have an id that starts with {form}-")
        if withheld:
            for _, other in items:
                if (other.get("role") == "check" and other.get("skill") == item.get("skill")
                        and other.get("prompt") == item.get("prompt") and other.get("answers") == item.get("answers")
                        and other.get("script", "") == item.get("script", "")):
                    problem(where, f"is also a check item, repeating the prompt, answers and script of {other.get('id')}")
    withheld_items = [i for _, i in items if i.get("role") == "withheld"]
    for skill in sorted(skills):
        for form in ("A", "B", "C"):
            found = sum(1 for i in withheld_items if i.get("skill") == skill and i.get("form", "") == form)
            if found == 0:
                problem(f"skill {skill}", f"has no withheld item in form {form}")
    for form in SCENARIO_FORMS:
        steps = [i for i in withheld_items if i.get("form", "") == form]
        if len(steps) != 3:
            problem(f"form {form}", "a scenario has three steps: a message, a question about the place and a reply")
            continue
        if [s.get("skill") for s in steps] != ["C3", "L2", "Q3"]:
            problem(f"form {form}", "the steps of a scenario are skills C3, L2 and Q3 in order")
            continue
        if steps[2].get("scoring") != "rubric":
            problem(f"form {form}", "the reply of a scenario is not scored by rubric")
        if not all("点" in a and "在" in a for a in pieces(steps[2].get("answers", ""), "|")):
            problem(f"form {form}", "every answer to the reply of a scenario must name a time (点) and a place (在)")


# Multi-turn roleplays (roleplays.json, TODO-6950): mirrored by course_validate_roleplays.prime, and the free-answer judge of
# engine_roleplay.prime (roleplay_cut, roleplay_reply_for) is mirrored by roleplay_cut and roleplay_route below.
ROLEPLAY_TURNS = (3, 5)
ROLEPLAY_KEY = re.compile(r"^[a-z]*$")
ROLEPLAY_PUNCT = set("。，、？！,.?!")


def roleplay_names(scenario):
    """The `~name:pinyin` tokens of a scenario's lines and model answers, by the name in characters."""
    names = {}
    lines = list(scenario.get("ending", []))
    for turn in scenario.get("turns", []):
        lines += turn.get("lines", []) + turn.get("replies", [])
    for line in lines:
        for token in str(line.get("words", "")).split() + [str(line.get("speaker", ""))]:
            if token.startswith("~") and ":" in token:
                names[token[1:].split(":")[0]] = token
    return names


def roleplay_flat(text):
    return "".join(c for c in text if not c.isspace() and c not in ROLEPLAY_PUNCT)


def roleplay_cut(text, vocab, names):
    """Greedy longest match of a flat clause: a name of the scenario first, else the longest vocabulary word (mirrors
    roleplay_cut in engine_roleplay.prime); None when some part starts no word."""
    tokens, at = [], 0
    while at < len(text):
        name = next((n for n in names if text.startswith(n, at)), None)
        if name:
            tokens.append(names[name])
            at += len(name)
            continue
        best = max((w for w in vocab if text.startswith(w, at)), key=len, default=None)
        if best is None:
            return None
        tokens.append(best)
        at += len(best)
    return tokens


def roleplay_clauses(text):
    clauses, current = [], ""
    for c in text:
        if c in ROLEPLAY_PUNCT:
            if current.strip():
                clauses.append(current)
            current = ""
        else:
            current += c
    if current.strip():
        clauses.append(current)
    return clauses


def roleplay_matches(reply, tokens):
    """Whether the words `tokens` meet the reply's `needs` (every group, a group being words separated by /) and have none
    of its `avoid` words (engine_roleplay.prime roleplay_meets)."""
    for group in str(reply.get("needs", "")).split():
        if not any(word in tokens for word in group.split("/")):
            return False
    return not any(word in tokens for word in str(reply.get("avoid", "")).split())


def roleplay_applies(entry, key):
    return not entry.get("after") or entry.get("after") == key


def check_roleplays(roleplays, points, vocabulary, slots):
    """roleplays.json: 3 to 5 turns linked to a communicative task, every line and model answer in course words, every
    accepted answer cut into course words (names of the scenario aside), met by the needs of its own reply and not refused by
    a slot rule, and a line and a reply for every way into a turn. Every communicative task has a conversation (TODO-6951)."""
    if not isinstance(roleplays, list):
        problem("roleplays.json", "must be a JSON array")
        return
    vocab = {v["hanzi"]: str(v.get("categories", "")).split() for v in vocabulary}
    tasks = {p.get("id") for p in points if p.get("kind") == "task"}
    unique("roleplays.json", [r.get("id") for r in roleplays], "roleplay id")
    talked = {r.get("task") for r in roleplays}
    for task in sorted(tasks - talked):
        problem("roleplays.json", f"the communicative task {task} has no conversation")
    for scenario in roleplays:
        sid = scenario.get("id", "?")
        where = f"roleplays.json {sid}"
        for field in ("id", "task", "title", "setting"):
            if not scenario.get(field):
                problem(where, f"has no {field}")
        if scenario.get("task") not in tasks:
            problem(where, f"task {scenario.get('task')!r} is not a task of points.json")
        turns = scenario.get("turns", [])
        if not ROLEPLAY_TURNS[0] <= len(turns) <= ROLEPLAY_TURNS[1]:
            problem(where, f"has {len(turns)} turns (it needs {ROLEPLAY_TURNS[0]} to {ROLEPLAY_TURNS[1]})")
        names = roleplay_names(scenario)
        keys_before = [""]
        for t, turn in enumerate(turns + [None]):
            here = f"{where} turn {t + 1}" if turn is not None else f"{where} ending"
            lines = turn.get("lines", []) if turn is not None else scenario.get("ending", [])
            for line in lines:
                check_tokens(here, line.get("words", ""), vocab)
                if spelled(line.get("words", "").split()) != line.get("text"):
                    problem(here, f"the words of {line.get('text')!r} do not spell it")
                if not line.get("meaning"):
                    problem(here, f"{line.get('text')!r} has no meaning")
                speaker = str(line.get("speaker", ""))
                if not (speaker in vocab or (speaker.startswith("~") and ":" in speaker)):
                    problem(here, f"speaker {speaker!r} is neither a vocabulary word nor ~name:pinyin")
                if line.get("after") and line.get("after") not in keys_before:
                    problem(here, f"line {line.get('text')!r} follows the unknown answer key {line.get('after')!r}")
            if turn is None:
                break
            for key in keys_before:
                if not any(roleplay_applies(line, key) for line in lines):
                    problem(here, f"has no line after the answer key {key!r}")
                if not any(roleplay_applies(reply, key) for reply in turn.get("replies", [])):
                    problem(here, f"has no reply after the answer key {key!r}")
            for field in ("prompt", "hint"):
                if not turn.get(field):
                    problem(here, f"has no {field}")
            replies = turn.get("replies", [])
            unique(here, [r.get("key") for r in replies if r.get("key")], "answer key")
            for reply in replies:
                key = reply.get("key", "")
                if not ROLEPLAY_KEY.match(key):
                    problem(here, f"answer key {key!r} is not lower-case letters")
                if reply.get("after") and reply.get("after") not in keys_before:
                    problem(here, f"a reply follows the unknown answer key {reply.get('after')!r}")
                answers = [a for a in str(reply.get("answers", "")).split("|")]
                if not answers or not all(a.strip() for a in answers):
                    problem(here, "has a reply with an empty answer")
                    continue
                check_tokens(here, reply.get("words", ""), vocab)
                if spelled(reply.get("words", "").split()) != answers[0]:
                    problem(here, f"the words of the model answer {answers[0]!r} do not spell it")
                if not reply.get("meaning"):
                    problem(here, f"the model answer {answers[0]!r} has no meaning")
                if not str(reply.get("needs", "")).strip():
                    problem(here, f"the reply {answers[0]!r} has no needs")
                for word in str(reply.get("needs", "")).replace("/", " ").split() + str(reply.get("avoid", "")).split():
                    if word not in vocab and word not in names.values():
                        problem(here, f"needs or avoid word {word!r} is not a vocabulary word or a name of the scenario")
                for answer in answers:
                    tokens = roleplay_cut(roleplay_flat(answer), vocab, names)
                    if tokens is None:
                        problem(here, f"accepted answer {answer!r} is not made of course words")
                        continue
                    for prior in keys_before:
                        if not roleplay_applies(reply, prior):
                            continue
                        routed = next((r for r in replies if roleplay_applies(r, prior) and roleplay_matches(r, tokens)), None)
                        if routed is not reply:
                            problem(here, f"accepted answer {answer!r} does not meet the needs of its own reply first")
                    for clause in roleplay_clauses(answer):
                        clause_tokens = roleplay_cut(roleplay_flat(clause), vocab, names) or []
                        verdict = fill_state(slots, vocab, clause_tokens, [True] * len(clause_tokens))
                        if verdict not in ("right", "unsure"):
                            problem(here, f"accepted answer {answer!r} is refused by the slot grader: {verdict}")
            keys_before = sorted({r.get("key", "") for r in replies})


def vocab_words(vocab):
    return [v["hanzi"] for v in vocab]


def main(report=False, gaps=False):
    course = load("course.json")
    vocabulary = load("vocabulary.json") or []
    characters = load("characters.json") or []
    lessons = load("lessons.json") or []
    groups_doc = load("groups.json") or {}
    points = load("points.json") or []
    slots = load("slots.json")
    approved = load("approved_pairs.json")
    templates = load("templates.json")
    traditional = load("traditional.json")
    script_notes = load("script_notes.json")
    confusables = load("confusables.json")
    path = load("path.json")
    taiwan = load("taiwan.json")
    usage = load("usage.json")
    roleplays = load("roleplays.json")
    load("strokes.json")
    strokes_text = (COURSE / "strokes.json").read_text(encoding="utf-8") if (COURSE / "strokes.json").exists() else ""

    vocab = unique("vocabulary.json", [v.get("hanzi", "") for v in vocabulary], "hanzi")
    categories = {v.get("hanzi"): set(str(v.get("categories", "")).split()) for v in vocabulary}
    illustration = {v.get("hanzi"): v.get("illustration") for v in vocabulary}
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
        parts = str(v.get("pos", "")).split()
        if len(parts) > 2:
            problem(where, "pos names more than two parts of speech")
        for part in parts:
            if part not in PART_OF_SPEECH:
                problem(where, f"unknown part of speech {part!r}")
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


    for name, item in items:
        where = f"{name} {item.get('id', '?')}"
        check_item_rules(where, item, lessons, vocabulary, points)
        check_leak_rules(where, item, vocab, lessons)
    check_skill_items(sorted(skills), items)
    check_form_rules(items, skills)
    check_level_four(skills, items)
    check_lesson_wording(lessons)

    for name, item in items:
        check_choice_item(f"{name} {item.get('id', '?')}", item, vocab)
    check_answer_positions(items, sorted(skills))

    groups = groups_doc.get("groups", [])
    group_ids = unique("groups.json", [g.get("id") for g in groups], "group")
    scopes = group_scopes(groups)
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
        check_group_borrows(where, g, groups, scopes, vocab)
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
            check_tags(f"{where} {line.get('text', '?')}", line, line.get("words", "").split(), vocab, patterns, LINE_TAGS, counts,
                       categories)
            check_group_word_scope(f"{where} {line.get('text', '?')}", line.get("words", ""), g, groups, scopes, vocab, True)
            if not line.get("text") or not line.get("meaning"):
                problem(where, "has a line without text or meaning")
        check_story_size(where, g)
        for line in g.get("story", []):
            check_story_speaker(where, g, line, groups, scopes, vocab)
        for q in g.get("questions", []):
            check_group_question(where, g, q, groups, scopes, vocab)
        check_group_contrasts(g, groups, scopes, vocab, illustration)

    course_chars = {c.get("hanzi") for c in characters}
    forms = check_traditional(traditional, vocab, course_chars) if traditional is not None else {}
    check_script_notes(script_notes if script_notes is not None else [], forms, course_chars)
    check_confusables(confusables if confusables is not None else [], course_chars)
    check_sound_alikes(confusables if confusables is not None else [], vocabulary)
    check_path(path if path is not None else [], groups, skills)
    check_pictures(vocabulary, groups)
    check_taiwan(taiwan if taiwan is not None else [], vocab)
    if usage is not None:
        check_usage(usage, vocab)
    if roleplays is not None:
        check_roleplays(roleplays, points, vocabulary, slots if slots is not None else [])

    linked = dict(lessons=lessons, items=items, groups=groups)
    for point in points:
        if point.get("kind") == "grammar" and not grammar_point_linked(point, linked):
            problem(f"points.json {point.get('id')}", "is not taught and practised: it needs a skill, a lesson that names it, "
                    "a check item that names it and a group line tagged with it (TODO-6947)")
    shortfalls = check_band_coverage(groups, counts)
    check_slots(slots if slots is not None else [], approved if approved is not None else [], vocabulary, groups, items)
    check_slot_cases(slots if slots is not None else [], vocabulary)
    check_picture_fillers(vocabulary, slots if slots is not None else [])
    check_templates(templates if templates is not None else [], slots if slots is not None else [], vocabulary, patterns)

    check_artifacts(load("artifacts.json"), vocab, path if isinstance(path, list) else [], groups_doc.get("groups", []))
    # The syllable chart of the pinyin guide is generated from vocabulary.json (TODO-6955).
    chart = subprocess.run([sys.executable, str(pathlib.Path(__file__).resolve().parent / "gen_hsk1_pinyin_chart.py"), "--check"],
                           capture_output=True, text=True)
    if chart.returncode != 0:
        problem("web_pinyin_chart_data.prime", chart.stderr.strip() or "the syllable chart is out of date")
    for line in problems:
        print(line)
    if report:
        print_shortfalls(shortfalls)
        print_sentence_report(counts, vocabulary)
        for template_id, words, english in TEMPLATE_SAMPLES:
            print(f"  {template_id:<16}{words:<14}{english}")
    print(f"{len(items)} items, {len(vocabulary)} words, {len(groups)} groups checked, {len(problems)} problems")
    if gaps:
        print_gaps(dict(vocabulary=vocabulary, characters=characters, groups=groups, counts=counts, shortfalls=shortfalls,
                        slots=slots or [], approved=approved or [], usage=usage or {}, items=items, skill_count=len(skills),
                        lessons=lessons, points=points, templates=templates or [], traditional=traditional or {},
                        script_notes=script_notes or [], confusables=confusables or [], taiwan=taiwan or []))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main("--sentences" in sys.argv[1:], "--gaps" in sys.argv[1:]))
