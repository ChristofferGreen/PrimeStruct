# StepByStep: the learning path

Status: plan (owner's direction, 2026-12-04). Leaves TODO-6740 to TODO-6746. The look comes from the mockup in
`examples/apps/hsk1_tutor/docs/mockups/path_map.html` (made with Fable 5.2 at the owner's request: fun, bright and Nintendo-like in spirit, with
only original art).

The course becomes one road. The home page is a map of that road, and the app is, in essence, walking it: the next step
is always the next stop.

## 1. The map

- One vertical winding path, top to bottom, that reads on a phone (375 px) without sideways scrolling and breathes on a
  desktop. No character walks it; a "you are here" marker (a banner or lantern, not a figure) stands at the learner's
  current stop.
- **Regions** are themed bands with their own flat landscape (rice terraces, a river with a bridge, a market street, a
  mountain pass with a pagoda, and so on). Proposed split of the 29 groups: Hello (groups 1 to 5), Asking (6 to 10),
  Time (11 to 15), Daily life (16 to 20), Town (21 to 24), School and work (25 to 29). The road starts at stop 1,
  "Me and you". The pinyin guide ("Sounds", 拼音) is not a stop of the road but a **side quest** (decided 2026-12-04, TODO-6769): a short dotted branch
  leaves the road at stop 1 and leads to a small optional stop with a "Side quest" board, in the mockup's side-loop style.
  It links to `/start/pinyin`, shows done once the guide is seen, and never locks anything. It is the `side` object of the
  Hello region in `path.json` (`after`, `title`, `icon`, `link`); `after` must be the first group of the first region, the only place the layout
  draws it. A new learner stands at stop 1 and Continue opens that group page; the guide is never forced, and only its own stop
  on the map offers it (no hint text above the map; owner, 2026-12-04). "Find my level" and "Start from the
  beginning" still go through the guide (`next=`), and the More menu keeps its "Sounds guide" entry.
- **Stops** are the word groups, each with one big character as its icon. States: locked, ready (pulsing ring), in
  progress (ring filling), done (flag), mastered (star). Under each stop its title, always visible.
- **Step dots** between stops show the steps inside a group, filled red as done. A group has one dot per word batch, then one each for its sentences, story and questions (those it has content for), TODO-6742 and TODO-6774. The three later steps are recorded per group in `groupProgress` (engine_group_steps.prime): sentences are done after three of the group's own sentences were asked in a use question (fewer when it has fewer), the story when its page was opened, the questions when each story question was answered right once.
- **Forks**: where a group's `requires` allow another order (numbers needs nothing), the path branches into a short side
  loop and rejoins, so the learner sees a choice. A stop is a fork when it does not require the stop before it and the next stop does
  not require it (numbers, work and leisure); its loop carries an "Any order" signpost.
- **Gates** close each region: a checkpoint tied to the region's skills (G1, L1, Q2 ...), a short mixed check that gives
  skill evidence. Passing it opens the next region. Each gate links to the Skill Map, which stays as the detail view.
  Built in TODO-6743 (`engine_gates.prime`, `web_gate.prime`): the moon gate on the map is a link to `/gate?region=ID`, which shows what
  the check asks, the gate skills with their Skill Map links and a Start button. The check is six to eight questions: one new
  withheld question for each gate skill that has one that can be answered without sound, filled up to eight with words of the
  region's groups (at least three; the least recently seen, half from Hanzi to meaning and half typed). It runs on the session
  pages of the final assessment (`focus_begin`, the progress bar in the header, no feedback until the end, a stale turn records
  nothing) and every answer is ordinary evidence: a skill answer is independent evidence, a word answer a review of its track.
  **Pass rule: at least three quarters right (6 of 8).** A pass is stored in `Learner.gatesPassed` (the `gates` object of the
  export), shows the gate open on the map and opens the next region:
  while the gate before a region is closed its groups are locked (shown locked, with "Requires the Hello gate (not yet)" on the
  groups list). A group the learner already began stays in progress, the side quest and the forks keep their own rules (a fork
  inside a later region waits with that region), and a failed check changes nothing but the evidence: the result page names the
  skills to practise (links to `/tutor?skill=`), the words missed, Practice and the Skill Map, and never blocks the reviews. A
  passed gate stays open. When nothing is ready or in progress the Continue bar offers the gate of the first region whose gate is
  closed, the last region's included.
  **The last region's gate** (TODO-6803) stands across the end of the road after the final stop, drawn like the others (the road
  bends once more and goes through it, on the phone and the wide map) and linking to `/gate?region=school-work`; it opens no next
  region, passing it only shows it open. **Old states** (TODO-6802): a state saved before the gates has no `gates` object, so no
  gate was passed; one shared answer, `region_gate_open` (`engine_gates.prime`), treats a gate as open when it was passed or when
  any group of the region after it has a `groupProgress` entry with batches above 0. The group locks, the map's walls, the gate
  page and Continue all use it, so an imported old state shows the Hello gate open and its later stops as the requirements say.
