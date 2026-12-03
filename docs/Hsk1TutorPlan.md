# HSK 1 Mandarin Tutor: Plan

Classification: **design direction**. The open work is the `hsk1-tutor` lane in `docs/todo.md`.

Inputs: the full brief in `docs/hsk1_tutor_brief.md` (requirements, mastery rules, acceptance checks) and the UI mockup
in `docs/hsk1_mockup/*.dc.html` (published at claude.ai/artifact/GjgnTnESET9yYQDtEGbnw6; open the files in a browser
or read the markup for layout, copy and colors: Today, Skill Map, Tutor, Tutor on phone, Find my level, Final
assessment; palette ink `#16181D`, paper `#F1EFEA`, border `#D3D0C8`, accent `#B42318`).

## Shape

A server-rendered web app in PrimeStruct at `examples/apps/hsk1_tutor/`, an optexe binary on `/std/web` (`WebApp<State>`,
regions, fragments, sessions), as in `examples/apps/todo_web`. No Docker. No accounts, no model.
The brief says React/TypeScript/Vite for a new project; the user chose PrimeStruct instead, so the brief's stack
sentence is replaced by this plan and every other requirement stands.

- **Course data** (JSON files in `examples/apps/hsk1_tutor/course/`, read and validated at startup): syllabus edition and source, skill nodes with stable IDs
  (P1..Q4, 7 branches, DAG), vocabulary inventory, items with tags (vocabulary, grammar, skill, modality, difficulty,
  format, scoring rule), lessons, placement items, withheld assessment items, final-assessment forms.
- **Engine** (no I/O, unit-testable): evidence log, level 0..5 with Not assessed flag, promotion rules (two independent
  checks, one delayed), FSRS-6 review scheduling (engine_fsrs.prime) on an injectable clock, failed-review demotion, partial indirect
  credit cap, next-task chooser, tutor state machine (one question per turn, narrowing, explain-after-attempts,
  retest, Just tell me = assisted), answer grading by structured rubric (typed Hanzi with variants, pinyin with tone marks
  or numbers, word order, choice), progress percentages and the Unicode text map.
- **State**: per-visitor session, exported/imported as compact versioned JSON (`/std/json`), persisted on the server
  and in `localStorage` through one small static script for client needs (IME composition-safe Enter, localStorage sync). Audio and microphone are
  deferred (decided 2026-12-03): listening and speech evidence stays pending.
- **Screens** follow the mockup: Today (one recommended action, 5/10/20 min, due list, course mastery), Skill Map,
  Tutor (prompt and answer area first, progress beside it, Just tell me / Easier / Harder, I don't know, Can't
  listen now), Find my level (5 questions, one at a time, no feedback), Assessment (gated, resumable, feedback at the
  end), responsive down to 390 px, keyboard focus visible.

## Leaves

TODO-6401 data, TODO-6402 engine, TODO-6403 shell and Today/Skill Map, TODO-6404 Tutor and placement and audio,
TODO-6405 assessment, coverage audit and the brief's acceptance checks. Content authoring is incremental: the data
leaf lands the structure plus a complete vertical slice (every skill node has at least a few items, the location
branch is full); remaining syllabus entries are filled by follow-up leaves the audit page lists as gaps.

## Course data (TODO-6401 and TODO-6412, landed)

