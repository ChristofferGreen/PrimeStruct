# Sources and licences of the character data

`../characters.json` and `../strokes.json` are **modified, derived subsets** of data from the Make Me a Hanzi project
(https://github.com/skishore/makemeahanzi). They hold only the 250 characters used by `../vocabulary.json`.

- `../characters.json` is derived from `dictionary.txt`, which Make Me a Hanzi derived from Unihan
  (http://unicode.org/charts/unihan.html) and CJKlib (https://github.com/cburgmer/cjklib). It is under the GNU Lesser
  General Public License version 3 or later (`LGPL` in this folder, which also holds the Unicode/Unihan notice). Changes
  made here: kept only the characters above; mapped the etymology type (pictographic, ideographic, pictophonetic) to the
  kinds pictograph, idea_compound and meaning_sound; rewrote the hints in plain English for beginners; and replaced the
  etymology with "origin lost" where the source has none or it is not reliable for the simplified form.
- `../strokes.json` is derived from `graphics.txt` (stroke outlines and median lines), which Make Me a Hanzi derived from
  the fonts Arphic PL KaitiM GB and Arphic PL UKai (https://apps.ubuntu.com/cat/applications/fonts-arphic-ukai/). It is
  under the Arphic Public License (`APL-LICENSE` in this folder; the upstream text is also at
  http://ftp.gnu.org/non-gnu/chinese-fonts-truetype/LICENSE). Change made here: kept only the characters above.
- `MAKEMEAHANZI-COPYING` is the upstream statement of which licence covers which file.

The files were not otherwise altered. The app reads `characters.json` at start-up
and `strokes.json` only when a page shows a stroke animation.

## Traditional forms

`../traditional.json` is derived from the dictionaries of OpenCC, Open Chinese Convert
(https://github.com/BYVoid/OpenCC: `STCharacters.txt`, `STPhrases.txt`, `TWVariants.txt`, `TWPhrases.txt`), under the
Apache License 2.0 (`OPENCC-LICENSE` in this folder). Changes made here: kept only the words of `../vocabulary.json` and
the characters of `../characters.json` whose traditional form differs, converted to Taiwan's standard forms. The file is
written by `scripts/extract_hsk1_traditional.py`.

## Stroke counts of traditional characters

The `strokes` list of `../traditional.json` holds, for each traditional character the word page can show, the number of
strokes Make Me a Hanzi draws for it in `graphics.txt` (the same Arphic-derived file as `../strokes.json`, under the Arphic
Public License, `APL-LICENSE` in this folder; the file is not copied here, only the counts). The list is written by
`scripts/add_hsk1_traditional_strokes.py` after `scripts/extract_hsk1_traditional.py`.

`../taiwan.json` is hand-written (no external source) and is on the native-review list.
