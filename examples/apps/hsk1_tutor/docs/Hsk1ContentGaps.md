# StepByStep: content gaps (audit of 2026-12-04, numbers of 2026-12-07)

What each course file holds against what the plans promise (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md, Hsk1WordGroupsPlan.md,
Hsk1SentencePracticePlan.md, Hsk1WordPagePlan.md, Hsk1QuestionGuide.md, course/licenses/README.md). The numbers are the
output of `python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py --gaps` (under half a second); rerun it for the current state. The plain
check still reports 0 problems: every gap below is missing content, not wrong content. Status: implementation note.

## 1. The numbers

| File and field | Filled | Of | Plan says |
|---|---|---|---|
| vocabulary.json, pictures drawn | 124 | 124 picture words | one per picture word |
| vocabulary.json, categories | 311 | 311 | full |
| vocabulary.json, part of speech | 311 | 311 | WordGroupsPlan section 2 (TODO-6555, done) |
| vocabulary.json, contrast pair | 185 | 187 contrast words | WordGroupsPlan section 2 (TODO-6556, done); 些 and 边 have no honest pair (section 2) |
| content words that are the target of a sentence | 300 | 300 | every content word of a complete group has 3 per band; the row leaves out the particles 吗 呢 的 了 吧 们 (SentencePracticePlan section 6) and the words EXEMPT in every band, 见 外 些 没 遍 (TODO-6886) |
| words in no item and in no group line | 0 | 311 | every word practised (TODO-6408, TODO-6409) |
| characters.json, told origin | 126 | 250 | 124 say "origin lost" by design where the source has none for the simplified shape |
| groups.json, contentComplete | 29 | 29 | all 29 |
| groups.json, words in complete groups | 311 | 311 | 311 |
| groups.json, native review | 0 | 29 | TODO-6563 |
| band shortfalls of complete groups | 0 missing | 22 exempt | the EXEMPT reasons stand |
| slots.json, words with a rule | 311 | 311 | every word of a complete group (TODO-6620, done) |
| usage.json, words with a note | 138 | 80 to 120 | WordPagePlan section 2; all 119 pitfall-class words have one |
| items, skills at 2 checks, 1 remediation, 2 withheld | 24 | 24 | full |
| points.json, grammar points taught and practised | 51 | 51 | a skill, a lesson, a check item and a group line each (TODO-6946, TODO-6947); the plain check refuses a point that is not |
| placement, skills probed | 5 | 24 | five items by design (the brief's five-question placement) |
| templates.json, grading categories with a slot | 23 | 25 | per-category variety (SentencePracticePlan section 7); particle and preposition cannot be a slot honestly |
| traditional.json, words / characters | 142 / 89 | 139 / 89 | full (外國 and 國外 added) |
| script_notes.json, patterns / merged characters | 7 / 7 | 7 / 9 | 发 and 干 are not course characters |
| confusables.json, look-alike groups | 3 | 7 | 4 of the listed groups use characters that are not course characters |
| taiwan.json | 14 | 142 words differ | only what is certain; not a gap |
| approved_pairs.json | 4 | - | 上 大学, 上 中学, 上 小学 and 中国 菜 |

Group table (words, written sentences per band, story lines, questions, pictures): all 29 groups are complete (311 words,
a story and questions each; 124 pictures). Sentences per band, from the report: me-and-you 8/6/6 and numbers 9/6/5 (with
borrowed 是, 不, 吗 and 好, TODO-6560), greetings 21/0/0, people 29/0/15, very-also-all 76/85/67, this-and-that 23/25/18, questions
36/26/20, names-countries 52/24/23, counting-things 18/18/13, having 50/39/36, family 36/30/32, days-dates 40/30/27,
clock-time 26/14/17, parts-of-day 31/20/18, everyday-actions 42/32/25, daily-routine 46/36/31, food-drink 49/33/34,
meals-liking 44/28/23, wants-abilities 64/29/29, shopping 69/35/37, places-town 36/35/32, where-things-are 43/33/27,
here-there 42/36/28, getting-around 39/23/23, school-years 32/27/21, class-writing 33/28/22, work-leisure 32/23/21,
describing 38/30/27 and weather-health 39/27/25.

Items: every skill has at least 2 checks, 1 remediation item and 2 withheld items (G1 27 checks, A1 22, L1 23, A4 5);
checks per lesson run from 4 (lesson 3) to 21 (lesson 22), none is empty. Slot rules: every word has one (111 rules, 4 approved pairs).
Usage notes: all 119 words in a pitfall class (measure, modal, particle, adverb, question, preposition, conjunction,
locative, pronoun and the plan's named cases) have a note or a comparison; 138 words in all (外国 and 国外 share a comparison). Templates: 33 templates,
slots by category person 27, drink 5, number 5, place 4, quality 3, time 3, food 2, action 2 and one each of abstract,
adverb, animal, conjunction, expression, language, locative, measure, media, modal, object, pronoun, quantity, question
and vehicle.

Sentence targets (2026-12-07, TODO-6886): the report row counts the content words only. It leaves out the particles
(的, 了, 呢, 们 and also 吗 and 吧, which the plan never needs as targets; they are practised as contrast pairs, and the
band check leaves them out) and the words EXEMPT in every band (见, 外, 些, 没, 遍), and names them in its note, so a
full course reads 300 of 300. 件, 只 and 些 have no sentence in their own group (counting-things): its scope has people as
the only nouns, so 件 and 只 get their lines in having (一件事, 一只猫) and describing (这件衣服), and the word page shows
those (`example_group_of`). Nothing was added for them.

## 2. What "full" means, and the leaves

| Gap | Full means | Size | Leaf |
|---|---|---|---|
| Groups 1 and 5 hold lists only | sentences in all three bands, as groups 2 to 4 | 2 groups | TODO-6560 (done: they borrow 是 不 吗 好) |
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
| Part of speech | `pos` on every entry, shown on the word page | 311 entries | TODO-6555 (done) |
| Contrast pairs | a pair on the page of each contrast word | 185 of 187 entries | TODO-6556 (done); 些 and 边 skipped, see below |
| Words no item practises | an item or a group line for each word | the 27 taught words are TODO-6408; the rest are the words of groups 6 to 29, so they close with the group leaves | TODO-6408, TODO-6409 (done) |
| Native review of groups 1 to 5 and of the tags | as above | 5 groups, all sentence tags | TODO-6563, TODO-6612 (open) |
| Native review of the 2026-12-07 pairs, notes and templates | a reader for each | 140 pairs, 14 notes, 10 templates | TODO-6888 (deferred) |
| Report row for sentence targets | reads full when only by-design words are missing | 1 row | TODO-6886 (done) |
| Template English for language words | "I can speak Chinese." | 1 template | TODO-6887 (done: the `{lang n}` marker) |
| 外国 and 国外 | entries in where-things-are, the cut lines use them | 2 words | TODO-6808 (done) |
| 得, 节 and 可是 | stay out of the word list | 3 words | TODO-6788 (decided no) |
| Audio for listening items | a played sound | all listening items | TODO-6438, TODO-6446 (deferred) |

Contrast words with no pair (2026-12-07): 些 and 边. 些 never stands alone at this level (it is only inside 一些, 这些,
那些, 有些 and 哪些, words of their own with pairs), and 边 only turns 前, 后, 里 and 下 into place words (前边); 前 and
前边 mean the same here, so a pair would show a spelling and no meaning. Pairs for words whose own group lacks the words
sit in the first later group that has them: 几 in days-dates, 哪 in names-countries (哪国人), 一些, 本, 件 and
只 in having, 晚 and 时候 in everyday-actions, 多少 in shopping, 没, 遍, 杯, 小时, 时间 and 开 in places-town, 住 in
where-things-are and 国 in getting-around (回国).

Not gaps. Characters with "origin lost" (124 of 250): the plan keeps these on purpose (the licence note: the source has none,
or it is not reliable for the simplified shape). The 22 EXEMPT band entries (再 short and medium, 见, 口 short, 些, 外, 遍, 没, 岁, 日, 年 and 分 short) are explained in
the check (零 short left the list: the numbers group says 是零吗？ with its borrowed words) and shrink as the groups that hold their verbs complete. Placement stays five items. The missing merged characters
(发, 干) and look-alike groups (天夫, 土士, 己已, plus 日曰 where 曰 is not a course character) are listed in the word page
plan but are not characters of the 311 words, so no note is wanted until they are. The usage plan's 再/又 comparison cannot be
written either, because 又 is not a course word (the file compares 几/多少 instead). `approved_pairs.json` holds 4 pairs;
more come only when a reviewer has read flagged slot pairs (TODO-6620).

Order: the content slices run in sequence, since each follows the format of the one before (TODO-6561, then TODO-6706 to
TODO-6709). The slot-rule leaves follow the content of their groups. The two usage-note leaves and the part-of-speech leaf
are independent and can run now.

Decisions of 2026-12-04 (TODO-6786, 6781, 6726, 6710 to 6712, 6620):

- 多 and 少 are `quality quantity` (人很多, 水太少了), 病 is `abstract action` (我病了) and 下 is `locative action` (下雪了), with
  the glosses "illness; to be ill" and "under, below; to fall (rain, snow)". They were already in groups with three
  sentences per band; the sentence check no longer needs its `SENTENCE_CARRIER_WORDS` workaround for them.
- Every word of every group now has a slot rule (309 of 309 then; 311 of 311 since TODO-6808). The rules were written to accept the natural pairs and to
  refuse the odd ones (听 苹果, 说 水, 穿 手机, 一 口 苹果), and the course check fails a rule that refuses a pair the
  course's own lines use. SLOT_ACCEPT and SLOT_REFUSE list the new frames. `approved_pairs.json` is unchanged.

Decisions of 2026-12-07 (owner; TODO-6560, 6808, 6788):

- Groups 1 and 5 borrow a few words (TODO-6560): me-and-you and numbers list `borrows` 是 不 吗 好 in course/groups.json
  and now have sentences in all three bands, a story and questions (examples/apps/hsk1_tutor/docs/Hsk1WordGroupsPlan.md
  section 1 has the rule). No word beyond the four was needed.
- 外国 and 国外 are vocabulary entries (TODO-6808), in where-things-are; 外面 is not. The lines that cut them use them,
  the narrowed 外 slot entries are gone and 外 is EXEMPT in every band. The word list has 311 entries.
- 得, 节 and 可是 stay out of the word list (TODO-6788). The course keeps its narrower lines (你写的字很好, 我们两点上课,
  这个字我会读，不会写); the 得 complement (写得很好, 说得慢), 两节课 and 可是 belong to a later level, and a line that
  uses them stays refused as a word of no group.
