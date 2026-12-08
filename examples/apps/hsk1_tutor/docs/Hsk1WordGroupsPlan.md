# HSK 1 Tutor: Word Groups Plan

How StepByStep teaches the HSK 1 vocabulary: words come in topic groups that build on each other, each word is
introduced on its own page (character, pinyin, meaning, illustration, how the character is built, example sentences),
and each group ends with a short story in characters only, where tapping a word for its translation counts against
that word. Owner's direction, 2026-12-03. Leaves: TODO-6466 to TODO-6469 and TODO-6500 to TODO-6503.

Today words are taught only inside skill lessons and graded items (examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md); each word has a
recognition and a recall review track scheduled with FSRS-6 (TODO-6447, TODO-6461). This plan adds the teaching
side in front of those tracks; the tracks, the scheduler and the skills stay.

## 1. Word groups

- 29 groups of 8 to 14 words covering the 311 vocabulary entries (course/vocabulary.json). Each group has an
  id, a title, a short goal ("talk about your family"), its words in teaching order, the groups it requires, and the
  grammar skills it requires (a location group needs the 在 skill L2).
- The final sequence (TODO-6467, reordered by TODO-6514; course/groups.json is the authority, the course check keeps it
  consistent). Words are listed in teaching order, ` / ` ends a batch. Particles and grammar words sit in the group
  whose words they need, never later than the first story that wants them (section 1a gives the reason per word).

  | # | Group | Words | Requires groups | Requires skills | Words in teaching order |
  |---|---|---|---|---|---|
  | 1 | Me and you (me-and-you) | 12 | - | - | 我 你 他 她 / 它 我们 你们 他们 / 她们 它们 们 人 |
  | 2 | Greetings and manners (greetings) | 14 | me-and-you | - | 你好 好 谢谢 不客气 对不起 / 没关系 没事 再见 见 请 / 请问 喂 认识 高兴 |
  | 3 | People and who they are (people) | 14 | me-and-you | G1 | 是 不 学生 老师 朋友 / 医生 同学 先生 女士 男 / 女 您 大家 小朋友 |
  | 4 | Very, also, all and question particles (very-also-all) | 14 | people, greetings | G1, G2 | 很 太 非常 真 / 都 也 和 还 / 吗 呢 吧 / 再 一点儿 有点儿 |
  | 5 | Numbers to ten and beyond (numbers) | 13 | - | - | 零 一 二 三 四 / 五 六 七 八 / 九 十 百 千 |
  | 6 | This and that (this-and-that) | 10 | people | L1 | 这 那 这个 那个 这些 / 那些 的 有的 有些 一些 |
  | 7 | Asking questions (questions) | 9 | numbers, this-and-that, very-also-all | G2 | 什么 谁 哪 哪个 / 哪些 怎么 怎么样 几 多少 |
  | 8 | Names and countries (names-countries) | 8 | questions | - | 叫 名字 中国 国 / 汉语 中文 说 说话 |
  | 9 | Counting things (counting-things) | 11 | numbers, this-and-that | Q2 | 两 个 本 件 / 口 只 杯 些 / 第 一半 遍 |
  | 10 | Having and not having (having) | 11 | counting-things | L3, G3 | 有 没有 没 事 / 书 猫 狗 杯子 / 桌子 椅子 电话 |
  | 11 | Family (family) | 13 | people, having, very-also-all | - | 爸爸 妈妈 哥哥 弟弟 姐姐 / 妹妹 儿子 女儿 孩子 / 家人 男朋友 女朋友 岁 |
  | 12 | Days and dates (days-dates) | 14 | numbers, questions | Q3 | 今天 明天 昨天 星期 星期日 / 星期天 月 号 日 年 / 今年 明年 去年 天 |
  | 13 | Clock time (clock-time) | 8 | days-dates | Q3 | 点 分 分钟 小时 / 现在 时候 时间 半 |
  | 14 | Parts of the day (parts-of-day) | 8 | clock-time | - | 上午 下午 中午 早上 / 早 晚上 晚 白天 |
  | 15 | Everyday actions (everyday-actions) | 11 | people, names-countries, parts-of-day, very-also-all | G1, G3 | 吃 喝 看 听 去 / 来 做 住 / 工作 学习 了 |
  | 16 | Daily routine (daily-routine) | 13 | everyday-actions | G3 | 起床 睡 睡觉 休息 / 穿 开 正在 一下 找 / 给 打电话 看见 听见 |
  | 17 | Food and drink (food-drink) | 12 | everyday-actions | - | 水 茶 牛奶 水果 / 苹果 面包 鸡蛋 包子 / 饺子 面条儿 米饭 菜 |
  | 18 | Meals and liking (meals-liking) | 8 | food-drink | - | 饭 早饭 午饭 晚饭 / 做饭 好吃 喜欢 爱 |
  | 19 | Wants and abilities (wants-abilities) | 10 | everyday-actions, meals-liking | G4 | 想 要 不要 会 能 / 可以 觉得 知道 问 对 |
  | 20 | Shopping and money (shopping) | 12 | wants-abilities, food-drink | Q4 | 买 卖 钱 块 / 元 贵 便宜 东西 / 衣服 手机 电脑 电视 |
  | 21 | Places in town (places-town) | 10 | everyday-actions, family, daily-routine, shopping | - | 学校 商店 医院 超市 电影院 / 店 饭店 书店 家 房间 |
  | 22 | Where things are (where-things-are) | 12 | places-town | L2 | 在 上 下 里 / 前 后 外 外国 国外 / 边 哪儿 哪里 |
  | 23 | Here, there and sides (here-there) | 12 | where-things-are | L3 | 这里 这儿 那里 那儿 / 这边 那边 外边 上面 / 下面 里面 前面 后面 |
  | 24 | Getting around (getting-around) | 8 | here-there | - | 车 出租车 到 飞机 / 回 火车 开车 坐 |
  | 25 | Schools and school years (school-years) | 8 | everyday-actions, family, getting-around | - | 大学 大学生 小学 小学生 / 中学 中学生 上学 学 |
  | 26 | Class, reading and writing (class-writing) | 9 | school-years | - | 课 上课 下课 读 读书 / 写 汉字 字 问题 |
  | 27 | Work and leisure (work-leisure) | 8 | everyday-actions, places-town, getting-around | - | 公司 上班 下班 唱 / 歌 电影 玩 好玩儿 |
  | 28 | Describing (describing) | 10 | everyday-actions, very-also-all, work-leisure | - | 大 小 多 少 好看 / 好听 忙 漂亮 新 慢 |
  | 29 | Weather and health (weather-health) | 9 | very-also-all, describing, days-dates | A2 | 天气 冷 热 下雨 雪 / 雨 病 看病 生病 |

