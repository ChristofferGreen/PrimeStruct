# HSK 1 Tutor: Independent Question Review (2026-12-03)

This is a second review of every question in course/items_*.json, course/placement.json and the quick lessons
before them, measured against examples/apps/hsk1_tutor/docs/Hsk1QuestionGuide.md. It was done after the TODO-6505 audit
(examples/apps/hsk1_tutor/docs/Hsk1ItemAudit.md) and without reading it. Findings are fixed by TODO-6510 (must fix) and TODO-6511 (should
fix and minor). The guide changes it asked for are in examples/apps/hsk1_tutor/docs/Hsk1QuestionGuide.md.

Each finding gives: item, the section 9 checklist line it fails (l1 to l10), the problem, and a suggested fix. A
fixer may choose a different fix that meets the guide.

## Systemic findings

**S1. Quick-lesson examples leak answers (l4).** The lesson text and the item answer are identical for:

| Lesson | Leaked text | Items |
|---|---|---|
| 2 | sān | P2-r1 |
| 6 | 这本书, 那个杯子 | L1-c1 scene, V3-c1 书, V3-c2 杯子 |
| 7 | 你叫什么名字？ | A1-c2, A1-r1 |
| 8 | 我喝茶, 她吃米饭 | G1-c2, G1-w2 |
| 10 | 三本书, 一杯水, 两个人 | Q2-w1, Q2-w2, Q2-c1, Q2-c2, Q2-r1 |
| 11 | 老师在学校里 | L2-w2 |
| 13 | 他喝了水 | G3-w2 |
| 14 | 我想去学校 | G4-w1 |
| 15 | 明天上午九点, 今天五号 | C2-c1, C2-r1, Q3-c1, Q3-r1, Q3-w2 |
| 16 | 我想买两杯茶, and "put 多少 and 钱 after the thing" | Q4-w1, Q4-c1, Q4-w2, C1-c1, A3-c2 |
| 18 | the prose builds 请 + 再 + 说 + 一遍 | A4-c1, A4-r1 |
| 21 | 你有什么事？, 买东西 | V2-c12, V2-c15 |
| 22 | 看一下 | G1-c21 |
| 23 | 中国 | L2-c11 |
| 24 | 在外边 | L3-c14 |
| 25 | 我到学校了 | A3-c8 |

Fix: change the item (other nouns, numbers or scene) or the lesson's example. A pure vocabulary lesson that glosses a
word is handled by the guide's rule on vocabulary recall (section 3).

**S2. Centroid answers (l1).** In these choice items every wrong option changes one detail of the answer, so the
answer is the one option that shares a detail with each of the others. A learner with no Chinese can find it by
comparing the options. Items: C1-w1, C2-c1, C2-c2, C3-c1, C3-c2, C3-w1, SC1-a and SC2-a. Fix: use a 2x2 design
(the answer, change A, change B, change both) built from taught words.

**S3. Natural typed variants rejected (l7).**
- 哪里 is in vocabulary.json and must be accepted wherever 哪儿 is.
- Typed location answers lack the bare place (桌子上), the 上面 and 里面 forms, an optional 的 and an optional 呢.
- Grading must ignore a comma inside an answer (、, ，, `,`), and must accept an answer without a comma where the model
  has one.

See TODO-6509 for the introduction-order part.

**S4. Audio prompts print the script.** Examples: "Play 明天九点…", "Play mǎ", "Play qī". With audio off the tutor
replaces the prompt with a notice, so this does not show today. But PL-1 is answered by reading the ǎ, and when
audio comes (TODO-6446) the script must not be shown.

**S5. Pronunciation items in lessons 1 and 2 use words not yet introduced (l5).** P1-c3 (十), P1-c4 (妈妈), P1-r1 (好),
P2-c1 (写), P2-c3 (吃) and P2-r1 (三) ask for the pinyin of words the learner has not met, which tests memory of an
unseen word. Fix: use only words the learner has met. The pinyin guide (/start/pinyin) introduces 妈, 三, 十, 人,
我, 好, 是, 四, 吗 and 的, so those count as introduced for P1 to P3. Other words move after their vocabulary
lesson.

## Must fix

