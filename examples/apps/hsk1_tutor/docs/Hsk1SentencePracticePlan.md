# HSK 1 Tutor: Practising a Word in Sentences (plan, 2026-12-04)

The owner asked that practising a word means more than writing the word: the learner should also write sentences
with it, at a level that fits what they know, and choose between typing and tapping word tiles. This plan describes
the whole flow. It builds on the word groups plan (examples/apps/hsk1_tutor/docs/Hsk1WordGroupsPlan.md), the question guide
(examples/apps/hsk1_tutor/docs/Hsk1QuestionGuide.md) and the FSRS word tracks (engine_fsrs.prime, engine_words.prime). The leaves are listed in
section 10 and filed in docs/todo.md.

## 1. Three stages of knowing a word

| Stage | Question | Track |
|---|---|---|
| Recognize | see 喝, pick "to drink" | recognition (exists) |
| Recall | see "to drink", write 喝 | recall (exists) |
| Use | produce a sentence that uses 喝 correctly | use (new) |

Each stage has its own FSRS-6 card, so a word the learner can read but not use keeps coming back for use. The use
track starts with the first sentence answer after recall was answered once. A word is mastered when all three tracks
have two delayed passes (today: two tracks).

## 2. The word run

"Practise this word" (from /words, from a word's introduction page, or a due use review) runs a short sequence. It
stops early when the learner does well, and steps down when they miss.

1. Introduction page, only if the word was never introduced (TODO-6500).
2. Recognize: a choice of four meanings.
3. Recall: write the word.
4. Gap fill: the sentence with the word missing (section 3, frame A).
5. Slot frame: the word given, the learner fills the words around it (frames B to E).
6. Build: an English sentence to say in Chinese (frame H), typed or tiled.
7. Transfer: a second, different sentence in a new frame: a question, a negation, an answer (frames F, G).
8. At the top level only: the learner's own sentence (frame J).

Rules:
- Steps 2 and 3 are skipped when the word's tracks are not due and have passes; a learner who knows the word goes
  straight to sentences.
- After two right sentence steps in a row the run ends ("Well done: 喝 is in your sentences now").
- A miss inserts the next easier step before going on: typed build becomes tiles, tiles become a slot frame, a slot
  frame becomes a gap fill. The use track is graded Again and comes back sooner.
- The run stays on the word (TODO-6571): Next never drops into the session mix; the answer page offers "Next word"
  and "Back to Words".
- In the normal session mix a due use track is one question (one frame), not a run.

As built (TODO-6591, engine_word_run.prime): a track is skipped when it is not due and has at least a half pass. The first
sentence step follows the use level (the gap at level new, else the frame the level would show), so a run of a word
at a higher level starts further along. Whether a build was typed or tiled is read from the answer: a missed typed
build comes back as tiles, a missed tile build as a slot frame, and a missed transfer as the build. A step the word
has no frame for is skipped (towards the gap after a miss, towards the build otherwise), and a word without a
transfer frame ends after the build. A run asks at most six sentence questions. Its end page says "Well done: 喝 is
in your sentences now" after two rights in a row, and offers "Next word" (the next word of the Words list that needs
work) and "Back to Words". The run's state is not saved: a restart puts the learner back in the session mix.

## 3. Partial-sentence frames

Every frame shows the English meaning of the sentence the learner should end up with, or a scene, so the task has one
intended meaning. Frames go from most guided to most open:

| Frame | Shows | Learner gives | Grading |
|---|---|---|---|
| A. Gap | 我＿＿茶。 "I drink tea." | the word (choice, tiles or typed) | exact |
| B. Slot after | 我喝＿＿。 "I drink (something)." | one word after | slot rules (section 4) |
| C. Slot before | ＿＿喝茶。 "(someone) drinks tea" | one word before | slot rules |
| D. Both sides | ＿＿ 喝 ＿＿ | a word before and a word after | slot rules, each side and the pair |
| E. Frame with grammar words | ＿＿ 在 ＿＿ 喝 ＿＿ / ＿＿ 不 喝 ＿＿ / ＿＿ 想 喝 ＿＿ 吗？ | the open slots | slot rules per slot |
| F. Answer | 你喝什么？ | an answer that uses the word (我喝茶 / 茶) | accepted variants, slot rules for the open part |
| G. Transform | 我喝茶。 → make it a question / negative / done (了) | the changed sentence | accepted variants |
| H. Build | "I drink tea at home." | the whole sentence | accepted variants, word-order variants |
| I. Picture | the word's picture (a person drinking) with ＿＿ 喝 ＿＿ | the slots, matching the picture | slot rules plus the picture's allowed fillers |
| J. Own sentence | "Write a sentence with 喝." | anything | section 4, "unsure" path; never evidence |