- Borrowed words (TODO-6560, owner's decision 2026-12-07: "borrow a few words"). The entry groups me-and-you (1) and numbers
  (5) require nothing, so with their own words alone their lines could only be lists (我，你，他，她。) and counts (一百零五).
  Each now borrows a small fixed set from the early groups: 是 and 不 (people, 3), 吗 (very-also-all, 4) and 好 (greetings,
  2), listed in the group's `borrows` field in course/groups.json. That is enough for real sentences in all three bands
  (是你吗？不是我，是他。, 我是我，你是你。, 是十四，不是四十。), a story and questions on it; no further word was needed. A
  borrowed word stays a word of its own group: it is taught there, it is never a target of a line of the borrowing group
  and never one of its new words. The scope rule (section 1, the building order) accepts a borrowed word in the lines,
  questions and contrast pairs of the group that borrows it, in the app (course_validate_group_content.prime) and in
  examples/apps/hsk1_tutor/scripts/check_hsk1_course.py with the same messages; both refuse more than 6 borrowed words, a
  borrowed word of the group's own or required groups, and a borrowed word as a target. The learner sees a gloss for a
  borrowed word: the story shows its pinyin and meaning open, without a button, until the learner has met the word (a
  lookup of a word not taught yet says nothing), and an example sentence on a word page names it under the meaning
  ("是 shì: to be (taught in People and who they are)"). Use practice already glosses one new word of a sentence.

- Requirements added while writing groups 21 to 25 (TODO-6708): places-town also requires daily-routine and shopping, and
  school-years also requires getting-around. Without them a place has no natural line (去商店买东西, 想去电影院, 开车去学校
  need 买, 想 and 开, which sit in groups 16 to 20), and 开 had no object (出租车, 店 come in groups 21 and 24).

- Requirements added while writing groups 26 to 29 (TODO-6709): work-leisure also requires getting-around (下班回家, 在公司
  and 看电影 need 回 and 在, which sit in groups 22 and 24), describing also requires work-leisure (大超市 and 火车很慢 need the
  places and the vehicles; it brings everything below it except the two school groups) and weather-health requires the
  skill A2 (routine, preference and weather), which is also the gate of the region School and work in course/path.json.

- Slot rule decisions (TODO-6727, 6736, 6777, 6779, 6780, 6787): every natural pair that a group line was once written
  around is accepted, each by the narrowest rule: a word in the `before` or `after` list of a rule, which beats the refused
  category (认识 吗, 不 和, 想 要, 件 吧, 外边 在, 里 人, 了 一点儿, 看 吗 and the like), not by loosening a category. Four
  decisions are not plain list entries. 要 meaning "costs" takes the things that have a price (电脑, 手机, 衣服, 水果) before
  it, while the other objects and foods stay refused. 吃 takes 中国 (吃中国菜) and 我, 你, 他, 她, 我们 (吃我做的饺子), and
  an action right before 的 is a verb of a relative clause, not a second action of the sentence. 上 is `locative action`: 他
  上 and 想 上 are fine, and 桌子 上 吃 stays refused because 上 is listed in the `beforeNot` of the verbs that refuse a
  place before them. A word after the place that a `phrase` word (在, 去, 来, 回) takes is not judged against that word, also
  through link words (去 那个 店 买, 在 椅子 上 吃), so the verbs 买, 吃, 喝, 看, 做 and 要 refuse a place and a locative
  again (学校 买 and 桌子 上 吃 stay refused). 星期 has `phrase` unit: the number after it ends a time phrase, so 星期 一 我
  不 高兴 is judged as 星期 我 (三 我 and 老师 个 stay refused). No pair of the list is left refused. The frames that must
  stay accepted or refused are SLOT_ACCEPT and SLOT_REFUSE in examples/apps/hsk1_tutor/scripts/check_hsk1_course.py.

- 外 (TODO-6781, changed by TODO-6808): at this level 外 is never a word of its own. It stands only inside 外国, 国外 and
  外边. The owner decided on 2026-12-07 that 外国 (foreign country; foreign) and 国外 (abroad) are vocabulary entries
  (`status` outside, as 外 and the 面 words), not 外面. They sit in where-things-are right after 外, so 外 is taught inside
  them; both are place words with a contrast pair (他是中国人 / 他是外国人, 他在中国 / 他在国外), share the place rule of
  course/slots.json, have a comparison note in course/usage.json and their traditional forms 外國 and 國外. The lines that
  cut them into 外 and 国 use the words now, the 是 外, 在 外 and 去 外 entries are gone, and the rule of 外 refuses every
  neighbour (是 外, 我 外, 外 书). 外 has no sentence of its own any more (EXEMPT in every band, like 些); its pair shows
  the two compounds (他是外国人 / 他在国外).

- Measure and question words without a thing in their own group (TODO-6726): counting-things requires only numbers and
  this-and-that, so its only nouns are people, and questions requires no measure word, so 几 has no sentence there. Adding
  `questions` to the requirements would not help (本 needs 书, a word of group 10, and 几's page is the page of group 7).
  Decision: the word page shows examples of the first later group that has one when the word's own group has none
  (`example_group_of` in web_word.prime) and says which group they come from, so 本, 件, 只, 杯 and 几 show a line of the
  group that has books, clothes, animals, drinks and months. Lines still use only the words of their own group. 口 keeps its
  own line (我们三口人) and 些 and 遍 stay exempt.

- Slot rules for every word (TODO-6710 to 6712, 6620): the rules of groups 6 to 29 are in course/slots.json (110 rules, 309
  of 311 words). Rules are lists of what may stand right before and right after a word, by category or by word: words
  whose neighbour is a clear mistake refuse it by category (a measure word does not follow a place, a verb of speaking
  does not take food) and name the exceptions as words. A question word (哪个) now links a `phrase` word and its place
  (在 哪个 公司 工作), in `engine_slots.prime` and in the check alike.

- A group is open when the groups and skills it requires are reached. Today and the Skill Map show the next group.
  Implemented (TODO-6503): a required group is reached when all its batches are finished, a required skill at level 1
  (Familiar) or more. The entry groups (me-and-you and numbers) require nothing (TODO-6565): they are how a new learner meets
  the words of V1 and Q1, so they cannot wait for those skills (their lines borrow 是, 不, 吗 and 好 instead, see above), and Today offers the first open group to a new learner who has
  read the pinyin guide. A group is locked, open, in progress (a batch finished or begun, whatever the requirements now say)
  or done. Today (for a learner who has done something) offers one group in a slim row under the Next card: the group in
  progress, else the first open one. The Skill Map has a "Word groups" section of tiles (state, size, requirements) that
  link to the rows of `/groups`, which stays as the list with goals; `/words?group=ID` browses one group's words in
  teaching order. A locked group can still be entered (the requirements are advice). Quick lessons in the Tutor link the
  words they introduce to their introduction pages.
- Inside a group words are introduced in batches of 3 to 5. Each word gets a short card (character, pinyin, meaning,
  picture, a Got it button and a link to the full page), then 2 or 3 quick exercises on it (recognition, recall and, from
  the second word on, a choice among the words of the batch seen so far); a word the learner already has an answer for
  skips its card and gets one quick exercise. A short mixed check of the batch (one question per word) ends it and the
  learner returns to the map (TODO-6812). A word's FSRS tracks start at its first exercise, not at the card.
- The course check enforces the building order: every Chinese word in a group's example sentences, story and questions
  is a word of this group or of a group it requires (directly or indirectly), or a word the group borrows (`borrows`). A sentence needs its words segmented
  (section 4), so the check reads words, not characters.

### 1a. Where the grammar words sit (TODO-6514)

A story or example sentence may only use the words of its group and of the groups it requires, so a grammar word has to
come before the first natural sentence that needs it, and after the words it combines with. The skill that teaches it
only gates when the group opens.

| Word | Group | Reason |
|---|---|---|
| 是, 不 | 3 people | 我是学生, 他不是老师 are the first sentences; skill G1 (lessons 5 and 8). |
| 很, 太, 都, 也, 和 | 4 very-also-all, right after people | 我也是学生, 我们都是学生, 他很好, 爸爸和妈妈 are needed by every later story; they sit after people (so there are people to talk about) and greetings (好, 再见). Skill: their lesson moved from A2 (lesson 17, weather and liking, which needs 今天, 了 and 在) to lesson 8 of G1, so the group opens on G1 and G2 and does not wait for A2. Family, everyday actions, describing and weather-health require it. |
| 吗, 呢, 吧 | 4 very-also-all (were 6 questions) | A statement story is followed by yes-no questions (你是学生吗?, 你呢?); they combine only with words of groups 1 to 3 and G2 teaches them. The wh-words stay in questions (7). |
| 的 | 6 this-and-that | 这是我的朋友 needs the demonstratives and people only; skill L1 teaches it (lesson 6). Not needed earlier: a possessive needs 这/那 or a family word. |
| 有, 没有, 没 | 10 having | 有 needs a measure word and a thing (我有一个朋友/一本书), so it follows counting-things (9); skills L3 and G3. Family (11) requires having (我有一个哥哥). |
| 了 | 15 everyday-actions (was 16 daily-routine) | 了 marks a completed action, so the first group of action verbs is the first that wants it (我吃了, 他去了); skill G3 (lesson 13). Days and dates (12) can say 昨天是星期日 with 是 only. |
| 在 | 22 where-things-are | 在 needs a place word and the first place words are in places-town (21), the group before it (爸爸在家 needs 家); skill L2. No story before group 21 has a place to put. |


## 2. The introduction page (one per word)

The full page, from /words at any time and from the card's "More about this word" link (a batch itself shows a short
card, TODO-6812, with only the word, pinyin, meaning and picture):

- the word in large characters, pinyin with tone marks, the tone of each syllable coloured, the part of speech and the
  meaning in English;
- the illustration (section 3);
- for each character: how it is built (section 2a) and its stroke order, animated;
- one or two example sentences using only known words plus this one; tapping a sentence shows its pinyin and meaning;
- for words that are hard to picture (的, 了, 也, 很, 都, 吗) a contrast pair instead of an illustration:
  我是学生 / 我也是学生;
- a Next button; the page is not graded.

Implementation (TODO-6500): `GET /word?w=N` is this page for one entry (the Words page links it as "Introduction");
`GET /groups` lists the groups and `GET /group?id=ID` enters one. In a group the learner's place is `groupId`,
`groupBatch` and `groupStep` (saved and exported, with `groupProgress`, the batches finished per group and, since TODO-6774, three optional counts for the steps after the batches: `sentences` asked, `story` opened and `questions` answered right, engine_group_steps.prime): five slots
per word (`step = word * 5 + slot`): slot 0 is the card (`POST /group/next` moves on, nothing is recorded), slots 1 to
3 are recognition, recall and, from the second word on, a choice among the words seen so far, slot 4 is the one quick
exercise of a known word (its card is skipped); then `size` mixed check questions in the Tutor (one per word,
alternating recall and recognition). The questions are ordinary word reviews, so the FSRS tracks start there and a
given-up question still moves the batch on; then the batch is finished and the next one begins. The examples of a word are up to two sentences of its group that use it, as `details` elements.
Strokes come from `GET /strokes/<character>` (percent-encoded), which reads course/strokes.json when asked and answers
one character's line, so startup does not load the 510 KB; `/static/strokes.js` is loaded by the word page only.
Part of speech (TODO-6555): an optional `pos` of vocabulary.json, one or two of noun, verb, modal, adjective, adverb,
pronoun, question, number, quantity, measure, particle, affix, conjunction, preposition, locative, interjection, phrase
(a word with two uses, 下 or 病, names both); the page shows it under the meaning, as "modal verb" or "measure word". All
311 entries have it. Contrast pairs (TODO-6556): an optional `contrasts` array of a group in groups.json, each
`{word, a, b}` with two segmented lines and their meanings. The word is a contrast word of that group, both lines use
only words the group may use, the lines differ and one of them contains the word (见 and 们 sit inside 再见 and 他们).
The page shows a Compare section with the two lines as tap-to-open details. Groups 1 to 5 have 37 pairs. A word whose own
group has no natural pair (TODO-6809) gets its pair in the first later group that has the words, with the scope rule of
that group unchanged: the owner rule accepts a pair for a word of the holding group or of an earlier one, refuses a second
pair when the word's own group already has one, and the page says which group the lines come from (`contrast_group_of` in
web_word.prime, as `example_group_of` does for the examples). 太 needs no fallback (不太高兴 uses only words of group 4).
The others: 请问 in questions (请问，这是什么？), 请 in names-countries (请说汉语。), 再 in everyday-actions (他明天再来。), and
一点儿 and 有点儿 in shopping (这个贵一点儿。, 这个有点儿贵。). That made 43 pairs; the rest followed on 2026-12-07 (183 of
185, and 外国 and 国外 since TODO-6808: 185 of 187; 些 and 边 have no honest pair, examples/apps/hsk1_tutor/docs/Hsk1ContentGaps.md section 2).

