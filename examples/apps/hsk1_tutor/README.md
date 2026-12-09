# StepByStep: an HSK 1 Mandarin tutor

A server-rendered web app in PrimeStruct (`/std/web`), compiled to one optimized native binary. No accounts, no model,
no database: the course is JSON files, the learner's state is one JSON file per visitor. The plan and the rules are in
`examples/apps/hsk1_tutor/docs/Hsk1TutorPlan.md`; the requirements are in `examples/apps/hsk1_tutor/docs/hsk1_tutor_brief.md`.

## Build and run

From the repository root, after `./scripts/compile.sh --release --skip-tests`:

```bash
./build-release/primec --emit=optexe examples/apps/hsk1_tutor/main.prime -o hsk1_tutor \
  --link-arg stdlib/std/net/native/net_shim.cpp --link-arg stdlib/std/os/os_posix.cpp
PORT=8080 DATA_DIR=state COURSE_DIR=examples/apps/hsk1_tutor/course ./hsk1_tutor
```

Open `http://localhost:8080/`. `PORT=0 BIND=loopback` picks a free port and listens on 127.0.0.1 only. The optimized
compile takes several minutes. A course file that is missing, malformed or breaks a rule stops the server before it
listens, with a message naming the file and the entry. `deploy/` has the container recipe (see `deploy/README.md`).

## Screens

- **Path** (`/`, the home page; `/path` redirects here): the learning path map with the Continue bar and the review camp
  (one stop per row on a phone, two per row above 720 px, TODO-6773),
  then three progress figures, what is due (or how the tutor works), 5/10/20 minute sessions, Find my level, Ask a quick
  question and course mastery.
- **Ask a quick question** (`/ask?q=`): a word (Hanzi, pinyin or English) or a grammar point answered from the course data with
  its lesson example; it opens no session, so the learner's state is unchanged.
- **Skill Map**: the 24 skills in seven branches, levels 0 to 5, the target (Independent or Full mastery), focus.
- **Tutor**: one question per turn, a choice probe, then the question again without options, after a first typed miss (a narrower question for choice items), explanation after two, retest with a fresh item.
- **Sentence questions** (TODO-6587, `engine_use.prime`, `web_use.prime`): the use track of a word asks a course sentence the selector picked.
  Frame A (use level new) shows the sentence with the word blanked and its meaning and takes the word from four tiles or typed; frame H
  (after a delayed pass) shows the meaning and takes the whole sentence by tiles or typing. Typed answers count in full, tiles half.
- **Tiles** (TODO-6585): a typed sentence question of the Tutor can also be answered by tapping word tiles (`engine_tiles.prime`).
  The tiles are the words of the item's first accepted answer, shuffled the same way on every reload, buttons in the tab order
  with the pinyin under them (it can be hidden), picked with the number keys and removed by tapping them in the sentence. A
  Type / Tap words toggle above the answer is remembered per learner (tiles are the default under 720 px until the learner
  chooses). The page works without the script: the tiles and the toggle post to `/tutor/tile`. A right tile answer counts half
  as much as a typed one: graded Hard instead of Good, half a check toward a level (`Evidence.halves`), half a delayed pass for
  a word track (`word_record_tiles`). A wrong tile answer is a full miss. The toggle says "Tiles count half" and the first-step
  guide explains it.
- **Distractor tiles** (TODO-6586, `engine_distractors.prime`): tile questions also show words that tempt (a partner such as
  不 and 没 or 吗 and 什么, a word that shares a character, a word of the same category), from the words the learner has met:
  none below skill level 2 for a Tutor question, then one, two, three; the build frame follows the use stage and the slot frames
  show up to three words the rules refuse per slot. A distractor is dropped when it in place of one answer word makes an
  accepted variant or a sentence the slot grader calls right. The gap frame offers only words the slot grader calls wrong in
  the gap and is typed when there are none.
- **Level 5** (Skill Map detail, `/explain?skill=`): level 4 rises to 5 only with a transfer item (a new harder item, one that
  supports level 4, answered on your own after level 4 was earned) and a met explanation: the learner writes the skill's
  explanation prompt, sees the rubric and a model answer next to their text, and marks it met or not met. No reviewer
  exists yet, so the record says `self-checked`; the Skill Map shows the basis and the export carries every explanation.
- **Words** (`/words`): every vocabulary entry with its pinyin, meaning and the status of its three review tracks, recognition
  (Hanzi to meaning), recall (meaning to Hanzi) and use (the word in a sentence, asked by the sentence questions above), each scheduled by FSRS-6; "Practise this word" asks it now. The Tutor mixes
  one word review into every third question.
- **Conversations** (`/roleplays`, TODO-6950, `engine_roleplay.prime`, `web_roleplay.prime`, `course/roleplays.json`):
  multi-turn text roleplays of the HSK 3.0 communicative tasks, 3 to 5 turns each. The partner's lines are in characters
  (pinyin and meaning under Help); the learner types each answer. An accepted answer is right; an answer in the learner's own
  words passes when it is made of course words, has the words the reply needs and no slot rule refuses a pair of it (a pair
  no rule covers passes as "not fully checked"); the reply it meets picks the partner's next lines. After two misses or on
  "Show me an answer" the model answer is shown. Nothing is recorded: the talk so far travels in the form, so it works
  without the script. The coverage audit counts the tasks that have a conversation. The judging rules and every scenario
  are in `docs/review/roleplay-2026-12.md` (native review: TODO-6888).