Frames B to E and I are the owner's idea: give the word and ask for the word before and after it. The target word is
given, so the task tests what fits around the word, which is what using a word means, and the small slots make
grading possible without a native speaker.

Which frame a learner gets:
- Level of the use track: new and Again: A; then B or C; then D and I; then E, F, G; then H typed; at mastery J is
  offered as an optional extra.
- The word's part of speech decides which frames make sense: a verb gets subject and object slots, a noun gets a verb
  or measure word before it (＿＿ 杯 茶, 我 ＿＿ 茶), a measure word gets a number before and a noun after, a
  particle (吗, 了, 的) gets only A, F and G with a contrast (TODO-6556), a time word gets a sentence-initial slot.
- A frame appears only when every given word is known (section 6).

## 4. Slot grading

A slot answer is right, wrong or unsure.

Data:
- Category tags on vocabulary entries: the `categories` field of course/vocabulary.json, one or more words separated by
  spaces (TODO-6582; TODO-6555 adds the part of speech beside them as a separate field). Every entry has at least one,
  and course_check (course_validate_structure.prime, examples/apps/hsk1_tutor/scripts/check_hsk1_course.py) refuses an unknown tag. The list, with
  what each must mean for slot grading (entry counts in parentheses):
  - person (35): can be a subject or an object of a person verb (老师, 朋友, 妈妈, 医生); the pronouns 我 你 他 她 are
    pronoun and person.
  - animal (2): 猫, 狗.
  - food (13): can follow 吃 (米饭, 苹果, 饺子, 早饭).
  - drink (3): can follow 喝 (水, 茶, 牛奶).
  - place (24): can follow 在, 去, 到, 回 (学校, 家, 商店, 这里).
  - time (29): a moment or period that can start a sentence (今天, 现在, 晚上); a unit that takes a number (点, 月, 小时)
    is time and measure.
  - number (17): a number word that can stand before a measure word (一, 两, 十, 百).
  - measure (23): a measure word or unit that follows a number (个, 本, 杯, 块, 岁, 点, 月).
  - object (15): a thing that can be bought, held or owned (书, 杯子, 钱, 手机, 车).
  - media (4), vehicle (4), language (4): things that can follow 看 or 听 (电影, 歌, 书), 坐 (车, 飞机) and 学 or 说 (汉语, 字).
  - abstract (8): a thing that is not a physical object (名字, 天气, 问题, 事).
  - action (57): a verb; the slot rules of the verb itself say which categories fit before and after it.
  - modal (6): 想, 要, 会, 能, 可以, 不要; goes before a verb.
  - adverb (14): goes before a verb or adjective (很, 不, 也, 都, 没).
  - quality (21): an adjective or state word (好, 大, 冷, 高兴, 贵).
  - quantity (10): an amount word (一些, 一点儿, 多, 少, 半).
  - locative (13): a position or direction word (上, 里, 前面, 外边).
  - pronoun (24): replaces a noun (我, 这个, 它, 这里); combined with person or place where it can stand for one.
  - question (11): a question word (谁, 什么, 哪儿, 几, 怎么); combined with person, place or number for what it asks.
  - particle (6): a grammar particle (吗, 呢, 吧, 了, 的, 们).
  - conjunction (1), preposition (2): 和; 给, 对.
  - expression (10): a set phrase or greeting (你好, 谢谢, 对不起, 请问).
  A word may have several tags (请 is action and expression, 晚 is quality and time). A tag means "can fill a slot of
  that kind"; it is not a claim about grammar beyond that.
