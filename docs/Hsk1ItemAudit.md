# HSK 1 Item Audit (TODO-6505)

Every item of `examples/apps/hsk1_tutor/course/items_*.json` and `placement.json` was read against the checklist in
`docs/Hsk1QuestionGuide.md` section 9, on 2026-12-03. The verdict is **keep**, **rewrite** (the same skill, item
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