- **Review camp**: when reviews are due, a camp stands beside the current stop with the count. One tap away; it never
  blocks the path.
- A **Continue** bar (bottom on a phone, top on a desktop) opens the next thing to do: due reviews first if many, else the
  next step of the current stop.

## 2. Build

- Server-rendered SVG plus CSS, no script needed; links on every stop. An ordered list of the same stops follows the map
  for screen readers and keyboards.
- `course/path.json` names the regions (title, landscape, groups in order, gate skills); the check validates it against
  groups.json and course.json (every group in exactly one region, order respects `requires`).
- Layout is computed: stops placed along a curve per region, forks from `requires`, so adding a group needs no drawing.
  Region landscapes are flat SVG scenery: the parts are in `web_path_art.prime` (ported from the mockup, with the mockup's sizes) and `web_path_scene.prime` places them in the margins the road leaves free, one list of two or three parts per row, mirrored on the right (colours through the `--m-*` variables so dark mode follows). The first region is the mockup's own (rice terraces, bamboo, and at stop 1 the river, the stone bridge on the road and the Start post, left of the first stop, with the "You are here" banner on its right); the second, Asking, is the mockup's market street (stalls, houses, lantern strings), so its landscape key `river-bridge` now draws that; the others are made from the same parts.
- **Wide layout** (TODO-6773, `web_path_wide.prime`): above 720 px the page shows a second svg, 960 units wide, instead of the phone one (a CSS media query; both are in the page, one wrapper, and the same CSS classes colour both). It is the mockup's desktop frame: two stops per row, the same serpentine of long rows joined by half-circle turns, a fork on a row of its own with its loop hanging below, and a region ending at a row's end where the road goes down through the moon gate (right gate: the sign stands left of the road, left gate: right of it). The stops are placed on a second copy of the stop list (`path_stops_wide`), so states, dots, forks, walls, the camp and the banner are the same code with a `PathFrame` that says which layout is drawn. Scenery stands in the two side columns and in the pocket the bend leaves free (the phone's part lists, mirrored and shifted), with a small part between two labels. The road is 26 units wide on both layouts (33 with its outline, loops 20 and 27), as in the mockup (`lw = 26`); the phone's was 44 until TODO-6791. The one `id="here"` is an empty span in the wrapper whose `top` is a percentage per layout, so `/#here` scrolls to the current stop on either. The Continue bar stays under the header, as wide as the map.
- Dark mode follows the app's palette.

## 3. What changes

- `/` becomes the map; the current Today content (reviews due, next step) moves into the Continue bar and the review camp.
- A group's page and the Tutor remain where the stops lead; finishing a step returns to the map with the new dot filled.

## Leaves

| Leaf | Part |
| --- | --- |
| TODO-6740 | path.json: regions, order and gate skills, with its check |
| TODO-6741 | The map page: SVG path, stops, labels, states, the list version |
| TODO-6742 | Step dots and forks |
| TODO-6743 | Region gates: the mixed check and unlocking |
| TODO-6744 | Review camp and the Continue bar |
| TODO-6745 | The map becomes the home page |
| TODO-6746 | Region landscape art in the mockup's style |
| TODO-6769 | The pinyin guide becomes a side quest off stop 1 instead of the Sounds start stop |