### 2a. How a character is built

Only from a checked source, never invented. Most characters are not pictures: they join a meaning part and a sound
part (妈 = 女 woman + 马 mǎ for the sound; 吗 = 口 + 马). The page says which kind the character is:

- pictograph (人 口 木 山 日 月): a one-line picture story is honest;
- meaning plus sound: name both parts and what each gives; point out the shared sound part across known characters
  (妈 吗 马);
- idea compound (休 = 人 beside 木, a person resting by a tree);
- simplified form whose origin is lost: say so instead of telling a story.

Source and licence decision (owner, 2026-12-04; TODO-6468): Make Me a Hanzi
(https://github.com/skishore/makemeahanzi). Its `dictionary.txt` (decomposition, etymology type and hint; derived from
Unihan and CJKlib) is under the GNU LGPL v3 or later, with the Unicode/Unihan notice in the repository's LGPL file; its
`graphics.txt` (stroke outlines and medians; derived from Arphic PL KaitiM GB and Arphic PL UKai) is under the Arphic
Public License. The owner accepted these terms for commercial use. Only the subset for the 250 characters of
`vocabulary.json` is committed, as modified derived files that stay under the same licences:

- `course/characters.json`: per character the kind (`pictograph`, `meaning_sound`, `idea_compound`, `origin_lost`),
  `parts` (`part:role`, role `meaning` or `sound`), a one-line English hint and the stroke count; read at startup and
  validated when the course loads and by `examples/apps/hsk1_tutor/scripts/check_hsk1_course.py` (a vocabulary character without a record fails both);
