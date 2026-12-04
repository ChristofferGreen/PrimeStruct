# HSK 1 Tutor: Word Groups Plan

How StepByStep teaches the HSK 1 vocabulary: words come in topic groups that build on each other, each word is
introduced on its own page (character, pinyin, meaning, illustration, how the character is built, example sentences),
and each group ends with a short story in characters only, where tapping a word for its translation counts against
that word. Owner's direction, 2026-12-03. Leaves: TODO-6466 to TODO-6469 and TODO-6500 to TODO-6503.

Today words are taught only inside skill lessons and graded items (docs/Hsk1TutorPlan.md); each word has a
recognition and a recall review track scheduled with FSRS-6 (TODO-6447, TODO-6461). This plan adds the teaching
side in front of those tracks; the tracks, the scheduler and the skills stay.

## 1. Word groups

- About 25 groups of 8 to 14 words covering the 309 vocabulary entries (course/vocabulary.json). Each group has an
  id, a title, a short goal ("talk about your family"), its words in teaching order, the groups it requires, and the
  grammar skills it requires (a location group needs the 在 skill L1).
- The order goes from the words everything else needs to topic words. Draft sequence (TODO-6467 settles it):
  1. me and you (我 你 他 她 们 是 不 吗)
  2. numbers 0 to 10
  3. this and that, having (这 那 有 没 的 个)
  4. family (爸爸 妈妈 儿子 女儿 家 ...)
  5. people and jobs (老师 学生 医生 朋友 人 ...)
  6. names and countries (叫 名字 中国 ...)
  7. numbers to 99, age, how many (几 多少 岁)
  8. days and dates (今天 明天 星期 号 月 年)
  9. clock time (点 分 现在 上午 下午)
  10. daily actions (吃 喝 看 听 说 读 写 做)
  11. food and drink (米饭 茶 水 苹果 菜)
  12. shopping and money (买 卖 钱 块 东西 贵)
  13. places in town (学校 医院 商店 饭馆 ...)
  14. where things are (在 上 下 里 前 后 边 ...)
  15. getting around (去 来 回 坐 开 车 飞机 出租车)
  16. home and things (桌子 椅子 杯子 电脑 电视 ...)
  17. school and study (学习 汉语 字 书 课 ...)
  18. likes and wants (喜欢 想 要 爱 会 能)
  19. weather (天气 冷 热 下雨 ...)
  20. describing (大 小 多 少 好 漂亮 高兴 ...)
  21. asking questions (什么 谁 哪 哪儿 怎么 怎么样)
  22. greetings and social phrases (你好 谢谢 不客气 对不起 没关系 再见 请)
  23. work and leisure
  24. health and the body
  25. the rest (particles and words that fit no topic: 了 呢 也 都 很 太 和 ...), placed where the
      grammar skills teach them
- A group is open when the groups and skills it requires are reached. Today and the Skill Map show the next group.
- Inside a group words are introduced in batches of 3 to 5; each batch ends with a short check (recognition, then
  recall) before the next batch. A word's FSRS tracks start at that check, not at the introduction page.
- The course check enforces the building order: every Chinese word in a group's example sentences, story and questions
  is a word of this group or of a group it requires (directly or indirectly). A sentence needs its words segmented
  (section 4), so the check reads words, not characters.

## 2. The introduction page (one per word)

Shown when a batch starts, and again from /words at any time:

- the word in large characters, pinyin with tone marks, the tone of each syllable coloured, the part of speech and the
  meaning in English;
- the illustration (section 3);
- for each character: how it is built (section 2a) and its stroke order, animated;
- one or two example sentences using only known words plus this one; tapping a sentence shows its pinyin and meaning;
- for words that are hard to picture (的, 了, 也, 很, 都, 吗) a contrast pair instead of an illustration:
  我是学生 / 我也是学生;
- a Next button; the page is not graded.

### 2a. How a character is built

Only from a checked source, never invented. Most characters are not pictures: they join a meaning part and a sound
part (妈 = 女 woman + 马 mǎ for the sound; 吗 = 口 + 马). The page says which kind the character is:

- pictograph (人 口 木 山 日 月): a one-line picture story is honest;
- meaning plus sound: name both parts and what each gives; point out the shared sound part across known characters
  (妈 吗 马);
- idea compound (休 = 人 beside 木, a person resting by a tree);
- simplified form whose origin is lost: say so instead of telling a story.

Candidate source: Make Me a Hanzi (decomposition, etymology type and hint, and stroke data for animation). Its
licence is checked before any of it is copied into the repository (TODO-6468); if it does not fit, the same fields
are filled from Unihan (radicals) plus a hand-checked line per character.

## 3. Illustrations

Generated illustrations, one per concrete word (about 120 to 150 of the 309: 猫, 苹果, 杯子, 喝, 坐, 下雨, 医院 ...).

