#!/usr/bin/env python3
"""Builds and runs the compiled StepByStep checks (TODO-6995, TODO-6998).

    examples/apps/hsk1_tutor/scripts/check_hsk1_native.py --primec PRIMEC --build-dir DIR {build,course,engine}

`build` turns examples/apps/hsk1_tutor/course_check_native.prime and engine_check_native.prime into native programs in DIR
(`primec --emit=optcpp`, then `clang++ -O0`, as check_hsk1_startup.py does for the app). A stamp of the inputs (every
.prime file of the app and the stdlib, os_posix.cpp and the primec binary) skips the build when nothing changed.

`course` runs the app's own course rules (course_validate_*.prime, through course_check_native) on the shipped course,
which must pass, and on broken copies of it (an unknown word, a missing withheld item, a bad word in a reading piece, an
unknown grammar point). On each copy the native check and check_hsk1_course.py must both fail and both name the broken
rule: a rule that one of them drops or words differently fails the entry, so the Python mirror cannot drift from the
app unnoticed.

`engine` runs engine_check_native on the shipped course; it prints "FAIL <name>" for a wrong engine result.

A line goes to the descriptor in PRIMESTRUCT_BEAT_FD (docs/TestWatchdog.md) before each command and while it uses CPU
(hsk1_watched.py).
"""
import argparse
import json
import os
import pathlib
import shutil
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import hsk1_watched  # noqa: E402
from hsk1_watched import run  # noqa: E402

APP = pathlib.Path(__file__).resolve().parents[1]
ROOT = APP.parents[2]
COURSE = APP / "course"
PROGRAMS = ["course_check_native", "engine_check_native"]


def stamp(primec):
    paths = sorted(APP.glob("*.prime")) + sorted((ROOT / "stdlib").rglob("*.prime")) + [ROOT / "stdlib/std/os/os_posix.cpp"]
    return hsk1_watched.stamp(ROOT, paths, primec)


def build(primec, build_dir):
    build_dir.mkdir(parents=True, exist_ok=True)
    stamp_file = build_dir / "stamp"
    wanted = stamp(primec)
    if stamp_file.exists() and stamp_file.read_text() == wanted and all((build_dir / p).exists() for p in PROGRAMS):
        print("up to date:", ", ".join(PROGRAMS))
        return 0
    stamp_file.unlink(missing_ok=True)
    for program in PROGRAMS:
        cpp = build_dir / f"{program}.cpp"
        if run([primec, "--emit=optcpp", APP / f"{program}.prime", "-o", cpp]).returncode != 0:
            print(f"FAIL: primec cannot compile {program}.prime", file=sys.stderr)
            return 1
        binary = build_dir / program
        if run(["clang++", "-std=c++23", "-O0", "-pthread", cpp, ROOT / "stdlib/std/os/os_posix.cpp", "-o", binary]).returncode != 0:
            print(f"FAIL: clang++ cannot compile {program}.cpp", file=sys.stderr)
            return 1
        cpp.unlink()
    stamp_file.write_text(wanted)
    return 0


def native(build_dir, course):
    result = run([build_dir / "course_check_native", course], capture=True)
    return result.returncode, result.stdout + result.stderr


def python_check(course):
    env = dict(os.environ, COURSE_DIR=str(course))
    result = run([sys.executable, APP / "scripts/check_hsk1_course.py"], capture=True, env=env)
    return result.returncode, result.stdout + result.stderr


def load(course, name):
    return json.loads((course / name).read_text(encoding="utf-8"))


def save(course, name, value):
    (course / name).write_text(json.dumps(value, ensure_ascii=False, indent=1), encoding="utf-8")


def break_unknown_word(course):
    items = load(course, "items_sentence.json")
    items[0]["words"] = items[0]["words"] + " 鱿鱼"
    save(course, "items_sentence.json", items)
    return items[0]["id"], "uses a word the inventory lacks: 鱿鱼"


def break_withheld(course):
    """Drops the withheld items of the first skill (from every item file)."""
    skill = load(course, "course.json")["skills"][0]["id"]
    for name in ["items_sound.json", "items_sentence.json", "items_location.json", "items_reading.json"]:
        items = load(course, name)
        save(course, name, [i for i in items if not (i.get("skill") == skill and i.get("role") == "withheld")])
    return skill, "has fewer than two withheld items"


def break_artifact_word(course):
    doc = load(course, "artifacts.json")
    piece = doc["artifacts"][0]
    line = piece["lines"][0]
    line["words"] = line["words"] + " 鱿鱼"
    line["text"] = line["text"] + "鱿鱼"
    save(course, "artifacts.json", doc)
    return piece["id"], "uses a token that is no vocabulary word: 鱿鱼"


def break_grammar_point(course):
    items = load(course, "items_sentence.json")
    items[0]["grammar"] = (items[0].get("grammar", "") + " G-no-such-point").strip()
    save(course, "items_sentence.json", items)
    return items[0]["id"], "names an unknown grammar point: G-no-such-point"


def reports(text, entry, message):
    """Whether a line of `text` names `entry` and ends with `message` (the two tools name the file differently)."""
    return any(line.endswith(message) and f" {entry}:" in line for line in text.splitlines())


BREAKS = [break_unknown_word, break_withheld, break_artifact_word, break_grammar_point]


def check_course(build_dir):
    failures = 0
    code, text = native(build_dir, COURSE)
    if code != 0 or "course ok" not in text:
        print(f"FAIL: the shipped course breaks a rule of the app (exit {code}):\n{text}")
        failures += 1
    scratch = build_dir / "broken"
    for breaker in BREAKS:
        shutil.rmtree(scratch, ignore_errors=True)
        shutil.copytree(COURSE, scratch, ignore=shutil.ignore_patterns("images", "licenses"))
        entry, message = breaker(scratch)
        for tool, (code, text) in [("course_check_native", native(build_dir, scratch)), ("check_hsk1_course.py", python_check(scratch))]:
            if code == 0 or not reports(text, entry, message):
                print(f"FAIL: {breaker.__name__}: {tool} (exit {code}) does not report \"{message}\" for {entry}; "
                      f"it printed:\n{text.strip()}")
                failures += 1
    shutil.rmtree(scratch, ignore_errors=True)
    if failures == 0:
        print(f"PASS: the course passes the app's rules, and {len(BREAKS)} broken copies fail both checks with the same message")
    return 1 if failures else 0


def check_engine(build_dir):
    result = run([build_dir / "engine_check_native", COURSE], capture=True)
    print(result.stdout.rstrip())
    if result.returncode != 0:
        print(result.stderr.rstrip())
        print(f"FAIL: engine_check_native exited {result.returncode}")
        return 1
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--primec", default=str(ROOT / "build-release/primec"))
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("action", choices=["build", "course", "engine"])
    args = parser.parse_args()
    build_dir = pathlib.Path(args.build_dir).resolve()
    if args.action == "build":
        return build(args.primec, build_dir)
    if not all((build_dir / p).exists() for p in PROGRAMS):
        print(f"FAIL: run the build action first ({build_dir} has no programs)")
        return 1
    return check_course(build_dir) if args.action == "course" else check_engine(build_dir)


if __name__ == "__main__":
    sys.exit(main())
