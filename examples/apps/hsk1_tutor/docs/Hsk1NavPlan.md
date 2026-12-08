# StepByStep: the top menu after the learning path

Status: plan (2026-12-04, at the owner's request after the path map was chosen). Leaves TODO-6753 to TODO-6756.
Companion to `examples/apps/hsk1_tutor/docs/Hsk1PathPlan.md`.

## Why it changes

The menu today is Today · Skill Map · Tutor · Words · Assessment. Once the path map is the home page, three of these
overlap: Today becomes the map's Continue bar and review camp, "Skill Map" collides with the new map in name, and the
Tutor is where the Continue bar already leads. Several pages (Stories, Sounds, Flagged, Save and restore, About,
Coverage) have no place in the menu at all.

## One rule

Every page belongs to one of four places, and the menu names those places:

| Item | Question it answers | Pages under it |
| --- | --- | --- |
| **Path** (`/`) | Where am I, what is next? | the map, group pages, the Sounds guide (`/start/pinyin`), stories reached from a stop, region gates |
| **Practice** (`/tutor`) | Let me just study | the tutor session (due reviews first, then the current stop's next step), placement when it has not run |
| **Words** (`/words`) | Look something up | word list with one search and status filters, word pages, a Stories tab (`/stories`) |
| **Progress** (`/progress`) | How am I doing? | Skill Map, Assessment (the HSK-style check), practice history |

Everything else goes in a **More** menu at the end (a `<details>` dropdown, no script): Sounds guide, Flagged items,
Save and restore, About, Coverage (for course authors).

- The brand (步步 StepByStep) also links to `/`.
- "Today" is gone: nothing it showed is lost; it moves into the Continue bar and camp (TODO-6744, TODO-6745; done: `/` is the map and `/path` redirects to it).
- "Tutor" is renamed **Practice**; Practice shows the count of due reviews as a small badge.
- The Skill Map moves from `/map` to `/progress` (with `/map` redirecting), so "map" means the path only.
- The current item is the place the page belongs to: a group page lights Path, a word page opened from the list lights
  Words, Assessment lights Progress.

## Phone and desktop

- 375 px: the mark 步步 alone (the name hides under 420 px), then Path · Practice · Words · Progress · ⋯ in one row; the
  Continue bar stays at the bottom, so the menu never needs a second row or a bottom tab bar.
- Desktop: the full name, the same five items; the Continue bar sits under the header.

## Inside a session

The tutor, batches, a placement run, the assessment and a region gate keep the normal header and menu (decision
2026-12-04). The tutor and batches light Practice, placement lights Practice and the assessment lights Progress. The
session's progress bar sits in a header slot after the menu, with the close link ("End the session and go back to the
map") at its start: at wide widths the slot grows into the free space to the right of the nav, and at narrow widths
(phone) it wraps to its own full-width row directly under the menu. It is CSS only, with no script; the bar keeps its
`progressbar` role and label, and the group is named by the session title. The More menu is the normal one. Finishing
returns to the map with the new dot filled.

## The Words page and the Progress page (done)

- **Words** (`/words`) has a Words / Stories switch: two links in a `<nav class="switch">`, the current one
  `aria-current="page"`, no script. `/stories` shows the same switch and lights Words. Since TODO-6959 the page has one
  search (by Hanzi, pinyin, meaning or topic, field id `wq`) with the status filters All / Due / Learning / Mastered /
  Unseen as buttons of the same GET form (`?status=`); a search that finds no word offers to send the text to `/ask` as a
  quick question. Each Hanzi links to its word page, and below 720 px the rows are stacked cards.
- **Progress** (`/progress`) is one page, in this order: the learner's figures (skills at the target, words met, reviews
  due) and the words mastered / being learned / not asked yet (each a link to the filtered Words list), the Assessment
  entry (an attempt in progress, the last result in one line with links to the result and the unlock rules, or whether
  the assessment is open or locked), the Skill Map (mastery target, the branches, the selected skill's detail, the word
  groups) and the practice history (the same list the Save and restore page shows). How much of the syllabus the course's
  items cover is author-facing and lives on `/coverage`. `/assessment` still lights Progress.

## The Practice badge on every page

The badge is the number of skill reviews due today. Every page that shows the menu passes it:

- Pages with a session compute it from the learner.
- Session pages (tutor, batches, placement, assessment) compute it in `focus_begin`, from the learner and the wall-clock
  day (`today_number`, now in `web_pages.prime`), so no caller threads a day through.
- `/about`, `/ask` and the standalone `/word?w=N` open no session (a rule that keeps them from changing anything). They
  read the `learner` cookie and the saved state file with `saved_due_count` (main.prime): the cookie is checked with
  `session_id_valid` before it names a file, the file is only read, and no session, cookie or file is created or written.
  A visitor with no cookie or no saved file sees no badge, because there is nothing due to count. The state is parsed
  on each of those requests (a few milliseconds); these pages are light and rarely requested.

## Leaves

| Leaf | Part |
| --- | --- |
| TODO-6753 | The new menu: Path · Practice · Words · Progress · More, current-item mapping, `/progress` with `/map` redirect |
| TODO-6754 | Words page: Ask search on top, a Words / Stories switch (done) |
| TODO-6755 | Progress page: Skill Map, Assessment entry and practice history together (done) |
| TODO-6756 | Session progress bar inside the normal header for tutor, placement, assessment and gates |
| TODO-6757 | The Practice badge on every page, session or not (done) |