- Slot rules per word in course/slots.json: for 喝, before: person, animal, adverb (不, 也, 都, 很 not allowed),
  modal (想, 要, 能); after: drink. For 在: before: person, animal, object; after: place. Each rule names the
  category or a list of words.
  File format (TODO-6583): `course/slots.json` is an array of rules `{"words": "喝 吃", "before": ..., "beforeNot": ..., "after": ...,
  "afterNot": ..., "beforeHint": ..., "afterHint": ..., "phrase": "yes"}`. `words` are vocabulary words; each list is
  categories and vocabulary words separated by spaces. A neighbour is accepted when its word or a category is in the
  allowed list and its word is not in the refused list, refused when its word is in the refused list or (not allowed)
  one of its categories is, and otherwise not covered, which is what makes an answer unsure. The hints say in plain words
  what is wrong ("喝 needs something to drink after it"). `phrase` marks 在, 去, 来 and 回, whose word after it (the place, also through link words like 那个 or 的) is not judged
  against the next word; `phrase` "unit" marks 星期, whose number after it ends a time phrase (星期 一 我 is judged as 星期 我). A word has at most one rule for each side. `examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` checks the file against
  the vocabulary and the categories and fails when a rule refuses a pair the course's own sentences use. The grader is
  `grade_slots` in `engine_slots.prime`: frames are words separated by spaces with `_` for a slot.
- Attested pairs: every pair of neighbouring words in the course's checked sentences (items, group examples, stories)
  is accepted automatically, so 喝 + 茶 is right as soon as one sentence has it.
- Picture fillers: a picture frame lists the fillers that match the picture (a person drinking tea: 茶, 水): the
  `imageFillers` field of an action's entry in course/vocabulary.json (TODO-6590), words that fill the slot after the word;
  examples/apps/hsk1_tutor/scripts/check_hsk1_course.py checks that the slot rules accept each of them there. An
  action with no picture of its own (有, 去, 喜欢) lists pictured words only; its picture frame shows the picture of one
  of them and the slot must hold that word (TODO-6952).
- Approved pairs: pairs a reviewer approved from the flag queue (below), in course/approved_pairs.json.

Grading:
- Right: each slot's word fits its rule or an attested or approved pair, every word is taught, and the whole sentence
  passes the pattern checks (one verb per clause, 吗 only at the end, measure word agrees with the noun).
- Wrong: a word not taught yet, a filler whose category the rule excludes (喝 椅子), or a broken pattern. Feedback
  names the problem in plain words ("喝 needs something to drink after it") and shows two right fillers.
- Unsure: a taught word the rules do not cover (猫 喝 牛奶 if 猫 is not in the before rule). The tutor says "I can't
  check this one", shows model sentences, and offers "I think this is right" (the flag of TODO-6450). The use track is
  not graded for an unsure answer.
- Flagged pairs collect in a review list (on /flagged and the coverage page). A reviewer approves or rejects a pair;
  approved pairs become accepted for everyone in the next build. Nothing is approved automatically.

## 5. Typing or tiles

- Every sentence question (frames A to I) has a toggle: "Type" or "Tap words". The choice is remembered per learner;
  the default is tiles on a narrow screen and typing otherwise.
- Tiles are whole words as segmented in the content (我 · 在 · 家 · 喝 · 茶), not single characters. Tap a tile to
  add it, tap it in the answer row to remove it; tiles are buttons, reachable by Tab, and number keys pick them.
  Pinyin under the tiles can be shown or hidden.
- Without a script the tiles are submit buttons that post to /tutor/tile, which adds or removes the tile and shows the question again
  (implemented by TODO-6585). The mode field of the answer form says which way counts: the built tiles, or the typed field.
- The word buttons of a word-order item (the "order" scoring) work the same way (TODO-6615): each is a submit button that posts
  its word to /tutor/chip (/placement/chip, /assessment/chip and /gate/chip on those screens), which adds it to the typed answer
  and shows the question again with the field filled, and Clear empties it. Nothing is graded and no feedback appears, so a tap
  in Find my level or the assessment shows nothing either. The script keeps its own append and stops the post.
- A slot question searches for its frame once per turn (TODO-6652): `slot_frame_for_stage` keeps the picks of the word in
  `Learner.slotMemo`, keyed by word and turn, and the tile count, the card, the tile route and the grader read them.
- Extra wrong tiles grow with the level: none at first; then one to three tiles that tempt (不 against 没, a wrong
  measure word, 吗 against 什么, a word of the same category that does not fit the picture), from the generator of
  engine_probe_patterns.prime; at the top only typing.
