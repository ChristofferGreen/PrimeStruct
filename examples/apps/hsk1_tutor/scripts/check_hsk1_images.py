#!/usr/bin/env python3
"""Checks and contact sheet of the StepByStep word pictures (examples/apps/hsk1_tutor/docs/Hsk1WordGroupsPlan.md section 3, TODO-6469).

    python3 examples/apps/hsk1_tutor/scripts/check_hsk1_images.py            check the pictures and that the contact sheet is current
    python3 examples/apps/hsk1_tutor/scripts/check_hsk1_images.py --write    rewrite examples/apps/hsk1_tutor/course/images/contact_sheet.html

The course validator (course_validate_images.prime, run when the server loads the course) validates the picture fields.
The VM cannot open a file by a computed name, so this script checks the files: each picture named by an entry exists, is
under 3 KB, is a square 0 0 120 120 SVG with no text, script, raster image or external reference, and every file in the
folder is named by some entry. The contact sheet is generated from the vocabulary and groups, so it cannot go stale
unnoticed.
"""
import html
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
APP = ROOT / "examples" / "apps" / "hsk1_tutor" / "course"
IMAGES = APP / "images"
SHEET = IMAGES / "contact_sheet.html"
MAX_BYTES = 3072
FORBIDDEN_TAGS = {"text", "tspan", "textpath", "image", "script", "foreignobject", "a", "iframe", "style", "link", "audio", "video"}
NAME = re.compile(r"^[a-z0-9_-]+\.svg$")


def load():
    vocab = json.loads((APP / "vocabulary.json").read_text(encoding="utf-8"))
    groups = json.loads((APP / "groups.json").read_text(encoding="utf-8"))["groups"]
    return vocab, groups


def check_svg(path):
    problems = []
    data = path.read_bytes()
    if len(data) >= MAX_BYTES:
        problems.append(f"{path.name}: {len(data)} bytes, the budget is under {MAX_BYTES}")
    text = data.decode("utf-8")
    if "<!DOCTYPE" in text.upper() or "<!ENTITY" in text.upper():
        problems.append(f"{path.name}: has a DOCTYPE or entity")
    try:
        root = ET.fromstring(data)
    except ET.ParseError as error:
        return problems + [f"{path.name}: not well-formed XML: {error}"]
    if root.tag != "{http://www.w3.org/2000/svg}svg":
        problems.append(f"{path.name}: the root element is not an svg in the SVG namespace")
    if root.get("viewBox") != "0 0 120 120":
        problems.append(f"{path.name}: viewBox must be 0 0 120 120")
    for element in root.iter():
        tag = element.tag.split("}")[-1].lower()
        if tag in FORBIDDEN_TAGS:
            problems.append(f"{path.name}: <{tag}> is not allowed (no text, script, raster or external content)")
        for name, value in element.attrib.items():
            local = name.split("}")[-1].lower()
            if local.startswith("on") or local == "href":
                problems.append(f"{path.name}: attribute {local} is not allowed")
            if "url(" in value and not re.fullmatch(r"url\(#[\w-]+\)", value.strip()):
                problems.append(f"{path.name}: only url(#id) references are allowed")
            if re.search(r"(https?:|data:|javascript:)", value, re.I):
                problems.append(f"{path.name}: attribute {local} has an external or inline reference")
    if "width" in root.attrib or "height" in root.attrib:
        problems.append(f"{path.name}: the svg element must size itself from the viewBox, not width/height")
    return problems


