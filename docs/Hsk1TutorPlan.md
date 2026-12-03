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

- **Course data** (`course_*.prime`, bundled in the binary): syllabus edition and source, skill nodes with stable IDs
  (P1..Q4, 7 branches, DAG), vocabulary inventory, items with tags (vocabulary, grammar, skill, modality, difficulty,
  format, scoring rule), lessons, placement items, withheld assessment items, final-assessment forms.
- **Engine** (no I/O, unit-testable): evidence log, level 0..5 with Not assessed flag, promotion rules (two independent
  checks, one delayed), review ladder 1/3/7/14/30 days on an injectable clock, failed-review demotion, partial indirect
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

## Course data (TODO-6401, landed)

`examples/apps/hsk1_tutor/course_*.prime` hold the course as structs in vectors (`course_types.prime`): the syllabus
record, 7 branches and the 24 skill nodes of brief section 2 (the brief's table has 24 nodes, not 28), the vocabulary
inventory, 18 lessons, the grammar points and tasks the audit expects, and the item bank (checks, remediation, withheld
and the five placement items). Lists in a record are space-separated strings; answer variants are separated by `|`.
Item words are annotated tokens, and the validator (`course_validate_*.prime`) checks them: every token is in the
inventory, no scored item uses a word before its lesson introduces it (a placement item may `probe` words, an item may
`gloss` words), every Hanzi of a prompt or answer belongs to a token, the skill graph is acyclic, and every skill has
two checks, a remediation item and two withheld items. `course_coverage.prime` reports which entries are taught and
practised and lists the gaps. Run it with `primevm examples/apps/hsk1_tutor/course_check.prime` (ctest
`PrimeStruct_hsk1_course_vm`). Every vocabulary and grammar entry is `unverified` until TODO-6407 compares it with the
official syllabus text.

## Engine (TODO-6402, landed)

`examples/apps/hsk1_tutor/engine_*.prime` is the engine, with no I/O (`engine_course.prime` bundles the course data for it).
Its rules are written at the top of `engine_evidence.prime` and `engine_tutor.prime`; in short:

- **Evidence** is per skill and per modality (listening, reading, production, speech): each answer is logged with its
  outcome (correct, wrong, skipped, inconclusive, assisted, partial), its help (independent, scaffolded, assisted, retest
  after an explanation, placement) and what level the item and the help can support. A skill's level is the lowest level
  over the modalities it needs that can be done now; speech, and listening while audio is off, stay *pending* and never count.
- **Promotion**: level 1 needs one check, a higher level two checks on different items after the last level change, one of
  them delayed (a later day, or after three answers on other skills) and not a retest right after an explanation. Scaffolded
  answers support level 3 at most, an immediate retest level 2 at most, assisted answers none.
- **Review**: ladder 1/3/7/14/30 days (configurable) on a day number the caller passes in; an independent success on a due
  skill climbs a step, a wrong independent answer on a due skill lowers that modality by one level, resets the ladder and
  opens a retry that a later success clears (more misses meanwhile lower nothing more). Indirect credit is capped at nine
  tenths of a check and never promotes.
- **Chooser** (`choose_task`): due reviews, retries, recent misses, the focus, weak prerequisites of work in progress, then
  readiness for new work (prerequisites at level 3), skipping modalities that cannot be done now.
- **Tutor** (`tutor_*`): one question per turn; a miss asks a narrower question, a second miss explains and retests with a
  fresh item; Just tell me, I don't know, Can't listen now, Easier and Harder; a stale turn number records nothing.
- **Grading** (`grade_answer`): choice, typed Hanzi with variants (white space, punctuation and full-width forms ignored),
  pinyin with tone marks or numbers, word order, rubric answers; uncertain grading is inconclusive.
- **State**: `export_state` / `import_state` write and validate version 1 JSON and answer a readable error.

`engine_check.prime` holds the checks (ctest `PrimeStruct_hsk1_course_vm`, run on the VM:
`primevm examples/apps/hsk1_tutor/engine_check.prime`).

## Web shell (TODO-6403, landed)

`examples/apps/hsk1_tutor/main.prime` (with `web_pages.prime` and `web_style.prime`) is the `WebApp` named **StepByStep**
(brand mark 步步). Build and run: `primec --emit=optexe examples/apps/hsk1_tutor/main.prime -o hsk1_tutor --link-arg
stdlib/std/net/native/net_shim.cpp --link-arg stdlib/std/os/os_posix.cpp`, then `PORT=8080 DATA_DIR=state ./hsk1_tutor`
(`PORT=0 BIND=loopback` for a free loopback port). `deploy/` holds the Dockerfile and `prepare.sh` for the container.

- Screens: **Today** (the chooser's recommended action, session length 5/10/20 min, due list, course mastery), **Skill Map**
  (seven branches, five-segment levels, Not assessed and pending tags, selected-skill panel with evidence by modality,
  target Independent/Full mastery, focus, syllabus coverage apart from mastery), the copyable **text map**, **Save and
  restore** (export JSON, validated import). Tutor, Assessment and the coverage audit are placeholders that keep the nav.
- State: one `Sessions<Learner>` entry per visitor in memory plus a `learner` cookie (one year) that names
  `DATA_DIR/<id>.json`, written after every change and read when a visitor has no session (a restart). Export and import use
  the engine's version 1 JSON; an invalid or incompatible text changes nothing.
- The stylesheet is the static file `/static/style.css` served from the compiled-in `stylesheet_text()`; pages reflow from
  720 px down to 390 px, focus is always visible, targets are 44 px, mastery has a text and a `progressbar`.
- Not in the shell: a client script (no localStorage sync, no IME handling; both come with the Tutor, TODO-6404), TLS (put a
  proxy in front), listening and speech (pending).

`web_check.prime` checks the pages and the stylesheet on the VM (ctest `PrimeStruct_hsk1_course_vm`).
