# HSK 1 Item Audit (TODO-6505)

Every item of `examples/apps/hsk1_tutor/course/items_*.json` and `placement.json` was read against the checklist in
`examples/apps/hsk1_tutor/docs/Hsk1QuestionGuide.md` section 9, on 2026-12-03. The verdict is **keep**, **rewrite** (the same skill, item
and id, new wording) or **delete**. For rewrite and delete the table gives the first failing checklist line (the
number and a short reason); for rewrite it gives the new prompt. Items kept unchanged passed every line. An item
that needs audio stays a listening item and is kept as such (line 10).

Notes that apply to the whole audit:

- Typed items also gained natural variants without the comma (`我喝茶，你呢` and `我喝茶你呢`); the grader strips
  punctuation, so this only makes the data match what is graded.
- Variants that use a word the lesson has not introduced (`哪里`, `可以` before their lessons) are not added: an
  accepted answer is checked against the item's words, so it can only use words introduced before the item.
- Many choice items have only two options (这 / 那, 他 / 她, A / B). The guide asks for three or four. They were kept
  because a third option would be invented: the confusion is binary. See TODO-6506.
- `P1-c1` and `P1-c2` read a tone mark or use the word "neutral", but they are listening items (clips A and B, the
  second syllable of māma) that wait for audio (TODO-6446); they are kept as listening items.

## items_sound.json

| Item | Verdict | First failing line | New prompt |
|---|---|---|---|
| P1-c1 | keep | | |
| P1-c2 | keep | | |
| P1-c3 | rewrite | 1: reads an accent mark, not a word; answer is the only option you can find by the mark | Which is the pinyin of 十 (ten)? shì / sì / shí |
| P1-c4 | rewrite | 1: notation only; the only option with one mark; māmá and māmà are not words | Which is the pinyin of 妈妈 (mum)? māma / māmā / mǎma |
| P1-r1 | rewrite | 1: a contour card about accent marks | Which is the pinyin of 好 (good)? háo / hǎo / hào |
| P1-w1 | keep | | |
| P1-w2 | keep | | |
| P2-c1 | rewrite | 3: a spelling rule (which letters start a sound) | Which is the pinyin of 写 (write)? xiě / xiè / xué |
| P2-c2 | rewrite | 6: an option (sí) is not a syllable of any HSK 1 word | Play shí. Which spelling did you hear? sì / shí / xǐ |
| P2-c3 | rewrite | 3: a spelling rule (zh against z and j) | Which is the pinyin of 吃 (eat)? zhī / qī / chī |
| P2-r1 | rewrite | 3: compares letters, not words | Which is the pinyin of 三 (three)? sān / shàng / xiān |
| P2-w1 | keep | | |
| P2-w2 | rewrite | 6: two options (xiǔ, qiǔ) are not syllables of HSK 1 words | Play jiǔ. Which spelling did you hear? xiǔ / jiǔ / jiù |
| P3-c1 | rewrite | 7: the toneless answer ni hao is accepted for a question about tones | You hear ní hǎo. Type it in pinyin with its tones. |
| P3-c2 | rewrite | 3: the answer is in the prompt (bú shì) and it asks for a tone number | How is 不是 (is not) said in speech? bú shì / bù shì / bǔ shì |
| P3-c3 | rewrite | 10: fakes hearing without audio and gives the answer in the prompt | How is 不好 (not good) said? bú hǎo / bù hǎo / bǔ hǎo |
| P3-r1 | rewrite | 4: the prompt says which syllable changes | Two third tones in a row, as in 你好 (hello): which syllable is said with a changed tone? 你 / 好 |
| P3-w1 | keep | | |
| P3-w2 | rewrite | 7: the toneless answer ni hao ma is accepted for a question about tones | You hear ní hǎo ma. Type it in pinyin with its tones. |
| V1-c1 | keep | | |
| V1-c2 | keep | | |
| V1-r1 | rewrite | 4: the memory cue in the prompt gives the answer | What does 她 mean? he / you / she |
| V1-w1 | keep | | |
| V1-w2 | keep | | |
| V2-c1 | keep | | |
| V2-c2 | keep | | |
| V2-c3 | keep | | |
| V2-c4 | delete | 4: the answer 我的 is the only option repeated from the prompt | |
| V2-r1 | rewrite | 4: the prompt lists the plurals, so the answer is in it | Which word means 'we'? 我们 / 我 / 你们 |
| V2-w1 | keep | | |
| V2-w2 | keep | (only the order of the options changed, TODO-6504 position rule) | |
| V3-c1 | keep | | |
| V3-c2 | rewrite | 4: the hint (two characters) gives the answer away | Type the Chinese word for 'cup'. |
| V3-r1 | rewrite | 4: the prompt contains the answer | Which word means 'book'? 椅子 / 书 / 桌子 |
| V3-w1 | keep | | |
| V3-w2 | rewrite | 4: the hint (two characters) gives the answer away | Type the Chinese word for 'chair'. |
| V2-c5 | keep | | |
| V2-c6 | keep | | |
| V2-c7 | keep | | |
| V2-c8 | keep | | |
| V2-c9 | keep | | |
| V2-c10 | keep | | |
| V2-c11 | keep | | |
| V2-c12 | keep | | |
| V2-c13 | keep | | |
| V2-c14 | keep | | |
| V2-c15 | rewrite | 4: the hint names the word being tested | Say in Mandarin: 'I want to buy something.' |
| V2-r2 | rewrite | 4: the memory cue in the prompt gives the answer | Which word means 'telephone' (the kind on a desk)? 电话 / 手机 / 电脑 |

Counts by skill: P1 keep 4, rewrite 3, delete 0; P2 keep 1, rewrite 5, delete 0; P3 keep 1, rewrite 5, delete 0; V1 keep 4, rewrite 1, delete 0; V2 keep 15, rewrite 3, delete 1; V3 keep 2, rewrite 3, delete 0

## items_reading.json