- `course/strokes.json`: outlines and medians for the stroke animation, about 500 KB, served to the page that animates
  (TODO-6500); the server reads it once at startup and serves it from memory (TODO-6961); checked by `examples/apps/hsk1_tutor/scripts/check_hsk1_strokes.py`;
- `course/licenses/`: `LGPL`, `APL-LICENSE`, `MAKEMEAHANZI-COPYING` and a README naming the sources and stating that the
  files are modified subsets; the container image ships them next to the data. The credits are on the app's `/about`
  page (footer link "About and credits").

Mapping from the source: `pictographic` is `pictograph`, `ideographic` is `idea_compound` (parts are the components the
hint names), `pictophonetic` is `meaning_sound` (semantic part is the meaning, phonetic part is the sound; a sound part
whose syllable no longer matches the character's is described as an old, loose sound part). A character is
`origin_lost` when the source has no etymology (29 of the 250), when the source's parts do not match the character, or
when the source's story is a folk reading or does not fit the simplified form (the rest of the 124 `origin_lost`
records, chosen by the curated list in the import script, which was reviewed by hand: no origin is ever invented, the
hint then says that none is told, or what the source says about the traditional form it was simplified from).

## 3. Illustrations

Hand-drawn SVG illustrations, one per concrete word (124 of the 311: 猫, 苹果, 杯子, 喝, 坐, 下雨, 医院 ...). They are not
made by an image generator: Claude draws them by writing the SVG, the owner's decision of 2026-12-04 (recorded: drawn as
SVG by Claude, owner's decision 2026-12-04; there is no generator, prompt, licence or setting to track, and the .svg
files are the source).