def sheet_text(vocab, groups):
    by_hanzi = {entry["hanzi"]: entry for entry in vocab}
    cells = []
    drawn = 0
    for group in groups:
        words = group["batches"].replace("|", " ").split()
        pictured = [by_hanzi[w] for w in words if by_hanzi[w].get("image")]
        contrast = [w for w in words if by_hanzi[w].get("illustration") == "contrast"]
        waiting = [w for w in words if by_hanzi[w].get("illustration") == "picture" and not by_hanzi[w].get("image")]
        if not pictured:
            continue
        drawn += len(pictured)
        cells.append(f'<h2>{html.escape(group["title"])} <small>({html.escape(group["id"])})</small></h2>')
        cells.append('<ul class="grid">')
        for entry in pictured:
            cells.append(
                '<li><img src="%s" width="120" height="120" alt="%s">'
                '<p class="w" lang="zh-Hans">%s</p><p class="p">%s &middot; %s</p><p class="a">%s</p></li>'
                % (html.escape(entry["image"]), html.escape(entry["imageAlt"]), html.escape(entry["hanzi"]),
                   html.escape(entry["pinyin"]), html.escape(entry["gloss"]), html.escape(entry["imageAlt"])))
        cells.append("</ul>")
        notes = []
        if contrast:
            notes.append("contrast pair instead: " + " ".join(contrast))
        if waiting:
            notes.append("picture still to draw: " + " ".join(waiting))
        if notes:
            cells.append('<p class="n" lang="zh-Hans">%s</p>' % html.escape("; ".join(notes)))
    body = "\n".join(cells)
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>StepByStep word pictures: contact sheet</title>
<style>
body{{margin:0;font:14px/1.4 system-ui,sans-serif}}
.halves{{display:grid;grid-template-columns:1fr 1fr}}
@media (max-width:900px){{.halves{{grid-template-columns:1fr}}}}
.half{{padding:16px 20px}}
.light{{background:#F1EFEA;color:#16181D}}
.dark{{background:#121418;color:#ECEAE4}}
h1{{margin:0 0 4px;font-size:18px}}
h2{{margin:20px 0 8px;font-size:15px}}
h2 small{{font-weight:400;opacity:.7}}
ul.grid{{list-style:none;margin:0;padding:0;display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:16px}}
ul.grid li{{margin:0}}
ul.grid img{{display:block;width:120px;height:120px}}
.w{{margin:6px 0 0;font-size:24px;font-weight:600}}
.p{{margin:0;opacity:.85}}
.a{{margin:2px 0 0;font-size:12px;opacity:.75}}
.n{{margin:10px 0 0;font-size:12px;opacity:.75}}
</style>
</head>
<body>
<!-- Generated by examples/apps/hsk1_tutor/scripts/check_hsk1_images.py --write from course/vocabulary.json and course/groups.json. Do not edit. -->
<div class="halves">
<section class="half light"><h1>Light ({drawn} pictures)</h1>
{body}
</section>
<section class="half dark"><h1>Dark ({drawn} pictures)</h1>
{body}
</section>
</div>
</body>
</html>
"""


def main():
    vocab, groups = load()
    problems = []
    named = set()
    for entry in vocab:
        illustration = entry.get("illustration", "")
        if illustration not in ("picture", "contrast"):
            problems.append(f"{entry['hanzi']}: illustration must be picture or contrast")
        image = entry.get("image", "")
        if image:
            named.add(image)
            if not NAME.match(image):
                problems.append(f"{entry['hanzi']}: bad image name {image}")
            elif not (IMAGES / image).is_file():
                problems.append(f"{entry['hanzi']}: {image} is missing from course/images")
            else:
                problems += check_svg(IMAGES / image)
    for path in sorted(IMAGES.glob("*.svg")):
        if path.name not in named:
            problems.append(f"{path.name}: no vocabulary entry names this picture")
    expected = sheet_text(vocab, groups)
    if "--write" in sys.argv:
        SHEET.write_text(expected, encoding="utf-8")
        print(f"wrote {SHEET.relative_to(ROOT)}")
    elif not SHEET.is_file() or SHEET.read_text(encoding="utf-8") != expected:
        problems.append("course/images/contact_sheet.html is missing or stale; run examples/apps/hsk1_tutor/scripts/check_hsk1_images.py --write")
    for problem in problems:
        print(problem)
    print(f"{len(named)} pictures checked, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