| Item | Verdict | First failing line | New prompt |
|---|---|---|---|
| C1-c1 | keep | | |
| C1-c2 | keep | | |
| C1-c3 | keep | | |
| C1-c4 | keep | | |
| C1-r1 | rewrite | 4: asks which word, with both options in the text | Read: 她在学校吗？不在。 Is she at school? yes / no |
| C1-w1 | rewrite | 4: the Chinese of the prompt is repeated as the right option | Play 明天下午三点. When is it? tomorrow at three in the afternoon / tomorrow at three in the morning / today at three in the afternoon |
| C1-w2 | keep | (only the order of the options changed, TODO-6504 position rule) | |
| C2-c1 | rewrite | 7: typed English answer needs an exact phrase (tomorrow morning nine) | Read: 明天上午九点，我在学校。 When will the writer be at school? tomorrow at nine in the morning / today at nine in the morning / tomorrow at nine in the evening |
| C2-c2 | rewrite | 7: typed English answer needs an exact phrase | Read: 今天下午两点，我去商店。 Where does the writer go, and when? to the shop at two tomorrow afternoon / to the shop at two this afternoon / to the hospital at two this afternoon |
| C2-r1 | keep | | |
| C2-w1 | rewrite | 7: typed English answer (hospital) accepts only one wording | Read: 明天下午，我在医院。 Where will the writer be? at the hospital / at the shop / at home |
| C2-w2 | rewrite | 7: typed English answer accepts only one wording | Read: 我昨天去了商店。 When did the writer go to the shop? today / yesterday / tomorrow |
| C3-c1 | rewrite | 7: typed English summary accepts only one wording | Read: 你好！明天上午十点，我在学校。你来吗？ What does the writer say? I will be at school tomorrow at ten and ask if you are coming / I will be at school today at ten and ask if you are coming / I will be at the shop tomorrow at ten and ask if you are coming |
| C3-c2 | rewrite | 7: typed English answer accepts only one wording | Play 你去商店吗？我现在去。你要买什么？我要买苹果。 Where is the speaker going, and what will the speaker buy? to the shop for tea / to the shop for apples / home for apples |
| C3-c3 | keep | | |
| C3-r1 | rewrite | 7: typed English answer accepts only one wording | Read: 我今天在家，明天去学校。 Where is the writer today? at school / at the shop / at home |
| C3-w1 | rewrite | 7: typed English answer accepts only one wording | Read: 我星期五去医院，下午三点。 Which day, and what time? Friday at three in the morning / Friday at three in the afternoon / Saturday at three in the afternoon |
| C3-w2 | rewrite | 7: typed English answer accepts only one wording | Play 我们明天上午在学校。你上午来吗？ What is the listener asked? whether you come in the afternoon / whether you are at school / whether you come in the morning |
| A1-c1 | rewrite | 7: the accepted answers 我叫 and 我是 never match a real answer with a name | Say 'My name is Anna' in Chinese (write Anna in letters). |
| A1-c2 | rewrite | 7: the natural short question 你叫什么 is not accepted | (prompt as before; accepted answers: 你叫什么名字/你叫什么) |
| A1-r1 | keep | | |
| A1-w1 | keep | | |
| A1-w2 | keep | | |
| A2-c1 | keep | | |
| A2-c2 | keep | | |
| A2-r1 | keep | | |
| A2-w1 | keep | | |
| A2-w2 | keep | | |
| A3-c1 | keep | | |
| A3-c2 | keep | | |
| A3-r1 | keep | | |
| A3-w1 | keep | | |
| A3-w2 | keep | | |
| A4-c1 | keep | | |
| A4-c2 | rewrite | 7: accepted answer 我要…，多少钱 contains an ellipsis no learner types | At a shop the seller says 你要什么？ Say you want a cup of tea and ask the price. |
| A4-r1 | rewrite | 4: the prompt contains the answer (card then type) | What does 请再说一遍 mean? please say it again / please come again / please go home |
| A4-w1 | rewrite | 4: any drink fits the prompt, so more than one answer is right | A friend says 你喝什么？ Say you drink tea and ask 'and you?' |
| A4-w2 | rewrite | 7: only one wording accepted | (prompt as before; accepted answers: 我很好，你呢/我很好，谢谢，你呢/很好，你呢/我很好你呢/我很好谢谢你呢/很好你呢) |
| SC1-a | rewrite | 4: the right option is copied from the message | Scenario, a message from a friend: 我们今天不去学校。明天下午三点在商店，好吗？ What is the new time? today at three in the afternoon / tomorrow at three in the afternoon / tomorrow at three in the morning |
| SC1-b | rewrite | 7: the only accepted answer is the word 哪儿, not a question | Scenario, next step: ask your friend where the shop is. |
| SC1-c | keep | | |
| SC2-a | rewrite | 4: the right option is copied from the message | Scenario, a message from a friend: 我们明天不去商店。星期五上午十点在学校，好吗？ When is the new plan? Friday at ten in the morning / tomorrow at ten in the morning / Friday at ten in the afternoon |
| SC2-b | keep | | |
| SC2-c | keep | | |
| A1-c3 | keep | | |
| A1-c4 | keep | | |
| A1-c5 | keep | | |
| A1-c6 | keep | | |
| A1-c7 | keep | | |
| A1-c8 | keep | | |
| A1-c9 | keep | | |
| A1-c10 | keep | | |
| A1-c11 | keep | | |
| A1-c12 | keep | | |
| A1-c13 | keep | | |
| A1-c14 | keep | | |
| A1-r2 | rewrite | 4: the memory cue gives the answer | Which word means 'younger brother'? 哥哥 / 弟弟 / 妹妹 |
| A1-c15 | keep | (only the order of the options changed, TODO-6504 position rule) | |
| A3-c3 | keep | | |
| A3-c4 | keep | | |
| A3-c5 | keep | | |
| A3-c6 | keep | | |
| A3-c7 | keep | | |
| A3-c8 | keep | | |
| A3-c9 | keep | | |
| A3-c10 | keep | | |
| A3-c11 | keep | | |
| A3-c12 | keep | | |
| A3-c13 | keep | | |
| A3-r2 | rewrite | 4: the memory cue gives the answer | Which phrase means 'go by train'? 开火车 / 坐火车 / 看火车 |

Counts by skill: A1 keep 16, rewrite 3, delete 0; A2 keep 5, rewrite 0, delete 0; A3 keep 16, rewrite 1, delete 0; A4 keep 1, rewrite 4, delete 0; C1 keep 5, rewrite 2, delete 0; C2 keep 1, rewrite 4, delete 0; C3 keep 1, rewrite 7, delete 0; L2 keep 1, rewrite 1, delete 0; Q3 keep 2, rewrite 0, delete 0

## items_sentence.json

| Item | Verdict | First failing line | New prompt |
|---|---|---|---|
| G1-c1 | keep | | |
| G1-c2 | keep | | |
| G1-r1 | keep | | |
| G1-w1 | keep | | |
| G1-w2 | keep | | |
| G2-c1 | rewrite | 7: the typed prompt contains its answer (你是学生) | Ask 'Are you a student?' in Chinese. |
| G2-c2 | keep | | |
| G2-r1 | keep | | |
| G2-w1 | keep | | |
| G2-w2 | keep | | |
| G3-c1 | keep | | |
| G3-c2 | keep | | |
| G3-r1 | rewrite | 4: the prompt gives the rule | Which says 'I have no book'? 我不有书 / 我没有书 / 我不是书 |
| G3-w1 | keep | | |
| G3-w2 | keep | | |
| G4-c1 | rewrite | 7: a natural variant without 我 is not accepted | (prompt as before; accepted answers: 我能喝水吗/能喝水吗) |
| G4-c2 | keep | | |
| G4-r1 | rewrite | 3: asks which sounds more direct, a nuance the learner cannot check | Which says 'I want to drink tea'? 我想喝茶 / 我想茶喝 / 我喝想茶 |
| G4-w1 | keep | | |
| G4-w2 | rewrite | 7: a natural variant with the time first is not accepted | (prompt as before; accepted answers: 我明天不能来/明天我不能来) |
| Q1-c1 | keep | | |
| Q1-c2 | keep | | |
| Q1-c3 | keep | | |
| Q1-c4 | keep | | |
| Q1-r1 | rewrite | 4: sì (four) in the prompt leaves 10 by elimination | Which digits are 九? 6 / 9 / 10 |
| Q1-w1 | keep | | |
| Q1-w2 | keep | | |
| Q2-c1 | keep | | |
| Q2-c2 | rewrite | 3: asks for the term measure word | Which completes 三___书 (three books)? 本 / 个 / 杯 |
| Q2-r1 | rewrite | 4: the prompt states the rule 两 replaces 二 | Which says 'two cups of water'? 二杯水 / 两杯水 / 两个水 |
| Q2-w1 | keep | | |
| Q2-w2 | keep | | |
| Q3-c1 | keep | | |
| Q3-c2 | keep | | |
| Q3-r1 | keep | | |
| Q3-w1 | keep | | |
| Q3-w2 | keep | | |
| Q4-c1 | rewrite | 7: the natural answer 这个多少钱 is not accepted | (prompt as before; accepted answers: 多少钱) |
| Q4-c2 | keep | | |
| Q4-r1 | rewrite | 4: the prompt gives the rule and 几钱 is not a natural question | Which question asks the price of something? 多少钱 / 这是谁 / 他是谁 |
| Q4-w1 | keep | | |
| Q4-w2 | rewrite | 7: the natural answers with 一个 or 这个 are not accepted | (prompt as before; accepted answers: 苹果多少钱) |
| G1-c3 | keep | | |
| G1-c4 | keep | | |
| G1-c5 | keep | | |
| G1-c6 | keep | | |
| G1-c7 | keep | | |
| G1-c8 | keep | | |
| G1-c9 | keep | | |
| G1-c10 | keep | | |
| G1-c11 | delete | 3: asks what 一下 means in grammar terms and repeats it in the prompt | |
| G1-c12 | keep | | |
| G1-c13 | rewrite | 4: the hint gives the words of the answer | Say in Mandarin: 'She is sleeping.' |
| G1-c14 | keep | | |
| G1-c15 | keep | | |
| G1-c16 | keep | | |
| G1-c17 | keep | | |
| G1-c18 | keep | | |
| G1-c19 | keep | | |
| G1-c20 | keep | | |
| G1-c21 | rewrite | 4: the hint gives the answer word | Say in Mandarin: 'Let me take a look.' |
| G1-c22 | keep | | |
| G1-c23 | keep | | |
| G1-c24 | keep | | |
| G1-r2 | rewrite | 4: the memory cue gives the answer | Which word means 'to catch sight of'? 听见 / 看 / 看见 |