- Which entries get a picture. Every vocabulary entry is marked in course/vocabulary.json: `"illustration": "picture"` for a
  concrete word (a thing, a person, an action or a place that one scene shows without doubt, the numbers one to ten as that
  many balls) and `"contrast"` for a word that gets a contrast pair on its introduction page instead (section 2): pronouns,
  particles and grammar words, degree and time words, relations that need two things (和, 在), and words whose picture
  would be a different word (男 and 女 would show 男人 and 女人, 两 shows 二, 零 shows nothing, 汉字 would need writing).
  124 entries are `picture`, 187 are `contrast`.
- A drawn picture is named on the entry: `"image": "ren.svg"` (a file name of lower-case letters, digits, - and _, unique, in
  course/images/) and `"imageAlt": "A person standing and smiling"` (what the picture shows, in a sentence of at most 140
  bytes, no "picture of"). An entry has both or neither, and only picture entries have them. Words not drawn yet stay marked
  `picture` without an image: all 29 groups are drawn (124 pictures, see below).
- The style guide, for all pictures:
  - square, `viewBox="0 0 120 120"`, no width or height; each picture is its own rounded card (a 120 by 120 rounded
    rectangle, #F7F4ED, radius 14), so it looks the same on the app's light and dark pages and no stroke sits on a
    transparent background; nothing else is drawn as background;
  - flat shapes, no gradients or filters; outlines (where used) are the ink colour #2B3340 and thin;
  - a calm palette of a few colours that match the app: red #C8503F (the app's accent), teal #2E8F88, blue #4F7DB8, warm yellow
    #E8B84A, green #6FA46A, slate #5A6475 and grey #9AA3B0, and four skin tones and three hair colours for people;
  - one subject or one scene; a person is drawn with a simple face (two dots and a mouth) and, where a feeling matters, the
    mouth shows it; people vary in age, skin, hair and clothes across the set;
  - no text, letters, digits or characters in the picture (a picture with writing in it teaches the wrong characters), so no
    `<text>`; a board in a classroom shows shapes, not writing;
  - small and inert: under 3 KB each (3072 bytes, the check fails at 3072), plain SVG shapes only, no embedded raster, no
    external reference, no script, no style sheet, no `href`.
- Every picture is reviewed by eye before it is committed: it shows the word's meaning unambiguously (喝 is a person
  drinking from a cup, not a cup; 坐 is sitting, not a chair; 医院 is a building with a red cross), has no text, and matches
  the style. A rejected picture is redrawn. `course/images/contact_sheet.html` shows every picture at 120 px with its word,
  pinyin, meaning and alt text, on a light and a dark half, for this review; `python3 examples/apps/hsk1_tutor/scripts/check_hsk1_images.py --write`
  regenerates it and the check fails when it is stale.
