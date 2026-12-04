# HSK 1 Tutor: What a Good Question Is

Every question in StepByStep (course/items_*.json, course/placement.json, word reviews, scaffold probes, story
questions and assessment questions) follows this guide. Authors and agents check new and changed questions against
the checklist in section 9; the course validator (`course_validate_*.prime`, run when the server loads the course) enforces the rules in section 10 mechanically. Owner's request,
2026-12-03, after finding questions that tested nothing ("Which word is written with a neutral second syllable?
māma / māmá / māmà").

## 1. The one test

A question is good when **a learner who has the skill gets it right and a learner who lacks it gets it wrong.**

Everything below follows from that:

- If someone who knows no Chinese can answer it, it is broken. Examples: picking the option that looks different,
  the first option, or the one repeated from the prompt.
- If someone who has the skill can miss it, it is broken. Examples: a natural answer is not accepted, two options
  are right, or it needs audio that is not there.
- If getting it right does not mean being better at Chinese, it is pointless. Examples: questions about
  notation, terminology or spelling rules.

## 2. What a question tests

A question tests **using Chinese**, one skill at a time:

| Tests | Example |
|---|---|
| Reading a word for its meaning | Which word means "mobile phone"? 手机 / 电话 / 电脑 |
| Recalling a word | Type the Chinese for "dog". |
| Knowing how a real word is said | Which is the pinyin of 是? shì / shí / sì |
| Reading a sentence for its meaning | 我没有电脑，我有手机。 What does the writer have? |
| Producing a sentence | Say in Mandarin: "The cup is on the table." |
| Using a grammar pattern in context | Scene: a cat under a chair. Where is the cat? |
| Listening (only when audio plays) | (audio) 他在学校。 Where is he? |

A question never tests:

- **Notation for its own sake.** "Which syllable has the rising tone? mā / má / mà" only reads an accent mark. Ask
  instead about the tone of a real word: "Which is the pinyin of 十? shí / shì / sì".
- **Terminology.** "Which is a measure word?", "What is the neutral tone called?"
- **Spelling or romanization rules.** "Which syllable starts with the sound written x?"
- **Hearing without audio.** "How do you hear the first syllable of 你好?" stays a listening item and waits for
  audio (TODO-6446); it is never rewritten as a reading item about sound. A listening item's prompt never prints
  what is played (no "Play mǎ"): the script is stored apart from the prompt.
- **English, memory of the lesson's wording, or general knowledge.**

## 3. The prompt

- Short, plain English, and one task. The Chinese being tested is the only Chinese in the prompt, apart from a
  scene's words when they are known.
- **Phrased positively.** No "Which is NOT ...", and no double negatives.
- **One right answer.** The context must make the answer unique. "Where is the book?" needs a scene ("a book on a
  table"); "Say 'you'" needs to say whether 你 or 您 is meant, or accept both.
- **No hints that give the answer.** No gloss of the answer word, no "(two characters)" unless the task is otherwise
  ambiguous, and no "use 东西" when 东西 is the word being tested.
- **No leaks.** The answer is not shown in the prompt, the quick lesson right before it, the previous question's
  feedback, or the scene text. A lesson teaches the pattern with a *different* example (TODO-6459). A vocabulary item that asks for a word the
  quick lesson just glossed comes no earlier than the next session's review, or mixes that word with words not
  shown, so it tests memory rather than copying.
- **Only words introduced before the question** (the course check enforces lesson order), so a miss means the
  skill is missing, not an unseen word. This holds for pronunciation items too: "Which is the pinyin of X?" asks
  only about words the learner has met. The pinyin guide (/start/pinyin) introduces its example words (妈 三 十 人
  我 好 是 四 吗 的). It covers the prompt, the options and the first accepted answer; later accepted variants may
  use words not yet taught (TODO-6509).

## 4. Options (choice questions)

- **Three or four options, exactly one right.** No duplicates, and no "all of the above" or "none of the above".
- **Every option is real.** A word option is a real HSK 1 word and a pinyin option is a real Mandarin syllable with a
  tone it really takes, preferably the reading of a taught word (shí 十 against shì 是 and sì 四). Invented words and
  invented readings (māmá, māmā, bǔ, xiǔ) are never options. A sentence option may be ungrammatical only when it
  is the answer's pattern broken in one place (在桌子上书, 书桌子上), because that is the mistake being tested.
- **Wrong options are real confusions.** A wrong option is something a learner who lacks the skill would plausibly
  pick:
  - characters that look alike: 他/她, 人/入, 大/太, 午/牛
  - words that sound alike or share a character: 是/十, 电视/电脑/电话, 手机/飞机
  - the same scene with the pattern broken: 书在桌子上 against 桌子在书上 (swapped), 书在桌子下 (wrong place
    word), 在桌子上书 (wrong order) and 书桌子上 (no 在)
  - for sentence meaning, the same sentence with one detail changed, such as who, where, what or a negation
- **Options look alike.** The right option must not stand out:
  - same script: all Hanzi or all pinyin, never mixed;
  - similar length: no single long option;
  - same marking: all with tone marks or all without;
  - same punctuation;
  - same grammatical form.
- **No centroid answer.** If every wrong option changes one different detail of the answer, the answer is the one
  that shares a detail with all the others and can be found without reading Chinese. Use a 2x2 design (the answer,
  detail A changed, detail B changed, both changed) or wrong options that differ from each other as much as from
  the answer.
- **No odd one out.** The wrong options must not form a group that the answer visibly falls outside: both 谁
  questions, all 电 words but one, all one-character words but one.
- **Shown in a shuffled order.** The order is seeded per item and turn (TODO-6504), so the data's order means
  nothing.
  The exception is options that form a natural scale, such as the tones (First, Second, Third, Fourth) or
  numbers: they keep that order, which gives nothing away.
- **Values do not leak.** An option's value is its text or a stable id, never something that reveals which option
  is right.

## 5. Typed answers

- **Accept every natural correct answer.** Include variants such as 哪儿/哪里, 这儿/这里, with or without 一个, with
  or without the subject when context makes it natural, and full-width or half-width punctuation. Grading is a
  whole-answer match after normalization (spaces, final punctuation, full-width forms), never "contains" (TODO-6440).
- **Standard equivalents are always accepted.** 哪里/哪儿, 这里/这儿, 那里/那儿, 上/上面, 下/下面, 里/里面 and
  外边/外面 in place phrases; the bare place phrase as a short answer to a where-question (桌子上); an optional
  sentence-final 呢 in a question; an optional 的 where it is optional (桌子的前面). Commas inside an answer (、 ， ,)
  are ignored by normalization, so a comma-less answer matches a model with commas. Words of different meaning are
  not equivalents (想 and 要 are not).
- **Do not accept wrong answers that happen to contain a right one.** 书不在桌子上 is not 书在桌子上.
- **Pinyin answers** accept tone marks or tone numbers (shi4), and are explicit about whether tones are required.
- **A rubric item lists its model answers** and the specific mistakes it explains (order, missing 在, wrong place
  word).

## 6. Language quality

- **Natural, correct Mandarin** that a native speaker would say in that situation, not a word-for-word translation
  of the English prompt.
- **Pinyin in citation tones** with correct marks (nǐ hǎo, not ní hǎo; 不 is bù and 一 is yī). Sandhi is taught
  separately, about real words.
- **Measure words used correctly** (一本书, 一个人, 一杯水), with Chinese punctuation in Chinese text.
- **People in scenes vary**, with no stereotypes.
- **Nothing copied** from the official HSK syllabus text.

## 7. Feedback

- The rationale says **why** the right answer is right, in one or two sentences, about the pattern rather than this
  item alone ("The thing comes first, then 在, then the place").
- A wrong answer gets the reason for **that** mistake when it can be identified (wrong place word, wrong order,
  missing 在, the 他/她 confusion), not a generic rationale (TODO-6443).
- Feedback never says only "Wrong".

## 8. Item roles and difficulty

- **Checks** measure the skill. A skill has at least two non-audio checks.
- **Remediation** items are a simpler step toward the same skill, used after a miss.
- **Withheld** items are equivalent to the checks and are kept for retests and the assessment, so a learner cannot
  pass by remembering specific answers.
- **Difficulty** 1 recognises a form, 2 recalls it or reads it in a sentence, and 3 produces it in a new context
  (transfer).
- **Every question is answerable in under a minute** without outside help.

## 9. Checklist

Answer yes to every line before a question ships; an audit records the first failing line.

1. Would a learner with no Chinese fail it, even with a good eye for patterns?
2. Would a learner with the skill pass it, with every natural answer accepted?
3. Does it test using Chinese (section 2), not notation, terminology or spelling rules?
4. Is the prompt short, positive, unambiguous, and free of hints and leaks?
5. Are all its words introduced before it?
6. Choice questions: are the options real, plausible confusions that look alike, with exactly one right?
7. Typed questions: are all natural variants accepted, with no near-miss accepted?
8. Is the Chinese natural and the pinyin correct?
9. Does the feedback explain the pattern and, when it can, the specific mistake?
10. If it needs audio, is it a listening item rather than faked as reading?

A question that fails line 1, 3 or 10 is deleted or rewritten from scratch, not patched.

## 10. What the course check enforces

The course validator refuses the course when a question breaks any of these rules:

- words are used before their lesson (existing rule);
- fewer than two non-audio checks per skill (existing rule);
- the lesson example equals a check's scene and answer (existing rule);
- more than half of a skill's choice items put the answer in the same position in the data (TODO-6504);
- a choice answer is the only option that differs in script, tone marking, punctuation, or length class
  (TODO-6505);
- a word-item option is not a vocabulary entry (TODO-6505);
- a pronunciation option ("the pinyin of", "which spelling") is not a syllable of standard Mandarin, or is a real
  syllable written with a tone it does not take, checked against the hand-written inventory in
  `course_syllables.prime` (TODO-6508);
- a typed prompt contains its own answer (TODO-6505);
- duplicate options;
- a choice item that is not a listening item has only two options (TODO-6506; a listening item may keep two when the
  confusion is binary);
- a listening item has no `script`, or its prompt (up to the last question mark) prints the script (TODO-6510);
- the quick lesson numbered like an item contains the item's first accepted answer, when that is a phrase or sentence
  of Hanzi or a tone-marked pinyin string (a single vocabulary word is exempt) (TODO-6510);
- a choice answer is the centroid of its options: every wrong option differs from it in exactly one token, in
  different places (TODO-6510);
- a "pinyin of" item glosses a word the learner has not met: not introduced by a lesson up to the item's and not an
  example word of the pinyin guide (TODO-6510).

The accepted variants after the first answer are exempt from the introduction-order rule (TODO-6509); the prompt, the
options, the first answer and the script are not.

Everything else in this guide is checked by review.

## 11. Before and after

| Before | Problem | After |
|---|---|---|
| Which word is written with a neutral second syllable? māma / māmá / māmà | notation only; the answer is the only unmarked option; two options are not words | Which is the pinyin of 好? hǎo / hào / hē |
| Which written syllable has the second (rising) tone? mā / má / mà | reads an accent mark | Which is the pinyin of 十? shí / shì / sì |
| Which syllable starts with the sound written x? xiě / shǐ / sǐ | spelling rule | Which is the pinyin of 写? xiě / xiè / xué |
| In speech 你好 sounds like ní hǎo. How do you hear the first syllable? | hearing without audio | stays a listening item, pending audio |
| Which word means 'mobile phone'? 手机 / 电话 / 电脑, answer always first | answer position | the same options, shuffled when shown |
| Probe: 猫在椅子下 / 水在杯子里 / 苹果在椅子上 / 书在桌子上 | only one option is about the scene | 书在桌子上 / 桌子在书上 / 书在桌子下 / 在桌子上书 (TODO-6520) |