Counts by skill: G1 keep 24, rewrite 3, delete 1; G2 keep 4, rewrite 1, delete 0; G3 keep 4, rewrite 1, delete 0; G4 keep 2, rewrite 3, delete 0; Q1 keep 6, rewrite 1, delete 0; Q2 keep 3, rewrite 2, delete 0; Q3 keep 5, rewrite 0, delete 0; Q4 keep 2, rewrite 3, delete 0

## items_location.json

| Item | Verdict | First failing line | New prompt |
|---|---|---|---|
| L1-c1 | keep | | |
| L1-c2 | keep | | |
| L1-c3 | keep | | |
| L1-c4 | keep | | |
| L1-r1 | keep | | |
| L1-r2 | rewrite | 4: the example 我的书 in the prompt shows the pattern of the answer | Which is 'your cat'? 你猫 / 你是猫 / 你的猫 |
| L1-w1 | keep | | |
| L1-w2 | rewrite | 7: a natural variant (他妈妈) is not accepted | (prompt as before; accepted answers: 他的妈妈/他妈妈) |
| L1-w3 | keep | | |
| L2-c1 | keep | | |
| L2-c2 | keep | | |
| L2-c3 | keep | | |
| L2-c4 | keep | | |
| L2-r1 | keep | | |
| L2-r2 | keep | | |
| L2-w1 | keep | | |
| L2-w2 | keep | | |
| L2-w3 | keep | | |
| L3-c1 | keep | | |
| L3-c2 | keep | | |
| L3-c3 | keep | | |
| L3-c4 | keep | | |
| L3-r1 | keep | | |
| L3-r2 | keep | | |
| L3-w1 | keep | | |
| L3-w2 | keep | | |
| L3-w3 | keep | | |
| L1-c5 | keep | | |
| L1-c6 | keep | | |
| L1-c7 | keep | | |
| L1-c8 | keep | | |
| L1-c9 | keep | (only the order of the options changed, TODO-6504 position rule) | |
| L1-c10 | keep | | |
| L1-c11 | delete | 3: asks what a particle is called (terminology), not how to use a word | |
| L1-c12 | keep | | |
| L1-c13 | keep | | |
| L1-c14 | keep | | |
| L1-c15 | keep | | |
| L1-c16 | keep | | |
| L1-c17 | keep | | |
| L1-r3 | rewrite | 4: the memory cue gives the answer | Which word means 'they' (all men or a mixed group)? 他 / 他们 / 她们 |
| L2-c5 | keep | | |
| L2-c6 | keep | | |
| L2-c7 | keep | | |
| L2-c8 | keep | | |
| L2-c9 | keep | | |
| L2-c10 | keep | | |
| L2-c11 | rewrite | 4: the prompt contains the answer (as in 中国) | Type the Chinese word for 'China'. |
| L2-c12 | keep | | |
| L2-c13 | keep | | |
| L2-c14 | keep | | |
| L2-r3 | rewrite | 4: the memory cue gives the answer | Which word means 'shop' (any kind of shop)? 书店 / 超市 / 商店 |
| L3-c5 | keep | | |
| L3-c6 | keep | | |
| L3-c7 | keep | | |
| L3-c8 | keep | | |
| L3-c9 | keep | | |
| L3-c10 | keep | | |
| L3-c11 | keep | | |
| L3-c12 | keep | | |
| L3-c13 | keep | | |
| L3-c14 | keep | | |
| L3-c15 | keep | | |
| L3-r3 | rewrite | 4: the memory cue gives the answer | Which word means 'there'? 前面 / 那儿 / 这儿 |

Counts by skill: L1 keep 19, rewrite 3, delete 1; L2 keep 18, rewrite 2, delete 0; L3 keep 20, rewrite 1, delete 0

## placement.json

| Item | Verdict | First failing line | New prompt |
|---|---|---|---|
| PL-1 | keep | (only the order of the options changed, TODO-6504 position rule) | |
| PL-2 | keep | (only the order of the options changed, TODO-6504 position rule) | |
| PL-3 | keep | | |
| PL-4 | keep | | |
| PL-5 | keep | | |

Counts by skill: C1 keep 1, rewrite 0, delete 0; G2 keep 1, rewrite 0, delete 0; L2 keep 1, rewrite 0, delete 0; P1 keep 1, rewrite 0, delete 0; V1 keep 1, rewrite 0, delete 0

## Totals by skill

| Skill | Keep | Rewrite | Delete |
|---|---|---|---|
| A1 | 16 | 3 | 0 |
| A2 | 5 | 0 | 0 |
| A3 | 16 | 1 | 0 |
| A4 | 1 | 4 | 0 |
| C1 | 6 | 2 | 0 |
| C2 | 1 | 4 | 0 |
| C3 | 1 | 7 | 0 |
| G1 | 24 | 3 | 1 |
| G2 | 5 | 1 | 0 |
| G3 | 4 | 1 | 0 |
| G4 | 2 | 3 | 0 |
| L1 | 19 | 3 | 1 |
| L2 | 20 | 3 | 0 |
| L3 | 20 | 1 | 0 |
| P1 | 5 | 3 | 0 |
| P2 | 1 | 5 | 0 |
| P3 | 1 | 5 | 0 |
| Q1 | 6 | 1 | 0 |
| Q2 | 3 | 2 | 0 |
| Q3 | 7 | 0 | 0 |
| Q4 | 2 | 3 | 0 |
| V1 | 5 | 1 | 0 |
| V2 | 15 | 3 | 1 |
| V3 | 2 | 3 | 0 |
| all | 187 | 62 | 3 |

## Second review (TODO-6509, TODO-6510, TODO-6511)