- Evidence (owner's decision, 2026-12-04): a right tile answer counts half as much as typing the characters. In
  practice: it is graded FSRS Hard (a shorter next interval than Good); a delayed pass by tiles adds half a pass, so
  two tile passes equal one typed pass toward mastery; and wherever a skill level counts evidence, a tile answer
  counts 0.5 of a typed answer. A wrong tile answer counts as a full miss. Switching from tiles to typing during a
  question makes it a typed answer; switching to tiles after a typed miss is the scaffold, which counts as tiles.
- The learner is told: the first-step guide (/start/pinyin) explains the two ways to answer and that tiles count
  half, and the toggle carries a short note ("Tiles count half").
- Slot frames in tile mode show a small set of tiles per slot: the right fillers mixed with fillers of other categories.

## 6. Fitting the sentence to the learner

A sentence or frame is offered only when:
- every other word in it is known: introduced and its recognition track started, or taught by a lesson the learner had;
  at most one other word may be new, and then it is glossed;
- the grammar patterns it needs are unlocked: the skill map's grammar skills (G1 to G4, L1 to L3, Q1 to Q4) are at
  level 2 or more for the patterns the sentence is tagged with;
- its length band fits the use track: short (3 to 5 words), medium (6 to 9), two clauses;
- it was not asked in the last few reviews of this word, so the learner meets the word in new sentences and does not
  learn one sentence by heart.

Every sentence in the course carries: target words, pattern tags, length band, difficulty, English meaning, accepted
variants (including word-order variants) and its segmentation.

Implementation (TODO-6584, engine_sentences.prime):
- Tags live on the existing records, not in a new file. An item whose first answer is a sentence (items_*.json, typed,
  order or roleplay) has `sentence` (the first answer cut into words), `targets`, `patterns`, `band` and `meaning`; its
  `difficulty` and `answers` (the accepted variants) already exist. A group sentence or story line (groups.json) has
  `targets`, `patterns`, `band` and `difficulty` (1 short, 2 medium, 3 long) beside `words` and `meaning`. Targets are the
  content words (every vocabulary word except the particles 的 了 吗 呢 吧 and 们, which the plan treats as TODO-6556
  contrast words), so 3 to 5 words of a sentence are practised in it.
- Pattern tags are grammar point ids of points.json. A grammar point that can tag a sentence has a `skill`: the skill whose
  level 2 unlocks it. The course check requires that skill to be one of the skills of the lessons that name the point.
- The band is computed from the words: short is up to 5, medium 6 to 9, long 10 or more or two comma-separated clauses of
  3 or more words. The use track's band: new or no delayed pass short, one delayed pass medium, two or more long
  (`use_band`); `pick_sentence_for_use` steps down to a shorter band when the wanted one has nothing that fits.
- Only items with role `check` are offered. Withheld, placement and remediation items are tagged but never selected.
- Known words: a recognition answer or a taught lesson. At most one unknown word per sentence, returned as `newWord` for the
  gloss. Rotation: the last 3 sentence ids per word are kept in `Learner.sentenceRecent` (saved as `sentences`; an old
  save imports with none); when every fitting sentence is recent, the one asked longest ago comes back with `repeated`.
- `python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` refuses an untagged sentence, a band that does not match, a target that is not in
  the sentence and an unknown pattern; `--sentences` prints how many sentences each word has per band.

## 7. Where the sentences come from

- Written sentences: the group examples and stories (TODO-6502 and later groups) and the course items. They are the
  main source and are reviewed by a native speaker.
- Templates: a curated list of patterns with category slots (`[person] 喝 [drink]`, `[person] 在 [place] [action]`,
  `[person] 有 [number][measure][object]`) with an English template. The selector fills them with known words that the
  slot rules allow, so templates give variety without nonsense. Template sentences are marked as generated; each
  template is reviewed once, not each sentence.
  Implemented (TODO-6593): `course/templates.json` holds 33 templates (14 of TODO-6593, 9 of TODO-6715 for time, quality, measure, object, modal, action and vehicle slots, 10 of 2026-12-07 for language, media, pronoun, locative, quantity, question, adverb, conjunction, expression and abstract slots; particle and preposition have none, because a particle changes the kind of sentence and the English of 对 and 给 cannot follow their gloss) `{id, frame, english, excluded, band, patterns, note}`.
  A frame slot is `[category]` or `[word/word]`; the English template has `{1}`, `{2}` for the glosses of the fills. The
  selector (`template_fill` in `engine_templates.prime`) is used by `pick_sentence` only when no written sentence of the band
  is fresh. A fill is a known word that `slots_verdict` calls right; the result carries `SentenceChoice.generated`. The
  coverage page lists every template for review. `examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` enumerates every fill of every template
  (minus `excluded`) with the grader's rules and fails the course when one fill has a refused pair, two actions, a
  misplaced 吗 or a measure word its noun refuses, and when fewer than three fills are right; a fill the rules do not
  cover is only unsure at run time and never offered.
- A course check: every content word of a complete group has at least three sentences per length band it supports
  (written or template), every sentence keeps the building order, and every frame of section 3 that the word's part of
  speech allows has a sentence.

Line kinds (TODO-6610). Every line of a group (sentence or story line) has a `kind`: `sentence` (a complete utterance,
also a greeting such as 谢谢！), `phrase` (a fragment such as the number 十一) or `list` (an enumeration such as
我，你，他，她。). `pick_sentence` offers only `sentence` lines; lists and phrases stay on the group page and the story
page and count for reading. `examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` refuses a line without a kind, an unknown kind, and a
`sentence` that has no action, quality or expression word.

Coverage check (TODO-6611, `check_band_coverage` in `examples/apps/hsk1_tutor/scripts/check_hsk1_course.py`). Counted are distinct selectable
sentences (items with role check, group sentences and story lines of kind `sentence`) per target word and band. Every
content word of a group with `contentComplete` needs three in each band it supports:
- A content word is every vocabulary word of the group except the particles 的 了 吗 呢 吧 们. Particles are
  contrast words (TODO-6556) and are not counted.
- Verbs, nouns, adjectives, adverbs, pronouns, the conjunction 和 and set expressions (你好, 谢谢, 对不起, 再见, 请问,
  喂) support all three bands. An expression stands in a longer sentence as an opener clause (谢谢，老师，我很高兴认识你。).
- A number word supports a band only where a verb or a measure word can stand beside it. The first group's words (零 到
  千) are in a group that requires nothing, so every line there is a list or a phrase and no sentence is possible; they
  are exempt in all bands until counting-things, days-dates and prices complete (一 reaches short and medium through
  the course items, so only its long band is exempt).