The course is data. `examples/apps/hsk1_tutor/course/` holds nine JSON files: `course.json` (the syllabus record, 7 branches
and the 24 skill nodes of brief section 2; the brief's table has 24 nodes, not 28), `vocabulary.json` (the inventory),
`lessons.json` (18 lessons), `points.json` (the grammar points and tasks the audit expects), and the item banks
`items_sound.json`, `items_sentence.json`, `items_location.json`, `items_reading.json` and `placement.json` (checks,
remediation, withheld and the five placement items). Each file but `course.json` is one array of objects; every field is a
string except the integers `number`, `lesson`, `difficulty` and `vocabularyTotal`. Lists in a record are space-separated
strings; answer variants are separated by `|`. Item words are annotated tokens.

`course_types.prime` holds the structs (`Course` and the records), `course_load.prime` turns the text of the files into a
`Course` (no I/O, so the VM runs it: `parse_course`, `parse_valid_course`), `course_read_os.prime` reads the files from
`COURSE_DIR` with `/std/os` for the server (`load_valid_course`), and `check_support.prime` reads them with `/std/file` for the
VM checks (the working folder is the repository root, because `/std/file` opens a literal path). A file that cannot be read,
is not JSON, has an entry of the wrong shape or breaks a rule stops the server before it listens, with a message that names
the file and the entry: `items_location.json: entry 2 (L1-c2): field "prompt" is missing or not a string`.

The validator (`course_validate_*.prime`) checks the data: every token is in the inventory, no scored item uses a word
before its lesson introduces it (a placement item may `probe` words, an item may `gloss` words), every Hanzi of a prompt or
answer belongs to a token, the skill graph is acyclic, and every skill has two checks, a remediation item and two withheld
items. `course_coverage.prime` reports which entries are taught and practised and lists the gaps. Run it from the
repository root with `primevm examples/apps/hsk1_tutor/course_check.prime` (ctest `PrimeStruct_hsk1_course_vm`, which also
runs `load_check.prime`: the counts and sample entries of the former struct literals, and broken files that must be refused).
Every entry was compared with the official syllabus text by TODO-6407 (2026-12-03, H_DG_1110, published 2025-11) and is `verified`, or `outside` when the syllabus does not list it. Content
authoring (TODO-6407 to TODO-6410) is editing these files.

Moving the content out of struct literals did not shrink the optimized C++ the way TODO-6427 hoped: the structs now hold
`String` values, and the field-wise copies of an `Item` (16 strings) cost more generated code than the data did (13.4 MB and
571,503 lines before, 16.2 MB and 692,702 lines after; `--emit=optexe` 3 min before, 4 min after on the development
machine). See the leaves filed with TODO-6412.

## Engine (TODO-6402, landed)

`examples/apps/hsk1_tutor/engine_*.prime` is the engine, with no I/O (`engine_course.prime` imports the course types, the validator and the loader for it).
Its rules are written at the top of `engine_evidence.prime` and `engine_tutor.prime`; in short:

- **Evidence** is per skill and per modality (listening, reading, production, speech): each answer is logged with its
  outcome (correct, wrong, skipped, inconclusive, assisted, partial), its help (independent, scaffolded, assisted, retest
  after an explanation, placement, correction loop) and what level the item and the help can support. A skill's level is the lowest level
  over the modalities it needs that can be done now; speech, and listening while audio is off, stay *pending* and never count.
- **Promotion**: level 1 needs one check, a higher level two checks on different items after the last level change, one of
  them delayed (a later day, or after three answers on other skills) and not a retest right after an explanation. Scaffolded
  answers support level 3 at most, an immediate retest level 2 at most, assisted answers none.
- **Review**: FSRS-6 with its 21 default weights (`engine_fsrs.prime`; py-fsrs formulas, no fuzzing, desired retention 0.9) on a day
  number the caller passes in. Each skill keeps a card (stability, difficulty, last review day); a due independent success is
  graded Good (Hard after a scaffold), a wrong independent answer on a due skill is graded Again, lowers that modality by one
  level and opens a retry that a later success clears (more misses meanwhile lower nothing more). A pass on the day of the
  first one is not a review. Indirect credit is capped at nine tenths of a check and never promotes.
- **Chooser** (`choose_task`): due reviews, retries, recent misses, the focus, weak prerequisites of work in progress, then
  readiness for new work (prerequisites at level 3), skipping modalities that cannot be done now.
- **Tutor** (`tutor_*`): one question per turn; a miss asks a narrower question (a first miss on a typed check, and a first
  recall miss on a word, shows a four-option choice probe first, then the original question again without the options, and
  only a second miss shows the answer: `engine_scaffold.prime`, neither attempt is independent evidence and a scaffolded
  right word recall is graded Hard), a second miss explains and retests with a fresh item; Just tell me, I don't know, Can't listen now, Easier and Harder; a stale turn number records nothing.
- **Grading** (`grade_answer`): choice, typed Hanzi with variants (white space, punctuation and full-width forms ignored),
  pinyin with tone marks or numbers, word order, rubric answers; uncertain grading is inconclusive.
- **State**: `export_state` / `import_state` write and validate version 1 JSON and answer a readable error.

`engine_check.prime` holds the checks (ctest `PrimeStruct_hsk1_course_vm`, run on the VM:
`primevm examples/apps/hsk1_tutor/engine_check.prime`).

## Web shell (TODO-6403, landed)

`examples/apps/hsk1_tutor/main.prime` (with `web_pages.prime` and `web_style.prime`) is the `WebApp` named **StepByStep**
(brand mark 步步). Build and run: `primec --emit=optexe examples/apps/hsk1_tutor/main.prime -o hsk1_tutor --link-arg
stdlib/std/net/native/net_shim.cpp --link-arg stdlib/std/os/os_posix.cpp`, then `PORT=8080 DATA_DIR=state ./hsk1_tutor`
(`PORT=0 BIND=loopback` for a free loopback port). `deploy/` holds the Dockerfile and `prepare.sh` for the container (the image copies the course JSON files to `/course`).

- Screens: **Today** (the chooser's recommended action, session length 5/10/20 min, due list, course mastery), **Skill Map**
  (seven branches, five-segment levels, Not assessed and pending tags, selected-skill panel with evidence by modality,
  target Independent/Full mastery, focus, syllabus coverage apart from mastery), the copyable **text map**, **Save and
  restore** (export JSON, validated import). The Tutor, the Assessment and the coverage audit followed in TODO-6404 and TODO-6405.
- State: one `Sessions<Learner>` entry per visitor in memory plus a `learner` cookie (one year) that names
  `DATA_DIR/<id>.json`, written after every change and read when a visitor has no session (a restart). Export and import use
  the engine's version 1 JSON; an invalid or incompatible text changes nothing.
- The stylesheet is the static file `/static/style.css` served from the compiled-in `stylesheet_text()`; pages reflow from
  720 px down to 390 px, focus is always visible, targets are 44 px, mastery has a text and a `progressbar`.
- Not in the shell: TLS (put a proxy in front), listening and speech (pending).

`web_check.prime` checks the pages and the stylesheet on the VM (ctest `PrimeStruct_hsk1_course_vm`).

## Tutor and Find my level (TODO-6404, landed)

`web_tutor.prime` builds the question pages, `engine_placement.prime` is the placement state machine, `web_script.prime`
is the one script, and `main.prime` holds the routes (`/tutor`, `/tutor/answer`, `/tutor/dont-know`, `/tutor/cant-listen`,
`/tutor/just-tell-me`, `/tutor/easier`, `/tutor/harder`, `/placement`, `/placement/start|answer|dont-know|cant-listen`,
`/placement/result`, `/static/app.js`).

- One question per page. A choice item shows radio buttons (options are read from the prompt text), typed, pinyin and rubric
  items one text field (`lang="zh-Hans"`, so an input method composes into it), an order item one button per word that
  appends it to the field. Every form posts the turn number, so a repeated or stale submit records nothing.
- Escapes are one press each: I don't know, Can't listen now (skips and records pending evidence), Just tell me, Easier,
  Harder. `GET /tutor` resumes the pending question, from the session or from the saved learner file.
- Find my level asks the placement items one at a time (the course's 3 to 5), shows no correctness until the end page, and
  records evidence with help level 4. Today offers it until it is taken.
- The one script (`/static/app.js`, under 4 kB): Enter does not submit while an input method is composing
  (`compositionstart`, `compositionend`, `isComposing`, key code 229, and a 40 ms window after `compositionend`), word buttons
  fill the field, and `/export.json` is copied to localStorage (`stepbystep-state`) after each page load. Without the script
  every form still works.
- Audio is deferred: a listening or speech item is shown without its question text, with a notice, and only Can't listen
  now applies, so those levels stay pending.

`web_tutor_check.prime` checks the pages, the actions and a full placement on the VM.

## Assessment and coverage audit (TODO-6405, landed)

**Word reviews**: `engine_words.prime` gives each vocabulary entry a recognition and a recall track with its own FSRS-6 card
(`engine_words_state.prime` saves them), the Tutor asks one every third question (a due track first, else the next word of a
taught lesson), and `web_words.prime` is the `/words` page (`/tutor?word=N` practises one). A track is mastered after two delayed
passes; a pass on the day of the previous review earns none.

`engine_assessment.prime` is the state machine, `web_assessment.prime` and `web_coverage.prime` the pages; the routes
(`/assessment`, `/assessment/start|answer|dont-know|cant-listen|preview`, `/coverage?q=`) are in `main.prime`.

- **Gate**: every skill at the target in every modality it needs (`skills_at_target`, so pending speech or listening blocks
  it) and a complete audit (no gaps, every syllabus word listed, `verification` "verified"). The shipped course meets
  neither, so the assessment is locked by design until TODO-6407 to TODO-6410 (content) and audio exist. A learner can
  switch on a labelled **preview** (`/assessment/preview`, stored as `assess.unlocked` in the state) that skips both rules,
  does not ask audio questions and never awards course mastery.
- **Form**: one withheld item per skill, the least exposed first (so the next attempt is fresh while the course has
  fresh items), interleaved across the branches, then the three "SC" steps of the scenario (items `SC1-a..c`, `SC2-a..c` in
  `items_reading.json`: read a changed time, ask where, reply with time and place). A reviewer item is never chosen.
- **Flow**: one question per page, no feedback until the last, `assessTurn` makes a repeated or old submit stale, the
  position (`assessItems`, `assessPos`, `assessResults`) is saved and exported, so reload and import resume without
  duplicate credit. Each answer is also ordinary independent evidence. A skipped (audio) item leaves its skill pending: a
  real attempt with a pending skill ends "pending", never "passed".
- **Result**: per skill and scenario verdicts with the right answers shown only now. Failure sets the focus to a failed skill and
  links the tutor per skill (remediation first); pass schedules the maintenance reviews and shows the final map, the three
  weakest areas by evidence and the first review day. The outcome is labelled "Course mastery", or "not course mastery"
  for a preview.
- **Coverage audit page**: the audit report as figures, gaps by kind, the unlock verdict and the inventory table with a
  server-side `?q=` search (Hanzi, pinyin, meaning, topic).

`assessment_check.prime` plays whole attempts on the VM (pass, weak skill, scenario failure, preview, pending, resume
through export and import, tampered state, coverage search).

## Acceptance run (TODO-6437, 2026-12-03)

Run in a browser against the deployed build at https://stepbystep.heuristics.art, with audio off.

| Check (brief section 9) | Result |
|---|---|
| 1. Five-question placement | Passes: one question per page, no feedback until the result, untested skills stay Not assessed. Two of the five are listening questions that can only be skipped (TODO-6444), and right answers do not show as provisional levels or land under the wrong modality (TODO-6441). |
| 2. Wrong location answer | Partly: the tutor narrows and retests with a new example, but a wrong order is graded correct (TODO-6440), the explanation comes on the first miss and names the wrong cause, and the immediate retest counts as independent evidence (TODO-6443). |
| 3. Repetition, delayed checks, failed review | Not observable in one sitting: a review is scheduled ("In 1 days", TODO-6445); the rules are pinned in engine_check. |
| 4. Prerequisites, overrides, modality, coverage | Prerequisites and overrides pass (a warning, the choice kept). Modality attribution fails for placement (TODO-6441). The coverage audit runs. |
| 5. Audio and microphone off | Passes: listening and speech stay pending and are skipped without loss. |
| 6. Reload, export/import, IME, keyboard, 390 px | Passes: a reloaded submit says "already answered"; bad JSON and a wrong version are refused; restore works mid-practice and mid-assessment; Chinese text, Enter and buttons work; no horizontal overflow at 390 px. The answer box takes no focus (TODO-6445). A system IME was not driven. |
| 7. Both assessment paths | Passes: an all-correct preview passes (20 of 24 skills, 4 audio-pending, scenario passed); one wrong location answer gives "Not yet" for L2 with the answer and targeted practice. A preview changes the learner's levels (TODO-6442). |