The independent review in `examples/apps/hsk1_tutor/docs/Hsk1ItemReview.md` (2026-12-03) was fixed in three slices. This section records every
change: the item or lesson, the finding (S1 to S5 are the systemic ones), and what it is now. A finding answered
without a change gives its reason. The item count stays 249: nothing was deleted or added in the first slice.

### Slice 1: TODO-6509 and TODO-6510 (must fix and S1 to S5)

**Mechanics.**

- Items have an optional `script` field. Every listening item has one (26 items) and its prompt is only the
  question (S4). `course_check` refuses a listening prompt, up to its last question mark, that prints the script.
- Accepted variants after the first answer are no longer annotated in `words`, so they may use words not yet taught
  (TODO-6509). The prompt, the options, the first answer and the script still are.
- `normalize_text` writes the standard equivalents of guide section 5 as one form: 哪里/哪儿, 这里/这儿, 那里/那儿,
  上面/上, 下面/下, 里面/里, 上边/上, 下边/下, 里边/里 and 外边/外面 (S3). Commas inside an answer were already
  ignored (、 ， ,); `engine_check` now pins it. A bare place phrase, a final 呢 and an optional 的 are listed as
  variants, because dropping 的 or 呢 everywhere would also accept 我书.
- New `course_check` rules (`course_validate_leaks.prime`): a listening item has a script and its prompt does not
  print it; the quick lesson numbered like the item contains no model answer (a phrase or sentence of Hanzi, or a
  tone-marked pinyin string; a single vocabulary entry is exempt, as a vocabulary lesson glosses its words on
  purpose); a choice answer is not the centroid of its options (every wrong option differs from it in one token,
  and in different places); a "pinyin of" item glosses only words the learner has met (a lesson up to the item's, or
  an example word of the pinyin guide: 妈 三 十 人 我 好 是 四 吗 的).

**Lessons changed so the example no longer matches an item (S1).**

| Lesson | Before | After |
|---|---|---|
| 1 | hear māma | hear bàba (P1-c2 is about māma) |
| 2 | sān, shān and xiān | sī, shī and xī (P2 items ask sān, sì, shì, shí) |
| 6 | 这本书, 那个杯子 | 这是我爸爸, 那是我妈妈, 你的家 (the V3 items ask 书, 杯子, 猫, 椅子) |
| 7 | 你叫什么名字？ | 他叫什么名字？ |
| 8 | 我喝茶, 她吃米饭 | 我看书, 她去商店 |
| 10 | 三本书, 一杯水, 两个人 | 四本书, 五杯茶, 三个学生 |
| 11 | 老师在学校里 | 爸爸在商店里 |
| 13 | 他喝了水 | 他看了书 |
| 15 | 明天上午九点, 今天五号 | 昨天下午三点, 明天十号, 我明天去商店 |
| 16 | 我想买两杯茶; put 多少 and 钱 after the thing | 我想买四本书; 书多少钱 asks the price of a book |
| 18 | the prose built 请 + 再 + 说 + 一遍 | 请说慢点, 我再看一遍: 再 and 遍 taught in another frame |
| 21 | 你有什么事？, 买东西 | 我今天有事, 好东西 |
| 22 | 看一下 | 听一下 (also answers G1-c21) |
| 23 | "Put the place first and 在 after it", as in 中国 | "The thing comes first, then 在, then the place"; no 中国 |
| 24 | 在外边 | 他在前面 |

Lesson 14 (我想去学校) and lesson 25 (我到学校了) keep their text: G4-w1 now asks 商店 and A3-c8 asks 他到家了.

**Items changed in slice 1.**