- 请 is exempt in medium and long: with the words of groups 1 to 5 it is only an invitation (请！ 请您！).
- The exemptions are the `EXEMPT` table of the script, by word and band with a reason. The check also fails when an
  exempt word reaches three, so the table shrinks as later groups complete. `--sentences` lists every word below the
  minimum, exempt or not.
- Sentences keep the building order: the script refuses a group line that uses a word of a group the line's group does
  not require (the same rule as `check_word_in_scope` in `course_validate_group_content.prime`).

Medium, long and short are counted by `band_of`: a clause is a run of words between commas, so a sentence with an
opener such as 你好， is still medium when only one clause has three words or more.

## 8. Feedback

- Right: the sentence with pinyin and meaning, and for slot frames one other right filler ("also: 他喝水").
- Wrong: what was wrong in plain words, the nearest right sentence, and for tiles the place where the order broke.
- Unsure: section 4.
- No grammar terms in feedback (question guide section 7).

## 9. Accessibility and the rest of the app

- Keyboard: everything works with Tab, Enter and number keys; tiles announce their word and pinyin.
- 390 px wide, light and dark.
- The question text is not a label for the answer box (TODO-6570), so text can be selected.
- Startup must not regress: slot rules and sentence tags load with the course; the template list is small.

## 10. Leaves

| Leaf | What |
|---|---|
| TODO-6581 | The use track: a third FSRS card per word, saved and exported |
| TODO-6582 | Category tags on vocabulary entries, checked |
| TODO-6583 | Slot rules, attested pairs and slot grading (right, wrong, unsure) |
| TODO-6584 | Sentence tags and the sentence selector (known words, patterns, length, rotation) |
| TODO-6585 | Tile input: the Type / Tap words toggle, tiles, pinyin, no-script fallback, evidence as Hard |
| TODO-6586 | Distractor tiles that grow with the level |
| TODO-6587 | Frames A (gap) and H (build) as use questions |
| TODO-6588 | Slot frames B to E with the unsure path and the review list of flagged pairs |
| TODO-6589 | Frames F (answer) and G (transform) |
| TODO-6590 | Frame I (picture) |
| TODO-6591 | The word run sequence: steps, early stop, step down on a miss |
| TODO-6592 | Use reviews in the session mix |
| TODO-6593 | Sentence templates with category slots |
| TODO-6594 | Frame J (own sentence) at the top level, never evidence |

Order: 6581 and 6582 first (independent), then 6583 and 6584, then 6585 and 6587, then 6588, 6586, 6589, 6590 and
6593, then 6591 (needs TODO-6571's word run) and 6592, and 6594 last.