- **Find my level**: five questions, no feedback until the end.
- **Assessment**: the final assessment (below). **Coverage audit** (`/coverage`): syllabus figures, gaps and the
  searchable vocabulary inventory.
- **Flagged answers** (`/flagged`): a wrong typed answer offers "I think my answer is right"; the item, the answer and the
  day are kept and listed with what the course expected (and exported). A flag gives no credit and changes no level; the
  course owner adds the variant to the item's answers in the course files, and the item counts when it is answered again.
- **Save and restore** (`/export`): copy or download the state as versioned JSON; a pasted state is validated first.
- **Use another device** (`/export`, then `/sync` on the other device): a one-time sync code (60 random bits, 10
  minutes, single use, revocable), its link or the link's QR code (drawn by the app as an inline SVG, web_qr.prime)
  lets a second browser continue the same progress without copying JSON;
  two browsers that share it never overwrite each other's newer progress. No account or password.

## The final assessment

It unlocks when every skill is at your target level in every modality it needs and the syllabus coverage audit is
complete and checked against the official text. One new withheld question per skill (every skill has one in each of three forms, A, B and C, and the four scenarios SC1 to SC4 are
forms of their own: `form` in the items, checked by course_validate_forms.prime), mixed across the seven branches,
then a three-step scenario (read a message with a changed time, ask where to meet, reply with time and place), then
twelve vocabulary questions: words the course has taught, the ones seen least recently first, half Hanzi to meaning and
half meaning to Hanzi (a real attempt records them on the word reviews; they are scored but do not decide the verdict). Nothing
is marked until the last question; you can stop (Save and stop) and continue later, also after a reload or an
export and import, without any answer counting twice. Every skill and the scenario must pass. After a failure (a real attempt, not a preview) each failed skill drops one level in the modality of the missed question
and gets a retry scheduled, and the
result lists the skills to practise (the tutor starts them with narrower questions) and the next attempt uses fresh
questions where the course has them. After a pass it shows the final map, the weakest areas by evidence and the first
maintenance review.

**In this version it cannot unlock by itself**, for two reasons that are content and audio work, not assessment work:
the inventory lists all 300 syllabus words and is verified against the official text (HSK 3.0 Level 1, November 2025), but most of the new words, grammar points, tasks and recognition characters are not yet taught or practised (the coverage audit lists exactly which), and listening and speaking
evidence stays pending until audio exists, so skills that need it never reach the target. To try the assessment anyway,
open **Assessment** and press **Unlock a preview** (the card labelled "Preview for testing"). A preview attempt skips the
unlock rules, does not ask the questions that need audio, and its result says "not course mastery".

## Checks

The course rules live in one place, the app's `course_validate_*.prime`: they run when the server loads the course, and a
course that breaks one stops the server before it listens (about 5 s from a cold start of the `clang++ -O0` build, under
2 s at `-O2`). Everything else checks against them. From the repository root:

```bash
python3 examples/apps/hsk1_tutor/scripts/check_hsk1_course.py
```

is the fast path, under a second (ctest `PrimeStruct_hsk1_course`): every course file parses, ids are unique and
references resolve, and every sentence carries its tags (targets, patterns, length band;
examples/apps/hsk1_tutor/docs/Hsk1SentencePracticePlan.md section 6). It mirrors part of the app's rules in Python.
`--sentences` also prints how many sentences each word has per length band; `scripts/check_hsk1_images.py` and
`scripts/check_hsk1_strokes.py` check the pictures and the stroke data.

The compiled checks build native programs from this folder (`primec --emit=optcpp`, then `clang++ -O0`) and run under
ctest; `scripts/check_hsk1_native.py --primec PRIMEC --build-dir DIR {build,course,engine}` runs them by hand:

- `PrimeStruct_hsk1_native_build` builds `engine_check_native.prime` (skipped while nothing it reads changed; only
  `primec` runs when the compiler changed but the C++ it emits did not). The program loads the course with the app's
  own validators first, and on a course that breaks one it prints every problem and exits 101.
- `PrimeStruct_hsk1_native_course` runs it on broken copies of the course (an unknown word, a missing withheld item, a
  bad word in a reading piece, an unknown grammar point), where `check_hsk1_course.py` must report the same problem: a
  Python rule that drifts from the app fails the entry.
- `PrimeStruct_hsk1_native_engine` runs it on the shipped course, which must pass the validators, and checks the
  scheduler, grading, slots, distractors and the state export.
- `PrimeStruct_hsk1_routes` (`scripts/check_hsk1_routes.py`) builds the app (stamped the same way), starts it on a free
  loopback port with a scratch `DATA_DIR`, checks the pages, `/healthz`, a 404, the export and import of the state and
  a refused import, and stops it.

Before a deploy, `examples/apps/hsk1_tutor/scripts/check_hsk1_startup.py` (after `deploy/prepare.sh`) builds the app and
starts it once on a course folder, and passes only when it listens; `--course DIR` checks a copy of the course (see
`deploy/README.md`).