| Item | Finding | Change |
|---|---|---|
| P1-c1, P1-c2, P1-w1, P1-w2 | S4 script in the prompt | script field; prompt is the question only |
| P1-c4 | l1, l6: māma/māmā are invented, answer is the only unmarked option; S5 妈妈 not met | Which is the pinyin of 好 (good)? hǎo / hào / hē |
| P1-r1 | S5 好 | Which is the pinyin of 我 (I)? wǒ / wǔ / wèn |
| P2-c1 | S5 写 not met | Which is the pinyin of 是 (to be)? shì / sì / xǐ |
| P2-c2, P2-w1 | S4 | script field |
| P2-c3 | S5 吃 not met | Which is the pinyin of 三 (three)? xiān / shàng / sān |
| P2-r1 | S1 lesson 2 gave sān; S5 | Which is the pinyin of 四 (four)? xià / sì / shì |
| P2-w2 | l6: xiǔ is not a syllable | liù / jiù / jiǔ; script jiǔ |
| P3-c1, P3-w2 | prompt printed ní hǎo | script ní hǎo (ma); the prompt asks for the written pinyin. Tones are asked, so toneless answers stay refused (the review's nihao applies only where tones are not asked) |
| P3-c2 | reading sandhi is hearing without audio; bǔ invented | Type the pinyin of 谢谢 (thank you): xièxie |
| P3-c3 | same | Type the pinyin of 老师 (teacher): lǎoshī |
| P3-r1 | same; prompt named the syllable | Which is the pinyin of 你好? nǐ hǎo / nǐ hào / nǐ hē |
| P3-w1 | S4 | script bú shì; asks the written first syllable (bù) |
| V2-c1, V2-c2, V2-w1 | S4 | script field (V2-c2: the prompt says the sentence is about the speaker's mother) |
| V2-c12 | l4: lesson 21 gave 你有什么事 and the answer was an awkward gloss | Read: 他今天有什么事？ what he has to do today / what he will eat today / what he will buy today |
| Q1-c1, Q1-c2, Q1-w1 | S4 | script field |
| L1-c1 | S1 lesson 6's scene | You hold a cup and a chair stands across the room: which word points at the chair? |
| L1-c15 | l7 | also accepts 你们好 (punctuation was already ignored) |
| L2-w3, L3-w1 | S4 | script field |
| L2-c1, c2, c4, r2, w1, w2, PL-4 | S3 | bare place phrases (桌子上) and the 上面, 下面, 里面 forms listed; 上面 and the rest also match by normalization |
| L2-c11 | l4 lesson 23 said "as in 中国" | the example is removed from the lesson; the question stays (中国 was taught in lesson 5) |
| L2-c12, lesson 23 | l8 wrong rule | lesson text corrected (see the table above) |
| L3-c1 | S3 | 猫在哪里, 猫在哪儿呢, 猫在哪里呢, 猫呢 |
| L3-c4, L3-r2 | S3 | 在桌子下, 桌子下(面), 椅子上面有苹果 and the 一个 forms |
| L3-c12, L3-c13 | S3 | bare 这儿, 这里, 那儿, 那里, 这边, 那边 and the 就在 and 在这边 forms; 杯子在那里 is graded right |
| L3-c14 | S3 + S1 | 我在外面, 在外边, 在外面; lesson 24 no longer ends in 在外边 |
| C1-c1, C1-c2, C1-w2, C3-c2, C3-w2 | S4 | script field |
| C1-w1 | S2 centroid, S4 | 2x2 (tomorrow/today by afternoon/morning); script field |
| C2-c1 | S2 | 2x2 (tomorrow/today by morning/afternoon); lesson 15's example is gone |
| C2-c2 | S2 | 2x2 (shop/hospital by today/tomorrow), with the time said in plain English |
| C2-r1 | S1 | fixed by the lesson 15 change (the chunks 明天 / 上午 / 九点 are no longer the lesson's example) |
| C3-c1 | S2 | 2x2 (tomorrow/today by school/shop) |
| C3-c2 | S2 | 2x2 (shop/school by apples/tea); script field |
| C3-w1 | S2 | 2x2 (Friday/Saturday by afternoon/morning) |
| C3-w2 | S2: option set rebuilt | come/are at school by morning/afternoon; script field |
| SC1-a, SC2-a | S2 | 2x2 |
| A1-c2, A1-r1 | S1 lesson 7 | lesson example 他叫什么名字; A1-c2 also accepts 你的名字是什么 and 请问你叫什么名字 |
| A2-w2 | S3 | 上午我在学校学习 |
| A3-c1, A3-w1, SC1-b, SC2-b | S3 | 请问 forms and a final 呢 (哪里 by normalization); SC2-b adds 你现在在哪儿 |
| A3-c2, A4-c2 | S3 | 我想要一杯茶, 请给我一杯茶, 一杯茶 (and the price forms) |
| A3-w2 | S3 | 我想买两本书，多少钱 and 两本书(，)多少钱 |
| A4-c1, lesson 18 | l4, l9 | lesson teaches 再 and 遍 in 我再看一遍; the item asks 请再说一遍 (also 请您, 你能再说一遍吗, 请再说一次); the rationale no longer says "outside the syllabus" |
| A3-c8 | S1 | 他到家了: at home / on his way home / at school / on his way to school |
| A3-r2 | found by the new lesson rule (lesson 25 spelled 坐火车) | Which phrase means 'go by plane'? 开飞机 / 坐飞机 / 看飞机 |
| A4-w1 | S3 | 我喝茶，你喝什么 |
| SC1-c, SC2-c | S3 | the subject first and 我们 forms |
| G3-w2 | l4, l2: echoed the lesson and hinted | Say 'He ate an apple': 他吃了苹果 / 他吃苹果了 / 他吃了一个苹果 |
| G4-w1 | S1 | Say 'I want to go to the shop': 我想去商店 / 我要去商店 |
| G4-c1 | S3 | 这里/这儿能喝水吗, 我能在这里喝水吗, 我可以喝水吗, 可以喝水吗 |
| Q2-r1 | found by the new centroid rule | 2x2: 二杯水 / 两杯水 / 两个水 / 二个水 |
| Q2-w1, Q2-w2, Q2-c2, Q3-w2, G1-c2, G1-w2, G1-c21 | S1 | fixed by the lesson changes (10, 15, 8, 22) |
| Q4-c1 | l4, l7 | scene instead of "(the price)": You hold a cup in a shop; 杯子多少钱 (also 这个杯子多少钱, 这个多少钱, 多少钱) |
| Q4-r1 | l1, l6 odd one out | 杯子多少钱 / 这是什么杯子 / 这是谁的杯子 |
| Q4-w2 | S3 | 一个苹果多少钱, 这个苹果多少钱, 这个多少钱 |
| PL-1, PL-3 | S4; minor: option order | script field; 1 / 2 / 3 / 4 and 8 / 9 / 10 in their natural order |
| V3-c1, V3-c2 | S1 | fixed by the lesson 6 change: the example no longer shows 书 or 杯子 |

Answered without a change:

- **P3-c1 and P3-w2 accept 你好**: no. They ask for pinyin with tones, so Hanzi and toneless pinyin are not answers.
- **L3-r2 variants**: 椅子上面有苹果 is added to the data and also matches by normalization.
- **S5 for P3**: P3-c2 and P3-c3 are typed pinyin of words taught in lessons 4 and 5, so they are non-audio checks.

### Slice 2: TODO-6511 and TODO-6506 (should fix and minor)

Three items were deleted (246 items remain): L3-w3 (an English explanation of grammar, a reviewer item, l3), and
V2-c13 and V2-c14 (typed recall of 狗 and 衣服 duplicated V2-c8 and V2-c9; V3 owns recall).

| Item | Finding | Change |
|---|---|---|
| L1-w1 | two options naming the lesson's gloss | The speaker holds a cup that is hers: 这是我的杯子 / 那是我的杯子 / 这是你的杯子 / 那是你的杯子 (2x2) |
| L1-c5 | two options | What does 您 mean? polite you / everyday you / you, plural |
| L1-c6 | two options; 你好 and 你们好 would make 您好 the odd one out | 您好 / 你好 / 大家好 |
| L1-r1, L3-r1 | the prompt states the rule | the rule is removed; a scene says what to pick (L3-r1 keeps its two options 在 / 有: the contrast is binary) |
| L2-c3 | option B also answers | Scene: an apple under a chair. 苹果在椅子下 / 椅子在苹果下 / 苹果在椅子上 / 苹果椅子下 (the guide's swapped, wrong place word and missing 在 set) |
| L2-c6, c7, c8 | the answer is the longest option; the only 3-character place word taught is 电影院, so no same-length Hanzi options exist | read the word: What does 电影院 / 房间 / 书店 mean? with three English options each |
| L3-c2 | 桌子上有两杯 lacks the noun | removed; 桌子上有杯子 stays |
| L3-w3 | explanation in English | deleted (L3 keeps two withheld items) |
| L1-c16 | l7 | also accepts 老师好 |
| L3-c14 | l7 | done in slice 1 |
| L3-c5, c6, c7 | two options | here: 这儿 / 那儿 / 前面; there: 那里 / 这里 / 里面; this side: 那边 / 这边 / 外边. 哪儿 and 哪边 are not used as options: they would make the answer the odd one out |
| C2-w1, C2-w2 | add a wrong option that shares the key word | 2x2 on where and when |
| A1-c1 | l7 | 我的名字叫Anna added (case is ignored) |
| A1-c13 | l7 | 家人在中国 added |
| A2-c1 | l7 | 今天天气很热 added |
| A3-c5 | 出租车 is the only 3-character option | What does 出租车 mean? taxi / train / aeroplane |
| A4-r1 | come again and go home are not confusions | please say it again / please say it slowly / please look at it again (the lesson's own sentences) |
| C2-c2 | English wording | done in slice 1 |
| G1-c14, c19, c20, c22, G4-c2, Q4-w1 | l7 | 我要休息, 你在做什么呢, 我打开电视, 我要问你, 我要吃一个苹果, 我想要两杯茶 added |
| G1-c21 | l4 | answered in slice 1: lesson 22 now shows 听一下 |
| G1-c7 | two options | What happened? I saw him / I looked for him / I heard him |
| Q3-c2 | two options | 上午 / 下午 / 现在 |
| G2-w1 | l4 | Ask 'Is he a student?': 他是学生吗 |
| G2-c2 | terminology | You point at a man and ask who he is. Complete 他是___？ with one word |
| G2-r1 | two options | 这是什么 / 这是书吗 / 这是谁 |
| Q1-c3, Q1-r1 | broken English; 三 and 九 are easy to spot | read a room number: 三五八 (358 / 538 / 385 / 835), 七九 (79 / 97 / 77 / 99) |
| Q2-c1 | the menu hint | You order water for two people. Say 'two cups of water' in Chinese. |
| Q3-c1, Q3-r1 | echo lesson 15; Q3-r1 has two tiles | Q3-c1: answered by the lesson 15 change (明天九点 is no longer shown). Q3-r1: 四点 / 明天 / 下午 for 明天下午四点 (后天 is not taught) |
| P1-c2, P2-c2 | keep as listening items only | unchanged: they are listening items with scripts |
| V2-c5 | 手机 is the odd one out among the 电 words; adding 电视 would not fix it | What does 手机 mean? mobile phone / computer / television / telephone |
| V2-c8, V2-c9 | 人 and 事 are weak wrong options | 猫 / 狗 / 它 and a sentence: 我想买衣服 What does the writer want to buy? clothes / a phone / a computer |
| V3-r1 | 书 is the only one-character option | Which character means 'book'? 家 / 书 / 人 |
| V3-c1, V3-c2, V2-c15 | lesson spelled the answer | answered in slice 1 (lessons 6 and 21) |
| PL-1, PL-3 | minor: natural order | done in slice 1 |
| PL-2 | minor: two options | a woman / a man / the speaker |
| G3-c2 | minor: 他没是学生 | kept (it is the one-place mistake of 没 for 不) with a third option 他不学生 |
| A2-r1 | minor: terminology in the rationale | rewritten without "topic" and "comment" |
| G1-r2 | minor: unclear English | Which word means 'to see' (the sight reaches you)? |
| L1-r3 | minor: 他 is not "they" | 他们 / 她们 / 我们 |
| L1-c3 | TODO-6506 | third option 她是我老师 |
| L1-c4 | TODO-6506 | 2x2 with 椅子 (这是杯子 / 那是杯子 / 这是椅子 / 那是椅子) |
| L1-w3 | TODO-6506 | third option: the speaker |
| L1-c12, L1-c13 | TODO-6506 | 好 (contains 女) and 女儿 as the lookalike third options |
| P1-c1 | TODO-6506 | third clip C (mà); options Clip A / Clip B / Clip C |
| L2-c9, L3-c11 | TODO-6506 | the question is now where the writer is, with three places |
| L2-w3 | TODO-6506 | 2x2: on or under the chair or the table |
| L3-c3 | TODO-6506 | third option 桌子在书上 |
| L3-w1 | TODO-6506 | third option: a cat |
| C1-c1, C1-c4 | TODO-6506 | 2x2 (one or two cups; today or tomorrow) |
| C1-c3, C1-w2, C3-c3 | TODO-6506 | third option: at school, his, water |
| V2-c13, V2-c14 | minor: duplicates | deleted |

Two-option items that stay (TODO-6506): P1-c2 (neutral or full tone), V2-c2 (他 or 她: 它 is taught in lesson 20), L1-c1
and L1-r1 (这 or 那: no third word is taught yet), L3-r1 (在 or 有), C1-c2 and C1-r1 (yes or no) and A3-c7 (who comes by train:
we or they). The confusion in each is binary and a third option would be invented.

Answer positions were rebalanced for the skills the new options touched (P1, V2, L2, Q1, A3) by reordering the
options, and the items' option order in the data means nothing: the tutor shuffles them when shown.

## New items (TODO-6524)

Ninety difficulty 3 check items were added on 2026-12-04 so that every skill and modality that can be done without
audio has at least three checks that support level 4 (a typed, rubric or order item of difficulty 3 or more): two earn
level 4 and a third, new one earns level 5. Reading skills got typed reading items (a cloze with one blank, a repair of
a learner's wrong sentence, or a short text with a one-word or digit answer) because a choice item stops at level 3.
`course_validate_levels.prime` now fails the course when a required modality that can be done now has fewer than three
such checks. Section 9 of `examples/apps/hsk1_tutor/docs/Hsk1QuestionGuide.md` was run on every item; each row records the result.

Notes that apply to the whole batch:

- Line 1: no answer can be found without the skill. Digit and one-word English answers are open (a guess is not a
  choice), the cloze blanks are words the prompt does not show, and the repair items reorder or replace characters.
  Two yes or no reading items were dropped for failing this line (V2 and C2) and replaced by one-word answers.
- Line 5: every item's words are introduced by its lesson (the course check enforces it); the pinyin items use the
  guide's example words and gloss them.
- Line 7: typed answers list the natural variants (with or without the subject, 在 with the place, 一点 variants).
  English answers list the plain variants (`the hospital`, `at the hospital`). Pinyin answers accept tone marks or
  numbers; the grader ignores spaces and case.
- Line 10: none of the items needs audio.
- Two items were rewritten during review: A4 "ask them to speak slowly" taught the answer verbatim in its quick lesson
  (lesson 18), so it became "apologise and ask them to say it once more"; P1 "pinyin of 妈" used a character the
  vocabulary has only in 妈妈, so it became 的.
- Items were chosen from words of the lessons the skill's earlier checks already use (see TODO-6525 about the guard that
  teaches at most nine lessons before the first question).

| Item | Skill and modality | Prompt | First accepted answer | Checklist |
|---|---|---|---|---|
| P1-c5 | P1 reading | Type the pinyin of 我 (I, me), with tone marks or numbers. | wǒ | 1 to 10 pass (10 n/a) |
| P1-c6 | P1 reading | Type the pinyin of 四 (four), with tone marks or numbers. | sì | 1 to 10 pass (10 n/a) |
| P1-c7 | P1 reading | Type the pinyin of 的 (the word that shows possession), with tone marks or numbers. | de | 1 to 10 pass (10 n/a) |
| P2-c4 | P2 reading | Type the pinyin of 三 (three), with tone marks or numbers. | sān | 1 to 10 pass (10 n/a) |
| P2-c5 | P2 reading | Type the pinyin of 人 (person), with tone marks or numbers. | rén | 1 to 10 pass (10 n/a) |
| P2-c6 | P2 reading | Type the pinyin of 是 (to be), with tone marks or numbers. | shì | 1 to 10 pass (10 n/a) |
| P3-c4 | P3 reading | Type the pinyin of 学生 (student), with tone marks or numbers. | xuéshēng | 1 to 10 pass (10 n/a) |
| P3-c5 | P3 reading | Type the pinyin of 朋友 (friend), with tone marks or numbers. | péngyou | 1 to 10 pass (10 n/a) |
| P3-c6 | P3 reading | Type the pinyin of 再见 (goodbye), with tone marks or numbers. | zàijiàn | 1 to 10 pass (10 n/a) |
| V1-c3 | V1 reading | Read: 我去学校。 Type the same sentence for "we". | 我们去学校 | 1 to 10 pass (10 n/a) |
| V1-c4 | V1 reading | Read: 他喝茶。 Type the same sentence for "they" (a group of men). | 他们喝茶 | 1 to 10 pass (10 n/a) |
| V1-c5 | V1 reading | Read: 你来吗？ Type the same question for "you" (several people). | 你们来吗 | 1 to 10 pass (10 n/a) |
| V2-c16 | V2 reading | Read: 我在看电话。 It should say "I am watching TV". Type the sentence correctly. | 我在看电视 | 1 to 10 pass (10 n/a) |
| V2-c17 | V2 reading | Read: 这是我的狗。它在椅子下面。 What is under the chair? Type one English word. | dog | 1 to 10 pass (10 n/a) |
| V2-c18 | V2 reading | Read: 他今天有事，不去学校。 Where does he not go today? Type one English word. | school | 1 to 10 pass (10 n/a) |
| V2-c19 | V2 production | Say in Mandarin: "My phone is on the table." | 我的手机在桌子上 | 1 to 10 pass (10 n/a) |
| V2-c20 | V2 production | Say in Mandarin: "I do not have a computer." | 我没有电脑 | 1 to 10 pass (10 n/a) |
| V3-c3 | V3 production | Complete in Chinese: 我喜欢吃___。 (apple) | 苹果 | 1 to 10 pass (10 n/a) |
| V3-c4 | V3 production | Complete in Chinese: 他在喝___。 (tea) | 茶 | 1 to 10 pass (10 n/a) |
| V3-c5 | V3 production | Complete in Chinese: 她在___工作。 (hospital) | 医院 | 1 to 10 pass (10 n/a) |
| G1-c25 | G1 reading | A learner wrote 我学生是 for "I am a student". Type the sentence correctly. | 我是学生 | 1 to 10 pass (10 n/a) |
| G1-c26 | G1 reading | Complete: 我们___是学生。 (we are all students) | 都 | 1 to 10 pass (10 n/a) |
| G1-c27 | G1 reading | Complete: 他喝茶，我___喝茶。 (I drink tea too) | 也 | 1 to 10 pass (10 n/a) |
| G2-c3 | G2 production | You hold an unfamiliar thing. Ask a friend "What is this?" in Mandarin. | 这是什么 | 1 to 10 pass (10 n/a) |
| G2-c4 | G2 production | Ask a new classmate "Are you Chinese?" in Mandarin. | 你是中国人吗 | 1 to 10 pass (10 n/a) |
| G2-c5 | G2 production | Ask "Who is your teacher?" in Mandarin. | 你的老师是谁 | 1 to 10 pass (10 n/a) |
| G3-c3 | G3 production | Say in Mandarin: "He did not go to school." | 他没去学校 | 1 to 10 pass (10 n/a) |
| G3-c4 | G3 production | Say in Mandarin: "She drank a cup of tea." | 她喝了一杯茶 | 1 to 10 pass (10 n/a) |
| G3-c5 | G3 production | Say in Mandarin: "My friend does not have a cat." | 我的朋友没有猫 | 1 to 10 pass (10 n/a) |
| G3-c6 | G3 reading | Complete: 我有书，他___书。 (he does not have any) | 没有 | 1 to 10 pass (10 n/a) |
| G3-c7 | G3 reading | A learner wrote 我不有猫 for "I do not have a cat". Type the sentence correctly. | 我没有猫 | 1 to 10 pass (10 n/a) |
| G3-c8 | G3 reading | Complete: 他吃___米饭。 (he ate rice) | 了 | 1 to 10 pass (10 n/a) |
| G4-c3 | G4 production | Say in Mandarin: "I do not want to go to school." | 我不想去学校 | 1 to 10 pass (10 n/a) |
| G4-c4 | G4 production | Ask a friend "Can you come tomorrow?" in Mandarin. | 你明天能来吗 | 1 to 10 pass (10 n/a) |
| G4-c5 | G4 production | A friend asks 你想吃什么？ Say you want to eat rice. | 我想吃米饭 | 1 to 10 pass (10 n/a) |
| Q1-c5 | Q1 production | A hotel room is number 428. Type it in Chinese numerals, digit by digit. | 四二八 | 1 to 10 pass (10 n/a) |
| Q1-c6 | Q1 production | A phone number ends in 6, 0, 9. Type those three digits in Chinese numerals. | 六零九 | 1 to 10 pass (10 n/a) |
| Q1-c7 | Q1 production | A bus is number 135. Type it in Chinese numerals, digit by digit. | 一三五 | 1 to 10 pass (10 n/a) |
| Q1-c8 | Q1 reading | Read: 七二九. Type this room number in digits. | 729 | 1 to 10 pass (10 n/a) |
| Q1-c9 | Q1 reading | Read: 九零六. Type this room number in digits. | 906 | 1 to 10 pass (10 n/a) |
| Q1-c10 | Q1 reading | Read: 八一四. Type this bus number in digits. | 814 | 1 to 10 pass (10 n/a) |
| Q2-c3 | Q2 production | Say in Mandarin: "I have two books." | 我有两本书 | 1 to 10 pass (10 n/a) |
| Q2-c4 | Q2 production | Say in Mandarin: "I drink two cups of water." | 我喝两杯水 | 1 to 10 pass (10 n/a) |
| Q2-c5 | Q2 production | Say in Mandarin: "There are four people in my family." | 我家有四个人 | 1 to 10 pass (10 n/a) |
| Q2-c6 | Q2 reading | Complete with the measure word: 他喝两___水。 (two cups of water) | 杯 | 1 to 10 pass (10 n/a) |
| Q2-c7 | Q2 reading | Complete with the measure word: 我们有五___人。 (five people) | 个 | 1 to 10 pass (10 n/a) |
| Q2-c8 | Q2 reading | Read: 我有两本书，他有三本书。 How many books do they have in all? Type the digit. | 5 | 1 to 10 pass (10 n/a) |
| Q3-c3 | Q3 production | Say in Mandarin: "I go to school at eight in the morning." | 我上午八点去学校 | 1 to 10 pass (10 n/a) |
| Q3-c4 | Q3 production | Say in Mandarin: "Yesterday afternoon I was at the shop." | 昨天下午我在商店 | 1 to 10 pass (10 n/a) |
| Q3-c5 | Q3 production | Ask in Mandarin: "What day of the week is it today?" | 今天星期几 | 1 to 10 pass (10 n/a) |
| Q3-c6 | Q3 reading | Read: 明天下午三点，我在医院。 At what hour? Type the digit. | 3 | 1 to 10 pass (10 n/a) |
| Q3-c7 | Q3 reading | Read: 今天五号，明天___号。 Type the missing number in Chinese. | 六 | 1 to 10 pass (10 n/a) |
| Q3-c8 | Q3 reading | Read: 昨天星期四，今天星期___。 Type the missing number in Chinese. | 五 | 1 to 10 pass (10 n/a) |
| Q4-c3 | Q4 production | In a shop, say "I want to buy two cups." | 我想买两个杯子 | 1 to 10 pass (10 n/a) |
| Q4-c4 | Q4 production | Ask in Mandarin: "How much are three apples?" | 三个苹果多少钱 | 1 to 10 pass (10 n/a) |
| Q4-c5 | Q4 production | Say in Mandarin: "This book is ten yuan." | 这本书十块钱 | 1 to 10 pass (10 n/a) |
| C1-c5 | C1 reading | Read: 他今天上午在学校，下午去商店。 Where is he in the morning? Type one English word. | school | 1 to 10 pass (10 n/a) |
| C1-c6 | C1 reading | Read: 我想买两本书和一杯茶。 How many books does the writer want to buy? Type the digit. | 2 | 1 to 10 pass (10 n/a) |
| C1-c7 | C1 reading | Read: 她昨天去了医院，今天在家。 Where is she today? Type one English word. | home | 1 to 10 pass (10 n/a) |
| C2-c3 | C2 reading | Read: 明天下午我不在学校，我在商店。 Where is the writer tomorrow afternoon? Type one English word. | shop | 1 to 10 pass (10 n/a) |
| C2-c4 | C2 reading | Read: 明天星期五，我们九点在学校。 At what hour? Type the digit. | 9 | 1 to 10 pass (10 n/a) |
| C2-c5 | C2 reading | Read: 商店里有苹果，没有茶。 What does the shop not have? Type one English word. | tea | 1 to 10 pass (10 n/a) |
| C3-c4 | C3 reading | Read: 明天上午我在学校，下午去医院。 Where is the writer tomorrow afternoon? Type one English word. | hospital | 1 to 10 pass (10 n/a) |
| C3-c5 | C3 reading | Read: 我星期四去商店，星期五去医院。 On which day does the writer go to the hospital? Type the day as a digit (Monday is 1). | 5 | 1 to 10 pass (10 n/a) |
| C3-c6 | C3 reading | Read: 我在学校，他在医院。 Where is he? Type one English word. | hospital | 1 to 10 pass (10 n/a) |
| A1-c16 | A1 production | Say in Mandarin: "This is my friend. He is a student." | 这是我的朋友，他是学生 | 1 to 10 pass (10 n/a) |
| A1-c17 | A1 reading | Read: 我有一个姐姐和两个弟弟。 How many younger brothers does the writer have? Type the digit. | 2 | 1 to 10 pass (10 n/a) |
| A1-c18 | A1 reading | Read: 我家有爸爸、妈妈、哥哥和我。 How many people are in the family? Type the digit. | 4 | 1 to 10 pass (10 n/a) |
| A1-c19 | A1 reading | Complete: 我有两个姐姐，没有___。 (I have no older brother) | 哥哥 | 1 to 10 pass (10 n/a) |
| A2-c3 | A2 production | Say in Mandarin: "It is cold tomorrow." | 明天很冷 | 1 to 10 pass (10 n/a) |
| A2-c4 | A2 production | Say in Mandarin: "I do not like drinking water." | 我不喜欢喝水 | 1 to 10 pass (10 n/a) |
| A2-c5 | A2 production | Say in Mandarin: "I go to the hospital in the afternoon." | 我下午去医院 | 1 to 10 pass (10 n/a) |
| A3-c14 | A3 reading | Read: 我坐火车去学校。 How does the writer go to school? Type one English word. | train | 1 to 10 pass (10 n/a) |
| A3-c15 | A3 reading | Complete: 他___出租车回家。 (he takes a taxi home) | 坐 | 1 to 10 pass (10 n/a) |
| A3-c16 | A3 reading | Complete: 我们___车去商店。 (we drive to the shop) | 开 | 1 to 10 pass (10 n/a) |
| A4-c3 | A4 production | You did not catch what a friend said. Apologise and ask them to say it once more, in Chinese. | 对不起，请再说一遍 | 1 to 10 pass (10 n/a) |
| A4-c4 | A4 production | A friend asks 你叫什么名字？ Say your name is Anna (write it in letters) and ask "and you?". | 我叫Anna，你呢 | 1 to 10 pass (10 n/a) |
| L1-c18 | L1 production | Say in Mandarin: "That is her cat." | 那是她的猫 | 1 to 10 pass (10 n/a) |
| L1-c19 | L1 production | Say in Mandarin: "This is not my book." | 这不是我的书 | 1 to 10 pass (10 n/a) |
| L1-c20 | L1 production | Ask in Mandarin: "Is that your cup?" | 那是你的杯子吗 | 1 to 10 pass (10 n/a) |
| L1-c21 | L1 reading | A learner wrote 这是书我的 for "This is my book". Type the sentence correctly. | 这是我的书 | 1 to 10 pass (10 n/a) |
| L1-c22 | L1 reading | Complete: 这是我的杯子，那是___杯子。 (that one is hers) | 她的 | 1 to 10 pass (10 n/a) |
| L1-c23 | L1 reading | Read: 这是我的杯子，那是她的书。 What is hers? Type one English word. | book | 1 to 10 pass (10 n/a) |
| L2-c15 | L2 reading | A learner wrote 猫在下椅子 for "The cat is under the chair". Type the sentence correctly. | 猫在椅子下 | 1 to 10 pass (10 n/a) |
| L2-c16 | L2 reading | Complete: 水在杯子___。 (in) | 里 | 1 to 10 pass (10 n/a) |
| L2-c17 | L2 reading | Complete: 猫在椅子___。 (behind) | 后面 | 1 to 10 pass (10 n/a) |
| L3-c16 | L3 production | Ask in Mandarin: "What is on the table?" | 桌子上有什么 | 1 to 10 pass (10 n/a) |
| L3-c17 | L3 reading | Complete: 杯子里___水。 (there is) | 有 | 1 to 10 pass (10 n/a) |
| L3-c18 | L3 reading | Complete the question: 桌子上有___？ (what) | 什么 | 1 to 10 pass (10 n/a) |
| L3-c19 | L3 reading | Read: 杯子里有水，桌子上有书。 What is in the cup? Type one English word. | water | 1 to 10 pass (10 n/a) |

## Explanation prompts (TODO-6449 review, 2026-12-04)

The explanation prompt, rubric criteria and model answer that TODO-6449 added to `course/course.json` (one per skill) were
read against `examples/apps/hsk1_tutor/docs/Hsk1QuestionGuide.md`: a prompt must ask the learner to use Chinese (write or contrast real
sentences or words), not recite terminology, and the model must be correct Chinese made of words the course teaches.
Seventeen skills changed; all models were checked for correct Chinese and pinyin.

| Skill | Verdict | First failing point | New ask |
|---|---|---|---|
| P1 | rewrite | asked why tone matters, a rule recited in English | Give two real words that differ only in tone (mā, mǎ) with their meanings and say how to find out which one a friend means |
| P2 | rewrite | asked what to look at in the pinyin, about notation only | Say how to tell 是 and 四 apart in pinyin and write a sentence with each |
| P3 | keep | contrasts how the real word 你好 is said and written; the model is correct (nǐ hǎo is said ní hǎo) |  |
| V1 | keep | about real characters and real confusions (他 and 她, 大 and 太); the model is correct |  |
| V2 | keep | about the parts of real words (手机, 电脑); the model is correct |  |
| V3 | rewrite | a strategy in English with no Chinese | Say what to do and write a Chinese sentence that gets the idea across with known words |
| G1 | rewrite | did not ask for a sentence | Write one sentence about what you are and one about how you are, and say why only one has 是 |
| G2 | rewrite | did not ask for the questions | Write "Are you a student?" and "Who is he?" in Chinese |
| G3 | rewrite | asked for a difference between two given sentences | Say "I am not a student" and "I do not have a book" and why the negatives differ |
| G4 | keep | asks for a real sentence and a contrast of 想 and 要; the model is correct |  |
| L1 | rewrite | handed over both sentences | Say "my book" and "my mother" in Chinese and why only one needs 的 |
| L2 | rewrite | handed over both sentences | Tell where a book is and what is on a table, and say why the sentences start differently |
| L3 | keep | asks for two real questions and their difference; the model is correct |  |
| Q1 | rewrite | asked for 12, 20 and 21, which no lesson teaches (the numbers stop at 十) | Write 2 when counting and "two people" and say when 二 and when 两 |
| Q2 | rewrite | said "not 三人", which is acceptable in formal Chinese | Write "three people", "one book" and "one cup of water" and say what goes between the number and the noun |
| Q3 | rewrite | the model used 上课 and 半, which no lesson teaches | Say "On Friday at three in the afternoon I go to the shop" and where the time goes |
| Q4 | keep | asks for a real question and an order; the model is correct |  |
| C1 | rewrite | a listening strategy in English | Pick out the time and the place of 明天下午三点我去商店，你来吗？ in Chinese and say what is asked |
| C2 | rewrite | a reading strategy in English | Find the time and the place in 我昨天去了医院，今天在家。 and write them in Chinese |
| C3 | rewrite | a general strategy in English | Write where the writer is in the morning and in the afternoon of a two-part message, in Chinese |
| A1 | fix model | the model used 美国人 and 四口人, words no lesson teaches | Model: 我是中国人 and 我家有四个人 |
| A2 | fix model | the model used 每天, which no lesson teaches | Model: 我上午八点去学校 |
| A3 | keep | asks for real requests; the model is correct |  |
| A4 | fix criteria and model | the criteria and model used 我不明白 and an untaught phrase | Criteria and model now use 请再说一遍, 请说慢一点 and 你呢 |