- Pictures are files under course/images/ (SVG), served by the app at /images/<file>.svg as `image/svg+xml` with
  `Cache-Control: public, max-age=2592000` (30 days), `X-Content-Type-Options: nosniff` and a content security policy that
  allows no script and no load, and copied into the container by deploy/prepare.sh and the Dockerfile.
- Checks. The course validator (when the server loads the course) reads the vocabulary fields and fails a vocabulary entry with an unknown marking, an image
  without alt text or the reverse, a badly formed or repeated file name, or an alt text over the limit; and, for every group
  marked `"contentComplete": true` in groups.json, a word that is marked neither picture nor contrast and a picture word without
  `image` or `imageAlt`. The VM cannot open a file by a computed name, so examples/apps/hsk1_tutor/scripts/check_hsk1_images.py (a ctest) checks the files
  themselves: each named picture exists and is under 3 KB, is well-formed SVG with the viewBox above, and has no text, script,
  raster image or external reference; every file in the folder is named by an entry; the contact sheet is current.
- The first five groups: me-and-you has 人; greetings has 你好, 好, 谢谢, 对不起, 再见, 高兴; people has 学生, 老师, 朋友, 医生,
  同学, 大家, 小朋友; very-also-all has no concrete word (all contrast); numbers has 一 to 十 (零, 百 and 千 are contrast).
  That is 24 pictures. Groups 6 to 10 add 说, 口, 书, 猫, 狗, 杯子, 桌子, 椅子 and 电话 (33 in all). The pronouns, 请, 请问, 认识, 见, 没关系 and 没事 are contrast: none has a scene that cannot be read as another
  word.
  Groups 11 to 15 add 18 (51 in all): the ten family words, 早上, 中午, 晚上, 白天, 吃, 喝, 看 and 听. A kin word has no scene of
  its own, so the picture shows the pair and marks the person the word names with a red arrow above the head (爸爸 is
  the man with the child, 弟弟 and 哥哥 are the same two boys with the arrow on the younger and on the older one); the
  alt text says which figure carries the arrow. A part of the day is a sky drawn as an inset rounded panel, clipped to it
  (`clipPath` is allowed, with `url(#id)` only), because there is no other way to show light and dark.
  Groups 16 to 20 add 29 (80 in all): six for the routine (起床, 睡, 睡觉, 穿, 找, 打电话), the twelve foods and drinks, 饭, the
  three meals, 做饭, and 买, 钱, 衣服, 手机, 电脑 and 电视. 睡 is a face on a pillow and 睡觉 a person in bed under a night
  window; 饭 is a laid table, and 早饭, 午饭 and 晚饭 reuse the sky panel (sunrise, high sun, night with a candle) above the
  food, which is how a meal is told from the time of day.
  Groups 21 to 25 add 23 (103 in all): the ten places of the town (学校, 商店, 医院, 超市, 电影院, 店, 饭店, 书店, 家, 房间), the
  six travel words (车, 出租车, 飞机, 火车, 开车, 坐) and the seven school words (大学, 大学生, 小学, 小学生, 中学, 中学生, 上学).
  A building is one front view with its tell (the red cross of 医院, the bowl sign of 饭店, the columns of 大学, the slide
  of 小学, the hoop of 中学), a person is the kind of student the word names (a cap and gown for 大学生, a big backpack for
  小学生, a school jacket for 中学生), and 开车 shows the driver through the window where 车 is the car alone. 在 and the
  place words that follow it (groups 22 and 23) are contrast words, so they have no picture.
  Groups 26 to 29 add 21 (124 in all, every picture word): the school and work words (上课, 下课, 读, 读书, 写, 公司, 上班,
  下班), the leisure words (唱, 歌, 电影, 玩), 慢 (a snail) and the weather and health words (冷, 热, 下雨, 雪, 雨, 病, 看病,
  生病). Opposites are told apart by the scene: 上班 walks to the office tower in morning sun and 下班 leaves it at dusk, 读
  has an open mouth and sound waves where 读书 is a quiet reader at a desk, 下雨 is a person under an umbrella and 雨 is
  drops on a window, 病 is the thermometer, medicine and water, 生病 a person in bed and 看病 a doctor with a stethoscope.