- One style guide for all of them: a flat, calm illustration style, one subject, plain background, no text or letters
  in the picture (a picture with writing in it teaches the wrong characters), people of varied ages and backgrounds,
  the same colour palette as the app (light and dark backgrounds both readable), square, small file size.
- Each word's entry carries the prompt that produced its picture and the alt text, so a picture can be regenerated in
  the same style and the course check can verify that every concrete word has a picture, a prompt and alt text.
- Every picture is reviewed by eye before it is committed: it shows the word's meaning unambiguously (喝 is drinking,
  not a cup; 坐 is sitting, not a chair), has no text, and matches the style. A rejected picture is regenerated.
- Pictures are files under course/images/ (WebP), served by the app at /images/<id>.webp with a long cache lifetime
  and copied into the container by the deploy.
- The generator is the owner's choice (TODO-6469 records which one, its terms of use for this purpose, and the exact
  settings); the repository keeps prompts and outputs, so the set is reproducible and replaceable.

## 4. Stories

Each group ends with a story of 5 to 10 sentences written only in characters (no pinyin), using the group's words and
earlier ones; about 95 percent of the words in a story are words the learner already has on review, which is the
level at which reading works rather than decoding.

- Stories are stored segmented into words (朋友 is one tap target, not 朋 and 友), each word linked to its vocabulary
  entry; punctuation and names are marked as such.
- Tapping a word shows its pinyin and meaning in place, and records a lookup.
- Scoring a lookup: it counts against the word's recognition track only (reading Hanzi to meaning; recall is a different
  skill). If the word is already on review, the lookup is an Again for that track; if the learner met the word in this
  same group, it is a Hard. A word counts at most once per story, however often it is tapped.
- A word that is not tapped is not evidence that it is known (the learner may have skimmed). Positive evidence comes
  from 2 or 3 comprehension questions after the story (a choice in English or a typed answer), graded as usual.
- A story can be reread; lookups on a reread the same day do not count again.
- The reader is usable with the keyboard (each word focusable, Enter shows it) and at 390 px width.

## 5. Content quality

Every question in a group (batch checks, story questions) follows docs/Hsk1QuestionGuide.md.
The checks can prove the vocabulary limits, segmentation, pictures and alt texts, but not that a sentence sounds
natural. Every example sentence and story is written to read like real Mandarin within the limits, and a group's
content is marked reviewed only after a native speaker has read it (the group record carries `reviewed_by` and the
date; unreviewed groups still ship but are listed on the coverage page). Nothing is copied from the official syllabus
text.

## 5a. Data format (course/groups.json, TODO-6466)

`groups.json` is an object `{"complete": false, "groups": [...]}`. `complete` stays false while only some groups are
listed (a word may then be in at most one group) and turns true when TODO-6467 has placed every vocabulary entry; from
then on the course check requires every entry in exactly one group and 8 to 14 words per group. A group has:

- `id`, `title`, `goal`;
- `batches`: its words in teaching order, words separated by spaces and batches of 3 to 5 words separated by `|`;
- `requires`: group ids, and `skills`: skill ids (both space separated, empty when none);
- `reviewedBy`, `reviewedOn`: empty until a native speaker has read the group's content;
- `sentences` and `story`: lines `{text, words, meaning}`. `words` is the line cut into tokens separated by single spaces:
  a vocabulary word, a punctuation mark, or a name with a leading `~` (a name needs no entry). The tokens joined without
  the `~` marks must equal `text`;
- `questions`: `{id, kind, prompt, options, answers, words}`, kind `choice` (three or four options separated by ` / `, the
  first answer is one of them) or `typed` (no options); `words` lists the Chinese words of the prompt, options and
  answers, each once, and must cover every Chinese character of that text.

The course check enforces: the requirement graph is acyclic, required groups and skills exist, batches have 3 to 5 words,
no word is in two groups, and every word in a line or question is a word of its group or of a group it requires
directly or through other groups (a word of no group, or of a group it does not require, is refused).

## 6. Leaves

| Leaf | What |
|---|---|
| TODO-6466 | Group data (course/groups.json), loading, the building-order check, segmented sentences |
| TODO-6467 | The group sequence: assign all 309 entries to groups, order and requirements, no content yet |
| TODO-6468 | Character data: how each HSK 1 character is built and its stroke order, from a checked source |
| TODO-6469 | Illustration pipeline: style guide, prompts and alt text per word, serving, the course check |
| TODO-6500 | The introduction page and the batch flow (introduce, check, start the FSRS tracks) |
| TODO-6501 | Story reader with tap-to-translate, lookup scoring and comprehension questions |
| TODO-6502 | Content for groups 1 to 5 (introductions, examples, story, questions), the first slice |
| TODO-6503 | Today, the Skill Map and /words show groups; the old skill lessons link to the word groups |

Further content slices (groups 6 to 25) are filed after TODO-6502 shows the content format works. TODO-6409 is
replaced by this plan: its topic slices that landed stay as items, the rest are closed in favour of the group content
leaves.