### Location
- **L1-c1** (l4): the scene is lesson 6's example. Use a new scene, e.g. "you hold a pen; a bag lies across the
  room. Which word points at the bag? 这 / 那".
- **L3-c1** (l7): add 猫在哪里, 猫在哪儿呢, 猫在哪里呢 and 猫呢.
- **L2-c1, c2, c4, r2, w1, w2, L3-c4, L3-r2** (l7): add the bare place and the 上面, 下面 and 里面 variants:
  - c1: 桌子上, 在桌子上面, 桌子上面
  - c2: 在椅子下, 椅子下面
  - c4: 在杯子里面, 杯子里
  - r2: 在椅子上面
  - w1: 在桌子的前面, 桌子前面
  - w2: 在学校里面
  - L3-c4: 在桌子下
  - L3-r2: 椅子上面有苹果
- **L1-c15** (l7): accept 你们好, and 大家好 with a comma or ！.
- **L2-c11** (l4): lesson 23 says "as in 中国". Remove the example or ask a different word.
- **L2-c12** and lesson 23 (l8): lesson 23 says "Put the place first and 在 after it", which is wrong; the thing
  comes first (超市在医院前面). Fix the lesson text.
- **L3-c12, L3-c13** (l7): accept the bare 这儿, 这里, 那儿, 那里 and 那边, plus 就在这儿, 就在这里, 就在那儿,
  就在那里 and 在这边.
- **PL-4** (l7): accept 在桌子上, 在桌子上面 and 桌子上, as L2 does.

### Reading
- **C2-c1, C2-r1** (l4): both reuse lesson 15's 明天上午九点. Change to 后天下午四点 and its chunks.
- **A1-c2, A1-r1** (l4): the same as lesson 7's example. Ask politely (您叫什么名字) or about a third person
  (他叫什么名字). Accept 你的名字是什么.
- **A2-w2** (l7): accept 上午我在学校学习.
- **A3-c1, A3-w1, SC1-b, SC2-b** (l7): add the 哪里 forms and 请问 variants; for SC2-b add 你在哪里 and 你现在在哪里.
- **A3-c2, A4-c2** (l7): add 我想要一杯茶, 请给我一杯茶 and 一杯茶; for A4-c2 add 一杯茶，多少钱, 我想要一杯茶，多少钱
  and 一杯茶多少钱.
- **A3-w2** (l7): accept 我想买两本书，多少钱 and 两本书多少钱.
- **A4-c1** (l4, l9): lesson 18's prose builds the answer. Teach 再 in another frame (我再看一遍), then ask this one.
  Accept 您再说一遍, 请您再说一遍 and 你能再说一遍吗. Drop the rationale "useful language outside the syllabus".
- **A3-c8** (l4): use 他到家了. Where is he now?
- **A4-w1** (l7): accept 喝茶，你呢 and 我喝茶，你喝什么.
- **SC1-c, SC2-c** (l7): accept the subject first (我明天下午三点在商店), the comma variants, and the Friday
  equivalents.

### Sentence
- **G3-w2** (l4, l2): echoes 他喝了水, and the prompt hints "as a completed action". Ask "He ate an apple" and accept
  他吃了苹果, 他吃苹果了 and 他吃了一个苹果.
- **G4-w1** (l4): ask about 商店 or 医院 instead of 学校.
- **G4-c1** (l7): accept 这里能喝水吗, 这儿能喝水吗 and 我能在这里喝水吗.
- **Q2-w1, Q2-w2, Q2-c2** (l4): change lesson 10's examples to 四本书, 五杯茶 and 三个学生, and ask other amounts.
- **Q3-w2** (l4): ask 明天十号, or change the lesson to 今天三号.
- **Q4-r1** (l1, l6): both wrong options are 谁 questions, so the answer is the odd one out. Use 多少钱 / 这是什么 /
  你是谁.
- **Q4-w2, Q4-c1** (l7, l4): accept 一个苹果多少钱, 这个苹果多少钱 and 这个多少钱. Ask Q4-c1 in a scene, not with the
  hint "(the price)".
- **G1-c2, G1-w2** (l4): use 我看书 and 我去商店.

### Sound
- **P1-c4** (l1, l6): māmā is an invented word and the answer is the only one with an unmarked syllable. Ask "Which is
  the pinyin of 好? hǎo / hào / háo", or 妈 / 吗 against mā / ma / mǎ.