## 4. Stories

Each group ends with a story of 15 to 25 lines (a graded dialogue or a short narrative, TODO-6948 and TODO-6949) written
only in characters (no pinyin), using the group's words and
earlier ones; about 95 percent of the words in a story are words the learner already has on review, which is the
level at which reading works rather than decoding.

- Stories are stored segmented into words (朋友 is one tap target, not 朋 and 友), each word linked to its vocabulary
  entry; punctuation and names are marked as such.
- Tapping a word shows its pinyin and meaning in place, and records a lookup.
- Scoring a lookup: it counts against the word's recognition track only (reading Hanzi to meaning; recall is a different
  skill). If the word is already on review, the lookup is an Again for that track; if the learner met the word in this
  same group, it is a Hard. A word counts at most once per story, however often it is tapped.
- A word that is not tapped is not evidence that it is known (the learner may have skimmed). Positive evidence comes
  from 4 or 5 comprehension questions after the story (a choice in English or a typed answer), graded as usual.
- A dialogue line names its speaker (`speaker`), shown in bold before the line; the speaker is a name or a word the
  learner has met (老师), never part of the line, so the line stays a plain sentence for use practice.
- A story can be reread; lookups on a reread the same day do not count again.
- The reader is usable with the keyboard (each word focusable, Enter shows it) and at 390 px width.

