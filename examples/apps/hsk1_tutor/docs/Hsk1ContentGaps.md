# StepByStep: content gaps (audit of 2026-12-04, numbers of 2026-12-07)

What each course file holds against what the plans promise (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md, Hsk1WordGroupsPlan.md,
Hsk1SentencePracticePlan.md, Hsk1WordPagePlan.md, Hsk1QuestionGuide.md, course/licenses/README.md). The numbers are the
output of `python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py --gaps` (under half a second); rerun it for the current state. The plain
check still reports 0 problems: every gap below is missing content, not wrong content. Status: implementation note.

## 1. The numbers

| File and field | Filled | Of | Plan says |
|---|---|---|---|
| vocabulary.json, pictures drawn | 124 | 124 picture words | one per picture word |
| vocabulary.json, categories | 309 | 309 | full |
| vocabulary.json, part of speech | 309 | 309 | WordGroupsPlan section 2 (TODO-6555, done) |
| vocabulary.json, contrast pair | 183 | 185 contrast words | WordGroupsPlan section 2 (TODO-6556, done); 些 and 边 have no honest pair (section 2) |
| words that are the target of a sentence | 304 | 309 | every content word of a complete group has 3 per band; the 5 others are the particles 的 了 呢 们 (never targets, SentencePracticePlan section 6) and 些 (never alone) |
| words in no item and in no group line | 0 | 309 | every word practised (TODO-6408, TODO-6409) |
| characters.json, told origin | 126 | 250 | 124 say "origin lost" by design where the source has none for the simplified shape |
| groups.json, contentComplete | 29 | 29 | all 29 |
| groups.json, words in complete groups | 309 | 309 | 309 |
| groups.json, native review | 0 | 29 | TODO-6563 |
| band shortfalls of complete groups | 0 missing | 20 exempt | the EXEMPT reasons stand |
| slots.json, words with a rule | 309 | 309 | every word of a complete group (TODO-6620, done) |
| usage.json, words with a note | 136 | 80 to 120 | WordPagePlan section 2; all 119 pitfall-class words have one |
| items, skills at 2 checks, 1 remediation, 2 withheld | 24 | 24 | full |
| placement, skills probed | 5 | 24 | five items by design (the brief's five-question placement) |
| templates.json, grading categories with a slot | 23 | 25 | per-category variety (SentencePracticePlan section 7); particle and preposition cannot be a slot honestly |
| traditional.json, words / characters | 140 / 89 | 139 / 89 | full |
| script_notes.json, patterns / merged characters | 7 / 7 | 7 / 9 | 发 and 干 are not course characters |
| confusables.json, look-alike groups | 3 | 7 | 4 of the listed groups use characters that are not course characters |
| taiwan.json | 14 | 140 words differ | only what is certain; not a gap |
| approved_pairs.json | 0 | - | nothing flagged has been read by a reviewer yet |

Group table (words, written sentences per band, story lines, questions, pictures): all 29 groups are complete (309 words,
a story and questions each; 124 pictures). Sentences per band, from the report: me-and-you and numbers hold only lists
(0 sentences, TODO-6560), greetings 21/0/0, people 29/0/15, very-also-all 76/85/67, this-and-that 23/25/18, questions
36/26/20, names-countries 52/24/23, counting-things 18/18/13, having 50/39/36, family 36/30/32, days-dates 40/30/27,
clock-time 26/14/17, parts-of-day 31/20/18, everyday-actions 42/32/25, daily-routine 46/36/31, food-drink 49/33/34,
meals-liking 44/28/23, wants-abilities 64/29/29, shopping 69/35/37, places-town 36/35/32, where-things-are 40/31/24,
here-there 42/36/28, getting-around 39/23/23, school-years 32/27/21, class-writing 33/28/22, work-leisure 32/23/21,
describing 38/30/27 and weather-health 39/27/25.

Items: every skill has at least 2 checks, 1 remediation item and 2 withheld items (G1 27 checks, A1 22, L1 23, A4 5);
checks per lesson run from 4 (lesson 3) to 21 (lesson 22), none is empty. Slot rules: every word has one (111 rules).
Usage notes: all 119 words in a pitfall class (measure, modal, particle, adverb, question, preposition, conjunction,
locative, pronoun and the plan's named cases) have a note or a comparison; 136 words in all. Templates: 33 templates,
slots by category person 27, drink 5, number 5, place 4, quality 3, time 3, food 2, action 2 and one each of abstract,
adverb, animal, conjunction, expression, language, locative, measure, media, modal, object, pronoun, quantity, question
and vehicle.

Sentence targets (2026-12-07): the 5 words that no sentence targets are the particles 的, 了, 呢 and 们, which the plan
never makes targets (they are practised as contrast pairs, and the band check leaves them out), and 些, which never stands
alone (EXEMPT in the check). 件, 只 and 些 have no sentence in their own group (counting-things): its scope has people as
the only nouns, so 件 and 只 get their lines in having (一件事, 一只猫) and describing (这件衣服), and the word page shows
those (`example_group_of`). Nothing was added for them.

## 2. What "full" means, and the leaves

| Gap | Full means | Size | Leaf |
|---|---|---|---|
| Groups 1 and 5 hold lists only | sentences in all three bands, as groups 2 to 4 | 2 groups | TODO-6560 (open) |
| Groups 6 to 10 | examples in 3 bands, story, 2 or 3 questions, 9 pictures, `contentComplete` | 5 groups, 49 words | TODO-6561 (done) |
| Groups 11 to 15 | same | 5 groups, 54 words, 18 pictures | TODO-6706 (done) |
| Groups 16 to 20 | same | 5 groups, 55 words, 29 pictures | TODO-6707 (done) |
| Groups 21 to 25 | same | 5 groups, 48 words, 23 pictures | TODO-6708 (done) |
| Groups 26 to 29 | same | 4 groups, 36 words, 21 pictures | TODO-6709 (done) |
| Slot rules, groups 6 to 14 | a rule for each word the grader would call unsure | 92 of 92 words | TODO-6710 (done) |
| Slot rules, groups 15 to 22 | same | 86 of 86 words | TODO-6711 (done) |
| Slot rules, groups 23 to 29 | same | 64 of 64 words | TODO-6712 (done) |
| Usage notes, measure, time-measure and place words | a note for each word with a real learner mistake | 34 words, perhaps 15 notes | TODO-6713 (done); the last pronoun, locative and measure words 2026-12-07 |
| Usage notes, adverbs, particles, question words | same | 15 words, perhaps 10 notes | TODO-6714 (done) |
| Templates for the other categories | each category a learner practises fills a template slot | 23 of 25 categories, 33 templates | TODO-6715 (done); 10 more 2026-12-07 |
| Native review of groups 6 to 29 | reviewedBy and reviewedOn on every group | 24 groups, a person | TODO-6716 |
| Part of speech | `pos` on every entry, shown on the word page | 309 entries | TODO-6555 (done) |
| Contrast pairs | a pair on the page of each contrast word | 183 of 185 entries | TODO-6556 (done); 些 and 边 skipped, see below |
| Words no item practises | an item or a group line for each word | the 27 taught words are TODO-6408; the rest are the words of groups 6 to 29, so they close with the group leaves | TODO-6408, TODO-6409 (done) |
| Native review of groups 1 to 5 and of the tags | as above | 5 groups, all sentence tags | TODO-6563, TODO-6612 (open) |
| Native review of the 2026-12-07 pairs, notes and templates | a reader for each | 140 pairs, 14 notes, 10 templates | TODO-6888 (deferred) |
| Report row for sentence targets | reads full when only by-design words are missing | 1 row | TODO-6886 (open) |
| Template English for language words | "I can speak Chinese." | 1 template | TODO-6887 (open) |
| Audio for listening items | a played sound | all listening items | TODO-6438, TODO-6446 (deferred) |

Contrast words with no pair (2026-12-07): 些 and 边. 些 never stands alone at this level (it is only inside 一些, 这些,
那些, 有些 and 哪些, words of their own with pairs), and 边 only turns 前, 后, 里 and 下 into place words (前边); 前 and
前边 mean the same here, so a pair would show a spelling and no meaning. Pairs for words whose own group lacks the words
sit in the first later group that has them: 几 in days-dates, 哪 in names-countries (哪国人), 一些, 本, 件 and
只 in having, 晚 and 时候 in everyday-actions, 多少 in shopping, 没, 遍, 杯, 小时, 时间 and 开 in places-town, 住 in
where-things-are and 国 in getting-around (回国).

Not gaps. Characters with "origin lost" (124 of 250): the plan keeps these on purpose (the licence note: the source has none,
or it is not reliable for the simplified shape). The 20 EXEMPT band entries (零 short, 再 short and medium, 见, 口 short, 些, 遍, 没, 岁, 日, 年 and 分 short) are explained in
the check and shrink as the groups that hold their verbs complete. Placement stays five items. The missing merged characters
(发, 干) and look-alike groups (天夫, 土士, 己已, plus 日曰 where 曰 is not a course character) are listed in the word page
plan but are not characters of the 309 words, so no note is wanted until they are. The usage plan's 再/又 comparison cannot be
written either, because 又 is not a course word (the file compares 几/多少 instead). `approved_pairs.json` stays empty until
a reviewer has read flagged slot pairs (TODO-6620).

Order: the content slices run in sequence, since each follows the format of the one before (TODO-6561, then TODO-6706 to
TODO-6709). The slot-rule leaves follow the content of their groups. The two usage-note leaves and the part-of-speech leaf
are independent and can run now.

Decisions of 2026-12-04 (TODO-6786, 6781, 6726, 6710 to 6712, 6620):

- 多 and 少 are `quality quantity` (人很多, 水太少了), 病 is `abstract action` (我病了) and 下 is `locative action` (下雪了), with
  the glosses "illness; to be ill" and "under, below; to fall (rain, snow)". They were already in groups with three
  sentences per band; the sentence check no longer needs its `SENTENCE_CARRIER_WORDS` workaround for them.
- Every word of every group now has a slot rule (309 of 309). The rules were written to accept the natural pairs and to
  refuse the odd ones (听 苹果, 说 水, 穿 手机, 一 口 苹果), and the course check fails a rule that refuses a pair the
  course's own lines use. SLOT_ACCEPT and SLOT_REFUSE list the new frames. `approved_pairs.json` is unchanged.