- **P3-c2, P3-c3, P3-r1, P3-w1** (l3, l10): these test tone sandhi by reading, which is hearing without audio, and bǔ is
  invented. Make them listening items, pending audio, or delete them, keeping P3's two non-audio checks with
  real-word items.
- **P3-c1, P3-w2** (l3, l10): the prompt prints ní hǎo. Use audio only. When typed, accept 你好, nǐhǎo and nihao where
  tones are not asked.
- **V2-c12** (l4): ask about 他有什么事 with plausible wrong options.
- **P2-w2** (l6): xiǔ is not an HSK 1 syllable. Use jiǔ / jiù / liù.
- **S5 items** (l5): see S5.

## Should fix
- **L1-w1, L1-c5, L1-c6, L3-c5, L3-c6** (l1, l3): two options naming the lesson's gloss. Use three options or a sentence.
- **L1-r1, L3-r1** (l4): the prompt states the rule. Remove it and use a scene.
- **L2-c3** (l6): option B also answers the question, and the options differ in length. Ask "what is on the table?"
  with 书在桌子上 / 桌子上有书.
- **L2-c6, L2-c7, L2-c8** (l6): the answer is the longest option. Add options of the same length.
- **L3-c2** (l7): remove the accepted 桌子上有两杯 (it lacks the noun).
- **L3-w3** (l3): it asks for an English explanation of grammar. Delete it or make it a Chinese task.
- **L1-c16** (l7): accept 老师好 and 您好，老师.
- **L3-c14** (l7): accept 我在外面, 在外边 and 在外面.
- **C2-w1, C2-w2** (l6): add a wrong option that shares the key word.
- **A1-c1** (l7): accept 我的名字叫 plus a name, in either case.
- **A1-c13** (l7): accept 家人在中国.
- **A2-c1** (l7): accept 今天天气很热.
- **A3-c5** (l6): 出租车 is the only option with three characters. Add another (电影院).
- **A4-r1** (l6): "come again" and "go home" are not real confusions.
- **C2-c2**: replace the English "two tomorrow afternoon" with "tomorrow at two in the afternoon".
- **G1-c14, G1-c19, G1-c20, G1-c22, G4-c2, Q4-w1** (l7): accept 我要休息, 你在做什么呢, 我打开电视, 我要问你,
  我要吃一个苹果 and 我想要两杯茶.
- **G1-c21** (l4): ask 问一下 instead.
- **G1-c7, Q3-c2** (l6): add a third option.
- **G2-w1** (l4): ask 他是学生吗.
- **G2-c2** (l3): "question word" is terminology.
- **Q1-c3, Q1-r1** (l4): "Which digits are 三?" is broken English, and 三 is easy to spot by its strokes.
- **Q2-c1**: replace "The menu shows water" with "You order water for two people."
- **Q3-c1, Q3-r1** (l4): these echo the lesson, and Q3-r1 has two tiles. Use 后天下午四点 with three or more tiles.
- **P1-c2, P2-c2** (l3): keep them as listening items only.
- **V2-c5** (l1): 手机 is the odd one out among the 电 words. Use 手机 / 电话 / 电脑 / 电视.
- **V2-c8, V2-c9** (l6): 人 and 事 are weak wrong options.
- **V3-r1** (l6): 书 is the only option with one character.
- **V3-c1, V3-c2, V2-c15** (l4): lesson 6 and lesson 21 spell the answer right before.

## Minor
- **PL-1, PL-3:** the tone and number options are not in their natural order (guide section 4).
- **PL-2, G3-c2:** only two options; 他没是学生 is invented.
- **A2-r1:** "Topic, then the comment" in the rationale is terminology.
- **G1-r2:** the English "to catch sight of" is unclear.
- **L1-r3:** the option 他 is not "they".
- **V2-c13, V2-c8 and V2-c14, V2-c9:** each pair duplicates the other.

## Counts
- Must fix: about 46 items, plus lesson edits in lessons 2, 6, 7, 8, 10, 11, 13, 14, 15, 16, 18, 21, 22, 23, 24 and
  25.
- Should fix: about 52.
- Minor: about 12.