## 5. Content quality

Every question in a group (batch checks, story questions) follows examples/apps/hsk1_tutor/docs/Hsk1QuestionGuide.md.
The checks can prove the vocabulary limits, segmentation, pictures and alt texts, but not that a sentence sounds
natural. Every example sentence and story is written to read like real Mandarin within the limits, and a group's
content is marked reviewed only after a native speaker has read it (the group record carries `reviewed_by` and the
date; unreviewed groups still ship but are listed on the coverage page). Nothing is copied from the official syllabus
text.

## 5a. Data format (course/groups.json, TODO-6466)

`groups.json` is an object `{"complete": false, "groups": [...]}`. `complete` stays false while only some groups are
listed (a word may then be in at most one group) and is true since TODO-6467 placed every vocabulary entry (29 groups); from
then on the course check requires every entry in exactly one group and 8 to 14 words per group. A group has:

- `id`, `title`, `goal`;
- `batches`: its words in teaching order, words separated by spaces and batches of 3 to 5 words separated by `|`;
- `requires`: group ids, and `skills`: skill ids (both space separated, empty when none);
- `borrows` (optional): words of other groups the group's lines may use without requiring their groups, at most 6, never
  a target of its lines (TODO-6560; me-and-you and numbers borrow 是 不 吗 好);
- `reviewedBy`, `reviewedOn`: empty until a native speaker has read the group's content;
- `contentComplete` (optional, default false): true once the group's words, pictures, examples, story and questions are finished;
  the course check then requires every word of the group to be marked picture or contrast and every picture word to have its
  `image` and `imageAlt` (section 3);
- `sentences` and `story`: lines `{text, words, meaning}`. `words` is the line cut into tokens separated by single spaces:
  a vocabulary word, a punctuation mark, or a name written `~name:pinyin` (`~王:wáng`; a name needs no entry but must carry its pinyin, which the
  word page shows). The tokens joined without the `~` marks and the `:pinyin` parts must equal `text`;
- a story line may have `speaker` (TODO-6948): a name token `~name:pinyin` or a vocabulary word in the group's scope; empty
  or missing for narration. The course check requires 15 to 25 story lines and 4 or 5 questions per group;
- `questions`: `{id, kind, prompt, options, answers, words, why}` (`why` is required and is the feedback), kind `choice` (three or four options separated by ` / `, the
  first answer is one of them) or `typed` (no options); `words` lists the Chinese words of the prompt, options and
  answers, each once, and must cover every Chinese character of that text.

The course check enforces: the requirement graph is acyclic, required groups and skills exist, batches have 3 to 5 words,
no word is in two groups, and every word in a line or question is a word of its group or of a group it requires
directly or through other groups, or a word it borrows (a word of no group, or of a group it neither requires nor
borrows, is refused).

## 6. Leaves

| Leaf | What |
|---|---|
| TODO-6466 | Group data (course/groups.json), loading, the building-order check, segmented sentences |
| TODO-6467 | The group sequence: assign all 309 entries to groups, order and requirements, no content yet |
| TODO-6468 | Character data: how each HSK 1 character is built and its stroke order, from a checked source |
| TODO-6469 | Illustration pipeline: hand-drawn SVG, style guide, alt text per word, serving, the course check (done) |
| TODO-6500 | The introduction page and the batch flow (introduce, check, start the FSRS tracks) |
| TODO-6501 | Story reader with tap-to-translate, lookup scoring and comprehension questions |
| TODO-6502 | Content for groups 1 to 5 (introductions, examples, story, questions), the first slice |
| TODO-6503 | Today, the Skill Map and /words show groups; the old skill lessons link to the word groups |

Further content slices (groups 6 to 25) are filed after TODO-6502 shows the content format works. TODO-6409 is
replaced by this plan: its topic slices that landed stay as items, the rest are closed in favour of the group content
leaves.
