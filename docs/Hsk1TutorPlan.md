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
