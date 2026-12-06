# StepByStep: more sections on the word page

Status: plan (owner's direction, 2026-12-04). Leaves TODO-6674 to TODO-6680; the traditional data is TODO-6673 (done).

The word page (`/word/<hanzi>`, `web_word.prime`) has a header with meaning and pinyin, "How it is built and written"
(character cards: origin, parts, strokes) and "Examples". This plan adds sections that teach how to use a word and how it
looks elsewhere, without making the page long for a beginner.

## 1. Layout

Shown by default, in this order:

1. Header: the word, pinyin, meaning, picture.
2. **How to use it**: only for a word with a real pitfall (section 2).
3. **Goes with**: generated (section 4).
4. Examples.
5. How it is built and written.

Folded into one **Advanced** `<details>` section, closed by default (the browser remembers nothing; a later leaf may keep
it open per learner):

- Traditional form (section 3).
- Taiwan differences (section 3).
- Easy to confuse, and the same component in other words (section 5).

A section with nothing to say for a word is left out, and so is an empty Advanced section. Works without the script.

## 2. How to use it (written, reviewed)

`course/usage.json`, one record per word that has a pitfall (expected 80 to 120 of the 309 words), each with any of:

- `mistakes`: pairs of a wrong and a right sentence, written "Learners often say ✗ …; say ✓ …", with a one-line reason in
  plain words and no grammar terms (我是高兴 ✗ → 我很高兴; 三个学生们 ✗; 你是谁吗 ✗; 也 before the verb; 再见 is a
  goodbye, not "see again").
- `compare`: ids of shared comparison notes in the same file, linked from every word they name (二/两, 不/没, 想/要,
  认识/知道, 会/能/可以, 看/看见, 再/又).
- `sound`: tone changes the word goes through (不 bú before a fourth tone; 一 yí / yì), shown on the word's own examples.
- `register`: politeness and culture (您; 喂 on the phone; 你好吗 sounds textbook-like; answers to 谢谢).

Every sentence in it uses words of the course and is checked like the course sentences. The notes are on the
native-review list with the sentences (TODO-6612).

## 3. Traditional form and Taiwan (Advanced)

`course/traditional.json` (TODO-6673, from OpenCC, Apache 2.0) holds Taiwan's standard traditional form of every word
and character that differs (139 words, 89 characters), a Taiwan word where OpenCC knows one (出租车 → 計程車), and per
character the other traditional characters it maps to.

- The word in traditional characters, each character next to its simplified form, both with stroke counts (the traditional
  counts are the `strokes` list of `traditional.json`, from Make Me a Hanzi's `graphics.txt` by
  `examples/apps/hsk1_tutor/scripts/add_hsk1_traditional_strokes.py`; TODO-6685).
- **Simplification patterns**, one shared note each, linked from every character that shows it: 言→讠 (谢 话 认 识 说
  请), 金→钅 (钱), 食→饣 (饭), 貝→贝 (贵), 門→门 (们 问 开), 車→车, 見→见.
- **Merged characters**, curated by hand from the `others` list, only where it matters to a reader: 后 (後/后), 发
  (發/髮), 面 (麵/面), 系 (係/繫/系), 只 (隻/只), 几 (幾/几), 里 (裡/里), 钟 (鐘 clock / 鍾 name), 干 (乾/幹). The
  `others` list also holds rare variants (傢, 盃, 菓, 翫): those are left out.
- Where traditional characters are used: Taiwan, Hong Kong, Macau, older books, many restaurant signs.
- **Taiwan differences**, curated in `course/taiwan.json` (TODO-6678), shown as the "In Taiwan" part of the Advanced
  section: other words (出租车/計程車, 星期/禮拜, 汉语/華語, 这儿/這裡 and the other words that drop 儿), other readings (和
  hàn, 星期 xīngqí), and false friends. Only for course words and only what is certain; 自行车, 垃圾 and 土豆 are not
  course words, and no course word has a certain false friend yet. The file is on the native-review list (TODO-6612).

## 4. Goes with (generated)

From the slot rules and attested pairs (`slots.json`, TODO-6583): the words that commonly go before and after the word
(喝 → 茶 水 牛奶), a noun's measure word (书 → 本), and the course words that contain the character (好 → 你好 好吃
好看). Only course words the learner can tap through to.

## 5. Easy to confuse (Advanced)

A curated list: look-alikes (人/入/八, 大/太/犬, 天/夫, 土/士, 日/曰, 买/卖, 己/已) and sound-alikes (他/她/它, 在/再,
是/事/试), each with one line on how to tell them apart; and the course characters that share a component with this one.

## 6. Feedback links

A wrong answer whose mistake matches a `mistakes` entry (the learner's answer equals the wrong sentence, or a slot pair the
grader refused is named in a note) shows "Why? See how to use …" linking to the word page's section.

## Leaves

| Leaf | Section |
| --- | --- |
| TODO-6673 | Traditional data from OpenCC (done) |
| TODO-6674 | Layout: section order and the Advanced section |
| TODO-6675 | How to use it: usage.json, its check, the section |
| TODO-6676 | Goes with: generated from slot rules, measure words, words with the character |
| TODO-6677 | Traditional form, simplification patterns, merged characters |
| TODO-6678 | Taiwan differences |
| TODO-6679 | Easy to confuse and same component |
| TODO-6680 | Feedback links to usage notes |
