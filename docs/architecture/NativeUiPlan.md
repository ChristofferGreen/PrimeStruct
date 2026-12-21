# Native UI: Plan

Status: in progress (2026-10-08). The C ABI header, the headless backend and the engine bindings exist
(`runtime/ui/include/primec/ui/`, `runtime/ui/src/`; TODO-5528); the rest is tracked as the TODO slices in section 11.

PrimeStruct programs get desktop GUIs built from **platform-native widgets**: an `NSTextView` on macOS, an `EDIT`
control or RichEdit on Windows, a `GtkTextView` on Linux. The first target is macOS and the first example is a plain
text editor. This plan is separate from `docs/architecture/Graphics_API_Design.md`, whose `/std/scene` graph stays the path for
custom-drawn UI (games, canvases, the web host); native widgets never go through the scene
renderer.

## 1. Startup time comes first

Most macOS editors are slow to open because of what they load before the first window: a browser engine or a JVM,
plugin and extension hosts, indexers, document-restoration and iCloud lookups, or a compiler. The editor's first
requirement is to open as fast as a native app can. Every design choice below is checked against that, and launch time
is measured, not assumed.

**Budget.** On a warm launch, the PrimeStruct editor shows its window within 5 ms of a pure Objective-C++ editor with
the same UI (`tools/launch_bench/reference_editor.mm`, measured in "Against a reference editor and TextEdit" below), and shows the text of a 1 MB file within one more frame.

**Measured so far** (Linux, release build, 2026-10-08; wall time of a whole process run):

| Path | Small program (21 KB bytecode) | PNG decoder (12.7 MB bytecode) |
| --- | --- | --- |
| Empty C program | 3.5 ms | — |
| Precompiled bytecode on the runtime-only VM (406 KB executable) | 4.5 ms | 80 ms |
| Compile the source at launch, then run | 68 ms | 3.7 s |

**Bytecode size and load time at the baseline** (`./scripts/dev/benchmark.sh --build-dir build-release`, the `startup` rows;
2026-11-24, macOS arm64, release build; the bytecode is `primec --emit=ir`, lowered for the VM with schema v41, which
writes each source unit once; the time is the mean of 5 runs of `primevm file.psir`, which loads, validates and starts
the program, and the UI programs stop at their first host call because `primevm` binds no UI backend):

| Program | Bytecode | `primevm` load and start |
| --- | --- | --- |
| 3-line program (`benchmarks/startup/small.prime`) | 266 bytes | 14 ms |
| `examples/native_ui/hello_button.prime` (medium) | 203,265 bytes | 14 ms |
| `apps/text_editor/main.prime` (the large app) | 901,880 bytes | 18 ms |
| PNG reader (`benchmarks/startup/png.prime`) | 366,115 bytes | 15 ms |

The table of 2026-10-08 above lists 12.7 MB for the PNG decoder; the same program with the VM lowering target and the
source units written once is a few hundred kilobytes. The sizes are the limits of `benchmarks/benchmark_baseline.json`
(with the 5 percent size ratio, and room for the length of the checkout path in the small one).

**Measured on the Mac, 2026-10-22** (`measure_app_startup.sh`, retired since for `scripts/dev/measure_startup.sh`; 10 runs of the editor in the AppKit backend's
snapshot mode, so wall time to the first laid-out and drawn window including the snapshot itself, and the peak
resident set; not the 5 ms budget measurement, which is "Against a reference editor and TextEdit" below):

| PrimeScroll build | Bundle executable | Bytecode | No file: mean / peak RSS | Opening the 3-language showcase file: mean / peak RSS |
| --- | --- | --- | --- | --- |
| Bytecode bundle (runtime-only VM + `app.psir`) | 1.28 MB | 1.16 MB | 1526 ms / 123.5 MB | 1091 ms / 126.4 MB |
| Native bundle (`optexe` + AppKit backend) | 0.29 MB | none | 912 to 967 ms / 112 to 116 MB | 1057 ms / 122.4 MB |

**Where the memory goes.** A minimal Objective-C++ app (one window, one `NSTextView`, 20 run loop turns, no
PrimeStruct code) peaks at 90 MB resident; the native `hello_window` in snapshot mode peaks at 110 MB and PrimeScroll
at 112 MB. So about 90 MB is AppKit and TextKit themselves, snapshot mode adds about 20 MB for rendering the PNG, and
everything PrimeStruct adds on top of hello_window is about 2 MB (the editor's own widgets, the string heap and the
highlighter's runs). There is no PrimeStruct-owned memory to trim here; the 120 MB is the platform's text stack.

The native build is 5 times smaller on disk and uses about 10 MB less memory; the snapshot wall time is dominated by
AppKit's own window creation and layout, and the run-to-run noise (the first bytecode series includes cold caches) is
larger than the VM's own cost, so the reference-editor comparison below is the way to check the budget.

So the VM itself costs about 1 ms; compiling at launch is never acceptable; and bytecode size is the cost that
matters. The large program's size comes from lowering inlining almost every call, which TODO-5536 addresses.

**Where a launch goes** (2026-11-09, TODO-5603; raw data in `docs/roadmap/todo_log.md` under TODO-5603). The user reported
launches that often take 3 to 5 s. `scripts/dev/measure_startup.sh` loads a probe (`tools/startup_probe/startup_probe.c`)
into the app with `DYLD_INSERT_LIBRARIES` and times each phase from the process start: dyld done (`main`), `ps_ui_init`
returned (`app_init`), the program's first `ps_ui_wait_event` (`loop`), the first window display and the first drawn
text. The earlier figure of about 900 ms (`measure_app_startup.sh`, retired) was mostly the snapshot mode's own idle
wait of 12 slices of 50 ms before it writes the PNG; the probe leaves that out. Medians, snapshot mode, M3 Pro,
macOS 27.0.1, load average about 10:

| Program | main | app_init | loop | first text |
| --- | --- | --- | --- | --- |
| Reference Objective-C++ editor (one window and text view) | 13 | 92 | 150 | 192 ms |
| PrimeScroll, master 06268bdc7 (0.79 MB executable), no file | 26 | 113 | 167 | 217 ms |
| PrimeScroll, installed build of 2026-10-27 (3.6 MB), no file | 32 | 121 | 175 | 220 ms |
| PrimeScroll master, a 50 KB `.prime` file as argument | 28 | 117 | 241 | 279 ms |
| PrimeScroll master, a 3-file session with a markdown preview | 22 | 109 | 559 | 254 ms (window shown mid-restore) |

On a warm launch with no document PrimeScroll is within the run-to-run noise (about 30 ms) of a plain AppKit editor:
both load about 1270 images (AppKit's closure on macOS 27 includes WebKit whether or not a program uses it; the editor
adds 6), and the program's own work before its event loop (registering every handler, building 120 menu items) is
under 2 ms of the 50 ms between `app_init` and `loop`; the rest is `ps_ui_window_create` (35 ms) and the text view.
The handler dispatch of 2cead3370 made no measurable difference against its loop version (179 against 213 ms, noise).
The causes of the slow launches, by what they cost when they happen:

1. **The first launch after every install (macOS, triggered by the workflow).** The kernel holds the exec of code with
   a cdhash it has not seen until syspolicyd finishes a Gatekeeper assessment: a notarization-ticket lookup over the
   network (150 ms on a warm connection; its request timeout is 3 s) and an XProtect scan. Ad-hoc signed, every build
   is new code: +320 to 500 ms for the executable and +170 to 250 ms more for a new `libps_ui_appkit.dylib`, the same
   for a 50 KB plain C program; the first launch of the master bundle above started `main` at 428 ms against 26 ms.
   With a slow or cold network each lookup can approach its 3 s timeout. TODO-5755.
   Since TODO-5755 `scripts/packaging/bundle_macos_app.sh` ends with `scripts/packaging/warm_macos_app.sh`, which launches the bundle once
   in snapshot mode (nothing on screen) and starts its script runner, so the assessment is paid at bundling: the next
   direct launch then starts `main` at 17 to 22 ms against 28 to 38 ms for the launches after it (a bundle that was
   not warmed: 383 ms). The verdict belongs to the file, not to the code hash alone: a moved bundle keeps it (20 ms),
   one re-signed in place almost does (45 ms), but a copy (`ditto`, as the install does) is assessed again (357 ms).
   So an install that copies the bundle runs `scripts/packaging/warm_macos_app.sh` on the installed copy after its last
   `codesign` (a warmed installed copy started at 22 ms). Ad-hoc signing the same bytes gives the same code hash, so a
   dylib whose bytes did not change keeps its hash without a check in the script.
2. **Load from build and test gates (machine, not PrimeScroll).** At load averages of 85 to 126 with 2.8 GB swapped,
   the reference editor took 0.47 to 1.06 s to its first text instead of 0.19 s, and a launch that had to page AppKit
   back in (3916 major faults) took 1.17 s to its first window. TODO-5757. Since TODO-5757 `scripts/compile.sh` builds and tests under
   `nice -n 10`: PrimeScroll's first text during a gate went from a median of 1.85 to 1.5 times its quiet time, and
   the gate took no longer.
3. **Session restore before the first frame (PrimeScroll).** `restore_session` runs after `first.show()` but before
   `app.run`, and it also runs when Finder opens a file (a document arrives as an open-file event, not an argument).
   Each restored tab costs `ps_ui_window_add_tab` 80 to 130 ms (tab-group layout), the markdown and script toolbars
   about 30 to 60 ms per `ps_ui_window_set_toolbar`, and a markdown preview 95 to 250 ms (WebKit); with three files
   the event loop starts 390 to 450 ms later, and the requested file then opens in a new tab (+100 ms). Opening one
   `.prime` file at launch spends 61 ms building the script toolbar. TODO-5753 and TODO-5754.
   Since TODO-5753 the restore runs after the first frame (`onFirstFrame`), and a file Finder opens at launch goes
   into the first window with the session's tabs behind it. Same session, 7 snapshot runs each, load about 10:
   before, loop 621 and first text 273 ms (window shown mid-restore); after, loop 158, first text 211, the first
   frame event 239 and the restore done at 613 ms (the 455 ms of `add_tab`, `set_toolbar` and `set_preview_mode` now
   follow the frame); no session, after: loop 146, first text 187 ms.
   Since TODO-5754 the restored tabs open behind the selected one (`ps_ui_window_add_background_tab`): AppKit inserts
   them into the tab group (about 3 ms a tab, the first about 18 ms with the tab bar, against 20 to 30 ms and 65 to
   80 ms for `addTabbedWindow:ordered:`), does not lay them out, and builds a tab's toolbar and preview page only when
   it is first shown. The same session (interleaved, 3 rounds of 7 runs, load 40 to 77): before, loop 494 and first
   text 231 ms; after, loop 174, first text 212, the restore done at 297 ms, with 21 to 36 ms in all for the two
   background tabs and 5 ms for the preview (was 76 to 83). The first `NSToolbar` of a process costs 40 to 70 ms
   whatever it holds (measured empty, without images, in each toolbar style, and as a titlebar accessory view
   instead), so a `.prime` or markdown file opened at launch still spends about 50 ms in `set_toolbar` before the
   first frame (TODO-5821).
4. **AppKit's own launch in a real (regular) launch.** The unified log of the user's launches shows 275 to 440 ms
   between Launch Services check-in and `finishLaunching` returning, against 90 to 110 ms for all of `ps_ui_init` in
   snapshot mode: AppIntents registration that linkd rejects four times for an ad-hoc bundle, Writing Tools and
   Generative Models availability, a Spotlight donation for the recent document, and the AutoFill helper process
   (`SafariPlatformSupport.Helper`) that starts about 0.5 s in. TODO-5756.
   Since TODO-5756 `ps_ui_init` registers defaults that turn off window restoration (`ApplePersistenceIgnoreState`,
   `NSQuitAlwaysKeepsWindows`), the AutoFill heuristics and AutoFill menu items (`NSAutoFillHeuristicsEnabled`,
   `NSEnableTextInputContextBasedAutoFill`, `NSAutoFillSystemInsertMenuEnabled`) and the Writing Tools items AppKit
   adds to menus (`NSMenuDoesNotAutomaticallyInsertWritingToolsItems`); being registered defaults, a person's own
   setting still wins. Text views have no completion while typing, no inline predictions and no Writing Tools; spelling,
   undo, find and the program's menus are unchanged. The system's recent-document entry (`noteNewRecentDocumentURL`,
   the document controller and a Spotlight donation) of a document opened at launch waits for the first frame. In
   snapshot mode (no recent documents, no restoration) launches are unchanged within noise (first text 220 against
   210 ms, 3 interleaved rounds of 9); the effect is on a real launch, which a person measures (TODO-5603).
5. **Process start.** Launch Services to exec is about 20 ms, then amfid checks the ad-hoc executable and dylib on every
   launch, and dyld takes 20 to 35 ms; the executable's size (0.8 MB now, 3.6 MB installed) makes no measurable
   difference warm. Not PrimeScroll-specific.

The seven user launches still in the unified log (2026-11-07 to 11-09) checked in with Launch Services 61 to 207 ms
after the launch request, and the two with a full trace showed the window active about 0.5 and 0.9 s after it (load
near 100 at the time). The launch at login, by "reopen windows when logging back in", took 5.6 s to check in: the
login window starts the app stopped at a background role. None of the logged launches was a first launch after an
install, which is when cause 1 applies; the steps for measuring the real Launch Services path are in TODO-5603.

**Rules for the app path:**
- Ship precompiled bytecode only. The runner links `primec_embed_runtime_lib` (no compiler) into one executable, with
  the bytecode embedded in it or next to it; compiling at launch exists only for development.
- Keep the bytecode small and cheap to load (TODO-5536): size-oriented lowering for apps, and load and validate
  functions lazily instead of decoding the whole module up front.
- Link only Foundation and AppKit; no Swift runtime, no Metal or QuartzCore unless a feature needs them, no extra
  dylibs (the system frameworks come from the dyld shared cache).
- Show the window before doing anything else, then load the file. Put the text in the text storage in one batch;
  very large files show their first screen first.
- Use a plain `NSWindow`, not the `NSDocument` architecture (autosave, versions, file coordination and iCloud work at
  open time), and turn off window state restoration.
- Use TextKit 2 (`NSTextLayoutManager`), which lays out only the visible part of the text.
- Start services that spin up helper processes (continuous spell and grammar checking, text completion, data detectors)
  after the first frame, or leave them off by default.
- No child processes, no network or iCloud lookups and no open panel during launch.

**How it is measured.** `scripts/dev/measure_startup.sh` times the phases of a launch with its probe (snapshot mode, or a
person's Launch Services launch with `--open`), the ps_ui calls before the event loop and after it until the program
settles, the peak resident set, and the distinct images dyld loads (about 1164 for PrimeScroll on macOS 27.0.1; the
earlier count of about 1270 included dyld's lines for deferred initializers). CTest
`PrimeStruct_native_ui_startup_guard` (TODO-5603) builds hello_window and PrimeScroll natively and fails when either
loads more than 4 images that a plain AppKit program (`tools/startup_probe/reference_app.m`) does not: today
`libps_ui_appkit.dylib` and the menu bar's MenuBarClientCore and sometimes CampoUIServices; one more framework link
adds about 3 (AVKit adds AVKit, AVKitCore and PIP). It counts images, not milliseconds, which move by 30 ms or more
between runs and with the machine's load.

**Against a reference editor and TextEdit** (2026-11-19, TODO-5535). The harness has three more parts:
- `tools/launch_bench/reference_editor.mm`, an editor written directly in Objective-C++ (`scripts/dev/measure_startup.sh
  tools/launch_bench/reference_editor.mm` builds it with `clang++` into a bundle and measures it). It has the window
  (plain `NSWindow`, tabbing mode and identifier of PrimeScroll's windows), the menu bar of the editor (application,
  File, Edit, Format, View, Run, Window and Help menus, over 100 items counting submenus), a text view set up as
  `ps_ui_text_view_create` does, the toolbar of a script or markdown tab for a `.prime` or `.md` file, the launch
  defaults of `ps_ui_init` (no restoration, AutoFill, completion or Writing Tools), the window shown before the file
  is loaded in one batch, and an open-file event handler. It writes its own phase marks in the probe's format
  (`--marks self`), so one table holds both. CTest `PrimeStruct_launch_bench_reference_editor` builds it and runs it
  twice in snapshot mode (nothing on screen) and checks that its marks arrive; it checks no time.
- `--poll NAME` (with `--open`): `tools/launch_bench/window_poll.c` polls the window list every millisecond for the
  first on-screen window of the process named NAME, which times a program that has no probe. With `--marks none`
  the program is ended once its window is listed (TextEdit has no way to quit by itself), and `--app-args` passes
  arguments to it (`-ApplePersistenceIgnoreState YES`, so TextEdit does not bring documents back). The `listed` row
  is that time; for programs with marks it is about 20 ms after `text`, so `listed` figures compare with each
  other, not with `text`.
- `--cold`: every measured launch runs a fresh `ditto` copy of the bundle at a new path (removed and unregistered from
  Launch Services afterwards), so it pays what new code pays (Gatekeeper's assessment, the code-signature check, a cold
  file cache for the copy). A launch after `purge` needs root, and a reboot needs a person; the fresh copy is the
  nearest thing an agent can do.

Medians of round medians, M3 Pro, macOS 27.0.1, rounds interleaved (PrimeScroll, reference, TextEdit in turn). The load
average comes from other jobs on the machine (the user's and the other worker's builds), not from the measurement, and
was not below 5 at any time:

| Launch | main | app_init | loop | window | first text | listed |
| --- | --- | --- | --- | --- | --- | --- |
| snapshot, no file (4 rounds of 10, load 5.4 to 6.6): PrimeScroll | 26 | 103 | 144 | 180 | 189 | - |
| snapshot, no file: reference editor | 24 | 100 | 140 | 177 | 184 | - |
| `--open`, no file (3 rounds of 10, load 6 to 22): PrimeScroll | 76 | 214 | 261 | 294 | 305 | 323 |
| `--open`, no file: reference editor | 68 | 206 | 249 | 286 | 297 | 317 |
| `--open`, no file: TextEdit (no marks) | - | - | - | - | - | 2166 (1877 to 2792) |
| `--open`, `small.txt` (1 round of 10, load 6 to 13): PrimeScroll | 103 | 241 | 286 | 320 | 330 | 349 |
| `--open`, `small.txt`: reference editor | 115 | 288 | 334 | 377 | 388 | 412 |
| `--open`, `small.txt`: TextEdit | - | - | - | - | - | 375 |
| cold copy, snapshot (6 runs, load 6): PrimeScroll | 312 | 401 | 437 | 469 | 475 | - |
| cold copy, snapshot: reference editor | 74 | 160 | 195 | 228 | 236 | - |
| cold copy, `--open` (6 runs, load 6): PrimeScroll | 383 | 478 | 520 | 550 | 558 | 576 |
| cold copy, `--open`: reference editor | 153 | 257 | 290 | 326 | 337 | 355 |

Peak resident set: PrimeScroll 113 MB in snapshot mode (which renders the PNG: about 20 MB) and 89.6 MB on a real
launch, the reference editor 91 and 89 MB.

What it shows:
- **The budget holds.** PrimeScroll's snapshot `text` median is 5 ms above the reference's (189 against 184 ms; round
  medians 168 to 196 against 174 to 189), inside the 30 ms the acceptance allows and the run-to-run spread of one round
  (about 20 ms); on a real launch the gap is 8 ms (305 against 297) and the window is listed 6 ms later. The earlier
  prototype (one window and text view, no menus: 192 against PrimeScroll's 217 ms) left 25 ms; with the editor's menus
  and window setup the reference costs what PrimeScroll costs, so the 5 ms budget is met within what these runs can
  resolve (the rounds' own spread is larger than 5 ms), and no gap gets a TODO. The phases agree one by one: `app_init` 103 against 100, `loop` 144 against 140.
- **A launch through Launch Services costs about 110 ms more than a snapshot launch for both programs**
  (`app_init` 214 and 206 against 103 and 100): `open` itself, Launch Services and the regular activation policy (not
  taken apart here). It is the platform's share, equal for the reference.
- **TextEdit shows its first window in 2.2 s without a file** (1.9 to 2.8 s, load up to 41) and in 375 ms with a file;
  the editor shows its window in 0.32 s (0.35 s with a file). What TextEdit shows in that time without a file was not
  recorded (it is probably the open panel, which the editor's no-file launch does not need).
- **With a file the reference is slower than PrimeScroll** (388 against 330 ms, one round each): `small.txt` has no
  toolbar in either program, so the difference is the handling of the open-file event (the reference sets its title
  and loads the text when the event arrives, inside its event loop). It was not taken apart; the reference is not
  tuned for file launches, so this is not a budget input.
- **A copy of a bundle that was never launched costs PrimeScroll 290 ms more at `main` and the reference 50 ms** (312
  against 24 to 26 ms in snapshot mode): the executable, the AppKit backend dylib and the script runner are new code
  to Gatekeeper, the reference is one 50 KB file. This is cause 1 above (TODO-5755); `scripts/packaging/warm_macos_app.sh`
  pays it at install. The first launch of a freshly copied and warmed bundle is checked below.

**The real-launch baseline of TODO-5603** (2026-11-19, a fresh `ditto` copy of the master bundle at a new path in the
session's scratch directory, signed and warmed as the install recipe does; `scripts/dev/measure_startup.sh --open`; the
installed `~/Applications/PrimeScroll.app` was not touched):
1. Launch Services baseline, 10 runs each: no file, three rounds, `main` 76, `app_init` 214, `loop` 261, `window` 294,
   first text 305 ms (listed 323), load 6 to 22; with a small `.txt` file as argument, `main` 103, first text 330 ms
   (listed 349), load 6 to 13.
2. First launch after install and warm-up: three fresh copies, each launched twice (`--runs 1`, so the discarded
   warm-up launch is the first launch after the install and warm-up): `main` at 72, 56 and 57 ms for the first launch
   against 49, 52 and 50 ms for the second, so the first is 23, 4 and 7 ms above the second, inside the 50 ms the
   TODO expects. (A first attempt measured 834 ms: the probe library had been rebuilt just before, and the new
   library is itself new code; a run that follows a rebuild of the probe is not a first launch of the bundle.)
3. The sampled real launch: see the status of TODO-5603 in docs/roadmap/todo.md; at a load of 9.4 (the condition is under
   4) `app_init` was 164 ms, `ps_ui_init` 101 ms, `window_create` 17 ms and the window show 9 ms, and the unified log
   showed no entry for the app.

## 2. Principles

- **Native first.** Each widget is the platform's own control, so it brings the platform's editing, selection,
  clipboard, undo, input methods, accessibility, spell checking and look. PrimeStruct code never draws a native
  widget.
- **Best effort per platform.** The API describes what an app wants (a menu bar, a text view, a save prompt). Each
  platform does as much of it as it can; where a platform has no equivalent, the call is a documented no-op or the
  nearest native form (for example, an iOS app has no menu bar, so its menus become a toolbar or are omitted). The
  coverage matrix in section 9 is the contract.
- **The program owns the loop.** `main` creates the app, then loops on `waitEvent()` until it decides to quit. State
  lives in ordinary locals, and events arrive as a sum type handled with `pick`; no callbacks are needed.
- **One C ABI, many hosts.** Every platform implements the same small C interface (section 4). Programs reach it
  through `[host]` functions; the runner binds them. The same program runs against the macOS backend, a headless test
  backend, and later Windows and Linux backends.
- **VM first.** Host calls run only on the VM today (`docs/spec/host-and-core-library.md`), so the first runner embeds
  the VM (`docs/guides/Embedding.md`). Compiled backends calling the ABI directly come later (section 10).
- **Testable without a screen.** A headless backend implements the whole ABI in memory: it replays a scripted list of
  user actions and records every widget call, so the editor's behavior is golden-tested on Linux CI. Only the thin
  platform backends need manual checks on their OS.

## 3. Architecture

```
  app.prime ──[host] calls──▶ runner (embeds primec VM, binds ps_ui_* by name)
                                   │
                                   ▼
                        ps_ui C ABI (runtime/ui/include/primec/ui/NativeUi.h)
                 ┌─────────────────┼──────────────────┬───────────────┐
                 ▼                 ▼                  ▼               ▼
         macOS: AppKit       headless (tests)    Windows: Win32   Linux: GTK 4
        (Objective-C++)     (C++, scripted)       (later)          (later)
```

- `runtime/ui/include/primec/ui/NativeUi.h`: the C ABI, plain C types only (`uint64_t` handles, `int32_t`, UTF-8 `const char *`).
- `runtime/ui/src/headless/`: the headless backend, built everywhere.
- `runtime/ui/src/appkit/`: the macOS backend, built only when `APPLE`.
- `runtime/ui/src/NativeUiBindings.cpp`: registers every ABI function with a `primec::embed::ScriptEngine` under its `[host]`
  name, so any runner binds the whole surface in one call.
- `tools/primestruct_app/`: the runner. In development it compiles `app.prime` at launch with `primec_embed_lib`;
  a packaged app ships precompiled bytecode (`saveBytecode`) and links only `primec_embed_runtime_lib`.
- `stdlib/std/ui/native/`: the PrimeStruct surface: `[host]` declarations plus `App`, `Window`, `TextView`, `Menu`
  and the `AppEvent` sum.

## 4. The C ABI (version 0)

Handles are opaque non-zero `uint64_t`; `0` means none or failure. Text in and out is UTF-8; programs pass `string`
or `String` and receive `String` ([Strings, Text and Slices](../spec/strings-and-views.md)). Every function
is callable only on the thread that called `ps_ui_init`, the main thread on macOS. Once the app runs, a call from another
thread (or `ps_ui_init` again from one) faults with `ui call off the main thread: <function>` and exit code 3, in the
AppKit and the headless backend (the headless one reports to a hook a test installs with `headless::setFaultHook`
instead, when there is one); a call before `ps_ui_init` still just fails. The VM binds every UI function main-thread-only,
so under `--vm-threads` a spawned task faults at the call with `<function> called off the main thread`.

| Group | Functions |
| --- | --- |
| App | `ps_ui_init(appName)`, `ps_ui_quit()`, `ps_ui_platform() -> i32` (macOS, Windows, Linux, iOS, headless) |
| Events | `ps_ui_wait_event() -> i32 kind`, `ps_ui_event_window() -> u64`, `ps_ui_event_widget() -> u64`, `ps_ui_event_command() -> i32` |
| Window | `ps_ui_window_create(title, width, height) -> u64`, `_set_title`, `_set_content(window, widget)`, `_set_edited(window, bool)`, `_set_autosave_name(window, name)` (the window's frame is remembered between runs under that name and restored at once; `NSWindow` frame autosave), `_show`, `_close` |
| Text view | `ps_ui_text_view_create() -> u64`, `_get_text -> String`, `_set_text`, `_set_monospace(bool)`, `_set_wrapping(bool)` (wrap long lines at the view's width, the default, or scroll horizontally), `_set_line_numbers(bool)` (a bar of line numbers to the left of the text, one per paragraph, wrapped lines carry none; presentation only), `_is_modified -> bool`, `_clear_modified` |
| Menus | `ps_ui_menu_create(title) -> u64`, `_add_item(menu, title, shortcut, commandId)`, `_add_separator`, `_add_standard(menu, standardId)`, `_set_checked(menu, commandId, bool)` (a check mark on the items with that command id), `_add_submenu(menu, title, submenu)` (an item that opens another menu), `_clear(menu)` (remove every item, to rebuild a dynamic submenu), `_add_recent_files(menu, firstCommandId, maxItems) -> i32` (one item per recent file, titled with its file name and the folder name when two share a name), `ps_ui_menu_bar_add(menu)`, `ps_ui_menu_bar_add_role(menu, role)` (application menu replaces the platform default, Window lists the windows, Help). Standard items 1-16 (Undo ... Help, including Hide, Hide Others, Minimize, Zoom, Bring All to Front, Enter Full Screen) take their titles and shortcuts from `runtime/ui/include/primec/ui/NativeUiStandardItems.h`, shared with the headless backend so `headless::menuBarOutline()` shows what the platform menus hold |
| Tabs and documents | `ps_ui_window_add_tab(host, tab)` (native tab group, the tab selected; AppKit inserts it into the host's `NSWindowTabGroup` right after the host), `ps_ui_window_add_background_tab(host, tab)` (the same place, neither shown nor selected: a backend lays it out and builds its toolbar and preview page when it is first selected; for a restored session), `ps_ui_active_window()`, `ps_ui_window_tab_count/tab_at(window, index)` (tab-bar order) and `ps_ui_window_select(window)` (what Command-1 to Command-9 use), `ps_ui_window_content(window)`, `ps_ui_window_count()`, `ps_ui_window_at(index)`, and a per-window document path (`ps_ui_window_set_path/path/has_path`, stored by the backend so programs keep per-document state without handling strings). Standard items 17-21: Show Tab Bar, Merge All Windows, Move Tab to New Window, Show Next/Previous Tab. Menu commands carry no window: programs act on the active window |
| Styled text | `ps_ui_text_view_clear_styles(view) -> bool`, `ps_ui_text_view_add_style(view, startByte, endByte, rgb, flags) -> bool` (UTF-8 byte ranges on code point boundaries, `rgb` is 0xRRGGBB, flags `PS_UI_STYLE_BOLD`/`PS_UI_STYLE_ITALIC`; later runs win; presentation only: no modified flag, no text-changed event, no undo entry; replacing the text drops the runs, typing keeps them so programs restyle on text-changed). AppKit applies them as text storage attributes with undo registration off), `ps_ui_text_view_highlight(view, path) -> bool` (restyles the text with the syntax highlighting of the file name's extension: PrimeStruct, C/C++/Objective-C, Python, JSON, Markdown, JavaScript/TypeScript, Rust, Go, Java, Kotlin, Swift, shell, SQL, CMake, with keyword, type, string, comment, number, function-name, annotation and variable colours; the lexers are C++ in `runtime/ui/src/SyntaxHighlight.cpp` because programs cannot scan strings yet) |
| Text files | `ps_ui_text_view_load_file(view, path) -> bool`, `ps_ui_text_view_save_file(view, path) -> bool`, `ps_ui_last_error() -> String` (the backend reads and writes UTF-8 files itself, so no program-side text is built and a large file never passes through the program) |
| Recent files | `ps_ui_recent_add(path)`, `ps_ui_recent_path(index) -> String` (most recent first), `ps_ui_recent_clear()` (the app's own defaults list `ps.recent.files` on macOS, kept between runs and across app updates; `PRIMESTRUCT_UI_RECENT=/a:/b` and every snapshot run use an in-memory list instead; the headless backend keeps the list in memory, preset with `headless::pushRecentFile`, at most 10 entries) |
| Preferences | `ps_ui_pref_get_bool(key, fallback) -> bool`, `ps_ui_pref_set_bool(key, value) -> bool` (and `_get_int/_set_int`, plus lists of texts: `ps_ui_pref_list_clear/add/count/get(key, ...)`; booleans the app keeps between runs: `NSUserDefaults` on macOS under `ps.pref.<key>`; `PRIMESTRUCT_UI_PREFS=key=1,other=0` and every snapshot run answer from the environment instead and never touch the user's defaults; the headless backend keeps them in memory, preset with `headless::setBoolPref`) |
| Controls and forms | `ps_ui_label_create(text)`, `_set_text`; `ps_ui_checkbox_create(title, checked)`, `_set_checked`, `_checked`; `ps_ui_popup_create()`, `_add_item(popup, title)`, `_select(popup, index)`, `_selected(popup) -> i32` (the first item added is chosen); `ps_ui_form_create()`, `_add_heading(form, title)`, `_add_row(form, label, control)` (the labels line up in one column, the controls in the next), `_add_control(form, control)` (a control alone in the controls' column, such as a check box); `ps_ui_tabs_create()`, `_add(tabs, title, content)`, `_select(tabs, index)` (the first page added is shown). A control is held by one form or tabs, or is a window's content (`ps_ui_window_set_content` takes any of them). The user's click on a check box or choice in a pop-up is `PS_UI_EVENT_CONTROL_CHANGED` with the control as the event's widget and its window; the program's own changes make no event. `ps_ui_window_set_style(window, PS_UI_WINDOW_SETTINGS)` makes a window that is never a tab and fits its content. `ps_ui_text_view_set_font_size(view, points)` (6 to 96). The headless backend keeps all of it in memory, answers scripted user actions (`headless::pushToggleCheckBox`, `pushSelectPopupItem`; `check:H` and `popup:H:I` in a scenario) and shows a control tree as text (`headless::controlOutline(root)`); the AppKit backend answers the controls with TODO-5593 |
| Markdown preview | `ps_ui_window_set_preview(window, bool)` (the window shows its text view and, beside it, the markdown of that text rendered as a page; the backend builds the preview only when it is turned on; false for a bad window or one with no text view; on while on is a no-op), `ps_ui_window_has_preview(window) -> bool`, `ps_ui_window_refresh_preview(window) -> bool` (render again from the current text; false without a preview; a backend may coalesce refreshes), `ps_ui_menu_follow_preview(menu, commandId) -> bool` (the items' check mark shows whether the active window has a preview, so it stays right when the user clicks another tab). The headless backend records the page (`headless::previewPage(window)`) and how often it was built (`WindowState::previewRenders`) |
| Toolbar and markdown edits | `ps_ui_toolbar_create/add_button/add_segments/add_menu/add_separator` (every item is a command: a click is `PS_UI_EVENT_COMMAND`; segments are `Editor|Split|Preview` with consecutive command ids), `ps_ui_window_set_toolbar(window, toolbar)` (0 hides), `ps_ui_window_toolbar_select(window, commandId)`, `ps_ui_window_set_preview_mode/preview_mode` (`PS_UI_PREVIEW_TEXT/SPLIT/ONLY`; `set_preview` is TEXT or SPLIT), `ps_ui_text_view_markdown_edit(view, PS_UI_MARKDOWN_*, a, b)` (one change through `primec::ui::markdownEdit`, modified, `PS_UI_EVENT_TEXT_CHANGED`) and `ps_ui_text_view_set_markdown_editing` (Tab moves between table cells). The headless backend keeps `headless::toolbarOutline(window)`, the selection (`headless::pushSelectText`, `selection`, `select:H:S:E` in scenarios) and applies the edits; AppKit builds an `NSToolbar` per window (SF Symbols, an `NSToolbarItemGroup` for the segments, `NSMenuToolbarItem` for the menus), hides the text scroll view in the preview-only mode, applies an edit through `shouldChangeText`/`didChangeText` (one undo) and tells the program about undo and redo with a text-changed event |
| Pointer and keys (feature 1) | `ps_ui_supports(PS_UI_FEATURE_INPUT_EVENTS) -> bool`; `ps_ui_widget_watch(widget, mask) -> bool` asks for the `PS_UI_WATCH_*` events of a control or text view (1 hover, 2 press, 4 release, 8 key down, 16 key up: the bits of a `/std/web` control's events; the mask replaces the earlier one, 0 stops them); the kinds `pointer_enter` (7), `pointer_leave` (8), `mouse_down` (9), `mouse_up` (10), `key_down` (11), `key_up` (12) arrive for watched widgets only, with the widget and its window; `ps_ui_event_button() -> i32` (-1 none, 0 primary, 1 secondary, 2 middle), `_x`, `_y` (points from the widget's top left corner; a text view's visible part), `_modifiers` (1 shift, 2 control, 4 alt, 8 meta), `_click_count` (2 for the second press of a double click), `_key` (a code point, or a named key below 0 as `/std/ui/events` `Key`; function keys are not reported), `_repeat -> bool`. A release goes to the widget the press went to. A text view keeps the keys it uses (typing, editing and moving keys, its shortcuts) and reports only the others (Escape, Command combinations it has no binding for), and a key up only after it reported the key down. The headless backend replays `headless::pushPointerEnter/Leave`, `pushMouseDown/Up`, `pushKeyDown/Up` (`enter:H:X:Y:M`, `down:H:B:X:Y:M:C`, `keydown:H:K:M:R` ... in scenarios, `--enter`, `--down`, `--keydown` ... in `native_ui_headless_runner`), delivers an action only when its event is watched, and models a text view's keys: a character, Enter or Tab without Control and Command is typed, Escape and Command keys are reported, the rest kept |
| First frame (feature 2) | `ps_ui_supports(PS_UI_FEATURE_FIRST_FRAME) -> bool`; `ps_ui_watch_first_frame() -> bool` asks for `first_frame` (13): it arrives once, after the first window the program showed has been drawn (at the next wait when that has happened), with that window as `ps_ui_event_window()`; events that came before the drawing (a file the system asks the app to open at launch) are delivered first. False when it came already or the backend lacks the feature. AppKit observes the main run loop, after Core Animation's commit, as it goes to sleep or leaves (the first display is often on the way out of the first pump) and delivers once the window's views no longer need display, or after 0.5 s from a timer (a window that is not drawn soon, as in a launch into the background). The headless backend delivers it at the first wait after the first `ps_ui_window_show`, ahead of the scripted actions, or where the scenario places it (`headless::pushFirstFrame`, `frame`) |
| Folders (feature 3) | `ps_ui_supports(PS_UI_FEATURE_FOLDER_WATCH) -> bool`; `ps_ui_open_folder_panel(title) -> String` (a panel that chooses a folder; empty means cancelled, `ps_ui_panel_chosen()` tells which); `ps_ui_folder_watch(path) -> u64` starts watching a folder and everything under it (0 for an empty path, a path that is not a folder, or a backend without the feature) and `ps_ui_folder_unwatch(watch) -> bool` stops it; a created, changed or deleted file or folder under it arrives as `folder_changed` (14) with the watch as `ps_ui_event_widget()`, the item's path as `ps_ui_event_text()` (it starts with the path as it was given) and `ps_ui_event_folder_change() -> i32` (1 created, 2 changed, 3 deleted; 0 for the other kinds). Nothing is watched, and no folder API is called, until a program asks: PrimeScroll's launch path never does. A burst of writes to one item may arrive as one event; `created` means the item appeared (new, moved in, put in place by a rename) as far as the watch has seen, so a program that holds a file open treats `created` like `changed` for it; a folder whose contents changed is reported through its items, and a change of only permissions or extended attributes is not reported. AppKit uses one FSEvents stream per watch (CoreServices, already loaded by AppKit; `NativeUiAppKitFolderWatch.mm`) on the main queue, started by the first `ps_ui_folder_watch`, and the panel is `NSOpenPanel` with `canChooseDirectories` (a snapshot run shows no panel: `PRIMESTRUCT_UI_OPEN_FOLDER_PANEL=path` answers it, otherwise it is cancelled). The headless backend watches no disk: a folder is any non-empty path, `headless::pushOpenFolderPanelAnswer(path)` (`openfolder:PATH`, `--open-folder-answer`) answers the panel and `headless::pushFolderChange(watch, kind, path)` (`fchange:H:K:PATH`, `--fchange`) is a scripted change, delivered only when the watch is live at replay time |
| Processes (feature 5) | `ps_ui_supports(PS_UI_FEATURE_PROCESS) -> bool`; `ps_ui_process_start(program, arguments, workingFolder, timeoutMs) -> u64` starts a child process and returns at once (0 for an empty program, a program that is not found or cannot be started, a working folder that does not exist, a negative timeout, or a backend without the feature); `program` is a path, or a bare name looked up beside the running program or library (a bundle's `Contents/MacOS`) and then in the development build directory, never in `PATH`; `arguments` is one argument per line; `timeoutMs` ends a child still running after that long (0: no limit); the child's environment is the program's plus `PRIMESTRUCT_STDLIB` when the bundle holds a `Resources/stdlib`. Its standard output and error arrive as `process_output` (16: `ps_ui_event_widget()` the process, `ps_ui_event_text()` a piece of the stream, `ps_ui_event_process_stream()` 1 or 2) and its end as `process_exit` (17: `ps_ui_event_process_status()` the exit code or minus the signal, `ps_ui_event_process_timed_out()`), always after its last output; the handle is invalid after that. `ps_ui_process_write(process, text) -> bool` queues input and returns at once, `ps_ui_process_close_input(process) -> bool` closes it after what was written, `ps_ui_process_stop(process) -> bool` ends the child (a termination request, a kill after one second) and drops its queued events, so no exit event follows. The event loop never blocks on a child: one I/O thread per process (`primec::ui::ProcessHost`, `runtime/ui/include/primec/ui/ProcessHost.h`, in `primec_ui_highlight_lib`) reads its output and writes its input, only that thread signals and reaps the child, and a child that hangs, dies or prints without end costs a thread and at most 4 MB of waiting output (a process whose output the program does not take is not read, so its pipe fills and it waits; `acknowledge` lowers the count as the program takes events). A child that dies or hangs never takes the editor with it: a timeout ends it, a stop kills it, and quitting the app kills the rest. One long-lived child with input written later is what `primevm --debug-dap` needs (TODO-6340); a run-once child whose output is read at its end is what the outline rebuild needs (`BackgroundRun` in `stdlib/std/ui/native/background.prime`). Output is text: a NUL byte ends a piece, and a piece may end inside a UTF-8 character, so a program joins the pieces first. Nothing exists before the first start, so a launch that starts no process pays nothing (the editor starts the compiler only for an opened project; the no-folder call log has no process call, and the startup guard's image count is unchanged, docs/roadmap/todo_log.md TODO-6382). AppKit: the main thread gets each event through `dispatch_async` on the main queue and a wake of the event loop, and no framework is linked for it (`posix_spawn`, `poll`, `<thread>`). The headless backend starts no process: a start with a program gets a handle and takes the next scripted answer, `headless::pushProcessAnswer` (`procanswer:A:S:F:OUT:ERR`: output, errors, exit status, timed out, never ends, and how many queued actions come before its first event), whose events are placed among the actions and skipped when the process was stopped by then; `headless::processInput(process)`, `processInputClosed` and `runningProcesses()` show what the program did |
| Folder trees (feature 4) | `ps_ui_supports(PS_UI_FEATURE_FOLDER_TREE) -> bool`; `ps_ui_tree_create() -> u64`; `ps_ui_tree_set_root(tree, path) -> bool` shows a folder as the root of the tree, open ("" removes it; false for a path that is not a folder that can be read, the tree then as it was); `ps_ui_tree_set_expanded(tree, path, expanded) -> bool`; `ps_ui_tree_item_changed(tree, path) -> bool` says something at `path` was created, changed or deleted (the folder that holds it is listed again when it was ever opened); `ps_ui_window_set_sidebar(window, tree) -> bool` shows the tree in a sidebar at the left of the window, beside what the window holds (0 takes it away; one tree may be in any number of windows, which share what is open); the user choosing a file arrives as `tree_file` (15) with the tree as `ps_ui_event_widget()` and the file's path as `ps_ui_event_text()` (choosing a folder opens or closes it, no event); `ps_ui_path_is_folder(path) -> bool`; `ps_ui_path_is_file(path) -> bool`; `ps_ui_project_entry(folder) -> text` is the source a project folder is compiled from, relative to it (`main.prime`, else the first `.prime` string `make.prime` names, else the first `.prime` file at the top; "" for none; `primec/ui/ProjectEntry.h`); `ps_ui_window_set_development_area(window, shown) -> bool` shows or hides an empty area between the sidebar and the body (false for a window with no sidebar; taking the sidebar away takes the area away). The backend lists a folder when the user opens it and never before (folders first, then by name ignoring case; `.DS_Store` is not shown; a link counts as what it points to), through the shared `primec::ui::FolderTree` (`runtime/ui/include/primec/ui/FolderTree.h`, in `primec_ui_highlight_lib`), so the rows are the same on every backend. The backend lists, not the program with `/std/dir`: the arm64 native backend answers no `__pstext_dir_list`, so a program that lists directories could not be compiled with `--emit=native`, and the editor would hold a string per row. Related: `ps_ui_text_view_changed_on_disk(view, path) -> bool` is true when the file's size or modification time differ from what the view saw when it last read it (`ps_ui_text_view_load_file`) or wrote it (`ps_ui_text_view_save_file`; a stat at each, no copy of the text). AppKit: `NativeUiAppKitTree.mm`, one `NSOutlineView` per window (view based, `NSTableCellView` with an icon and a text field) over a `PSTreeController` per tree, icons from `NSWorkspace iconForFile:` for the rows the outline view makes a view for (so the rows on screen), and the window's content view becomes an `NSSplitView` of the sidebar and a holder for the window's body (the text view, the preview split, the output pane are put in the holder by `setWindowBody`); nothing of it exists before the first `ps_ui_tree_create`. The headless backend reads the real disk; its scripted user is `headless::pushTreeFile` (`treefile:H:PATH`, delivered when the tree shows that file), `pushTreeExpand` (`treeopen:H:PATH`, `treeclose:H:PATH`) and the disk changing while a scenario runs, `pushDiskWrite`, `pushDiskRemove`, `pushDiskMakeFolder` (`diskwrite:PATH:TEXT`, `diskremove:PATH`, `diskfolder:PATH`), and `headless::treeRows(tree)` reads the rows |
| Displays (feature 6) | `ps_ui_supports(PS_UI_FEATURE_DISPLAY) -> bool`; `ps_ui_display_create(window) -> u64` (the display in the window's development area: made on the first call, the same handle after it, gone when the area is taken away or the window closes; 0 for a window with no area); `ps_ui_display_area_width(display) -> i32` (the width of the area the display fills in layout units, 0 for a bad display; reading it re-arms the resize event, and the scroll area's width is what the user sees without scrolling sideways); `ps_ui_display_clear(display) -> bool`; `ps_ui_display_set_size(display, width, height) -> bool` (what the scroll area scrolls); `ps_ui_display_add_box(display, parent, x, y, width, height, color, id) -> u64`, `ps_ui_display_add_label(..., color, text) -> u64` and `ps_ui_display_add_badge(..., color, text) -> u64` add a rectangle that may hold nodes (clickable when `id` is not empty), one clipped line of text and a short text on a plate; `ps_ui_display_set_tooltip(display, node, text) -> bool` sets the hover text of a node ("" removes it; false for a node the display does not hold; AppKit sets `NSView.toolTip` of the node's view, the headless backend appends ` tooltip="..."` to the line of `displayNodes`; the editor passes the `tooltip` of each node of a structure-lens description); `parent` 0 is the display, positions are absolute in layout units, a `color` is a theme token (never a color value), nodes come in drawing order; a click on a box with an id arrives as `display_click` (18) with the display as `ps_ui_event_widget()` and the id as `ps_ui_event_text()`; a change of the area's width arrives as `display_resize` (19) with the display as `ps_ui_event_widget()`, once per read of the width (a drag of the sidebar divider is one event, not one per step; the program describes again for `ps_ui_display_area_width`); `ps_ui_text_view_goto_line(view, line) -> bool` selects a line (from 1) and scrolls it into view; `ps_ui_text_view_first_line(view) -> i32` reads the line at the top of the visible text (a line partly visible counts; 1 when the text fits or the view is not shown; 0 for a bad view) and `ps_ui_text_view_set_first_line(view, line) -> bool` scrolls so that line is at the top, as near as the text allows (the editor's File > Reload and the reload of a watched change keep the first line this way; AppKit reuses the preview's line-to-offset scroll code, the headless backend keeps the line, `headless::pushScrollTo` is the scripted user). AppKit: `NativeUiAppKitDisplay.mm`, an `NSScrollView` in the development area over a flipped document view, one `NSView` per box (drawing its own fill and line with the current appearance, so light and dark need no work) and per badge, one non-editable `NSTextField` per label that lets clicks through, an `NSViewFrameDidChangeNotification` observer on the scroll area that sends the resize event (no polling, nothing before the first display), nothing of it before the first `ps_ui_display_create`. The headless backend keeps the nodes as a tree: `headless::pushDisplayClick` (`dclick:H:ID`) and `headless::pushDisplayResize` (`dresize:H:W`, the area starts 480 wide, waiting resizes merge) are the scripted user, `headless::displayNodes(display)` reads the picture back one line per node, `headless::windowDisplay(window)` and `displaySize(display)` |
| Text marks (feature 7) | `ps_ui_supports(PS_UI_FEATURE_TEXT_MARKS) -> bool`; `ps_ui_text_view_set_gutter_marks(view, lines) -> bool` (`TextView.setGutterMarks`; `lines` is a comma separated list of line numbers from 1, `"24,30"`, each drawn as a red dot beside its number in the line-number gutter; `""` clears; false for a bad view or a list that is not numbers; presentation only); `ps_ui_text_view_watch_selection(view, enabled) -> bool` (`TextView.watchSelection`); `PS_UI_EVENT_SELECTION_CHANGED` (26, widget the view) and `PS_UI_EVENT_GUTTER_CLICKED` (27, widget the view, `ps_ui_event_command()` the line that was clicked; the gutter exists while `ps_ui_text_view_set_line_numbers` shows the line numbers). `/std/ui/native` handlers: `onSelectionChange(handler(state, text))` and `onGutterClick(handler(state, GutterEvent))`. Headless: `pushGutterClick(view, line)` (`gutter:H:L` in the scenario). |
| Dialogs | `ps_ui_open_panel(title) -> String`, `ps_ui_save_panel(title, suggestedName) -> String` (empty means cancelled), `ps_ui_panel_chosen() -> bool` (whether the last panel returned a path), `ps_ui_alert(message, detail, buttons) -> i32` |

- **Events.** `ps_ui_wait_event` blocks in the platform's run loop until something the program should handle happens,
  then returns its kind; the accessors read the fields of that event until the next wait. Kinds: `command` (a menu
  item or shortcut, with its command id), `window_close_requested`, `text_changed`, `quit_requested`,
  `control_changed`, `open_file`, and the pointer and key kinds of the widgets the program watches. Everything else
  (typing, selection, scrolling, copy and paste, undo) is handled by the native widget and never reaches the
  program.
- **Shortcuts** are written portably (`"cmd+s"`, `"cmd+shift+s"`); `cmd` means Command on macOS and Ctrl elsewhere.
  One parser reads them for every backend: `primec::ui::parseShortcut` (`runtime/ui/include/primec/ui/NativeUiShortcut.h`) gives a
  `ParsedShortcut` with `primary` (what `cmd` names: each backend maps it to Command or Ctrl), `shift`, `alt` (also
  spelled `opt`), `control` (the literal `ctrl`), a lower-case `key` and `valid`. The key is one printable ASCII
  character other than `+`, or `return` (`enter`), `tab`, `escape` (`esc`), `space`, `delete`, `backspace`, `left`,
  `right`, `up`, `down`, `home`, `end`, `pageup`, `pagedown` or `f1` to `f12`; case does not matter; `""` is no shortcut
  and is valid. An unknown modifier or key, a modifier with no key, an empty part and a key that is not last are not
  valid. A menu command never fails for its shortcut: `ps_ui_menu_add_item` adds the item, without a shortcut when the
  text is not valid (the AppKit backend maps only a valid one to a key equivalent and `NSEventModifierFlags`, and the
  headless backend lists the item without it). The AppKit backend passes a named key to `NSMenuItem` as its name, as it
  always did; a character for each named key is a follow-up.
- **Standard items** (`undo`, `redo`, `cut`, `copy`, `paste`, `select_all`, `find`, `quit`, `about`) map to the
  platform's own actions (the AppKit responder chain), so they work in the focused native widget without program code.
- **As built.** `runtime/ui/include/primec/ui/NativeUi.h` is the authority for exact signatures: flags are C `bool`, a text result
  is a `const char *` valid until the next text-returning call, `ps_ui_alert` takes button titles separated by `\n` and
  returns the pressed index, and `ps_ui_init` returns false when the app is already running. The headless backend
  (`primec/ui/NativeUiHeadless.h`) ends a scripted run with `quit_requested` once its action list is empty.
  `primec/ui/NativeUiBindings.h` binds all 142 functions into a `ScriptEngine` or `Script` under their ABI names. The
  three text-file functions (TODO-5546) let the editor open and save before owned `String` exists (TODO-5530).
- **Versioning.** `ps_ui_abi_version() -> i32` returns 0 for this table. Additions append functions; a change to an
  existing signature bumps the version. An addition a version-0 program could notice comes behind a feature that
  `ps_ui_supports(feature) -> bool` reports: the pointer and key events (`PS_UI_FEATURE_INPUT_EVENTS`, TODO-5725)
  reach a program only for the widgets it watches, so a program that never calls `ps_ui_widget_watch` gets exactly
  the version-0 events, and every version-0 function is unchanged; the first frame (`PS_UI_FEATURE_FIRST_FRAME`,
  TODO-5753) reaches only a program that called `ps_ui_watch_first_frame`; the folder events (`PS_UI_FEATURE_FOLDER_WATCH`) reach only a program that called `ps_ui_folder_watch`; the tree event (`PS_UI_FEATURE_FOLDER_TREE`) reaches only a program that made a tree. A backend without the feature answers false and
  fails every watch.

## 5. The PrimeStruct surface

```prime
import /std/ui/native/*
import /std/file/*

[effects(io_out file_read file_write) return<int>]
main() {
  [App] app{App.start("Editor"utf8)}
  [Window] window{app.window("Untitled"utf8, 720i32, 480i32)}
  [TextView] text{app.textView()}
  window.setContent(text)
  [Menu] file{app.menu("File"utf8)}
  file.item("Save"utf8, "cmd+s"utf8, SaveCommand)
  window.show()
  [bool mut] running{true}
  while(running) {
    pick(app.waitEvent()) {
      command(id) { if(id == SaveCommand) { save(window, text) } }
      windowCloseRequested(w) { running = false }
      textChanged(w) { window.setEdited(true) }
      quitRequested { running = false }
    }
  }
  return(0i32)
}
```

The names follow `docs/guides/CodeExamples.md`. The surface as built (TODO-5529) is in `docs/spec/stdlib-reference.md`
("Native UI"): `start_app(name)` replaced `App.start(name)` (a type-qualified static call did not resolve through
an import then; it does now), and `AppEvent` lists `quitRequested` first because a default sum value needs a unit first variant.

**Handlers (TODO-5709).** Controls also take handler closures, so a program need not write the loop above
(docs/architecture/WebAppsPlan.md, principle 7). An `AppHandlers<State>` (stdlib/std/ui/native/handlers.prime) holds the app's
state and a table of handlers registered once, at setup; `app.run(handlers)` loops on `ps_ui_wait_event` and calls
the handler of each event until the app quits. Each handler is a `Function<void, Reference<State>, Event>`: its own
`mut` captures keep what only it needs, the shared state comes in as the parameter, and the event is a
`/std/ui/events` struct, the same types a `/std/web` control takes. The table maps the version-0 events back to
their handlers; the pointer and key handlers (TODO-5725) use the events of `PS_UI_FEATURE_INPUT_EVENTS`, and
registering one watches its widget (`ps_ui_widget_watch` with the events that have handlers), so the platform tracks
only widgets with such handlers.

| Event (ABI v0) | Registration | The handler gets |
| --- | --- | --- |
| `command` | `handlers.command(handler)` returns a `Command`, added with `menu.commandItem(title, shortcut, command)`, `toolbar.commandButton(title, symbol, command)` (`menu.setCommandChecked(command, bool)`, `menu.followPreviewCommand(command)`, `window.selectToolbarCommand(command)`, `window.runScriptCommand(name, text, command)` for the end of a script run) | a `PointerEvent` of the primary button, no position, `clickCount` 1 |
| `command`, one of a row | `handlers.commandRange(count, handler)` returns a `CommandRange` (`first`, `count`) of consecutive ids: `toolbar.commandSegments(titles, range)`, `menu.addRecentFileCommands(range)` (one recent file per command), or one of them, `range.at(offset)`, as a `Command` | the offset of the chosen command in the range, an `i32` |
| `control_changed` of a `Button` | `handlers.onClick(button, handler)` | the same `PointerEvent` |
| `control_changed` of a `CheckBox`, `Popup`, `ItemList` | `onCheckBoxChange`, `onPopupChange`, `onListChange(control, handler)` | a `ChangeEvent`: `checked`, or `index` (the first selected row of a list, -1 for none), read from the control |
| `control_changed` of a control made after setup | `onClickOf`, `onCheckBoxChangeOf`, `onPopupChangeOf`, `onListChangeOf(find, handler)`: `find`, a `Function<u64, Reference<State>>`, gives the control's handle from the state when an event comes (0 while there is none) | as above |
| `window_close_requested` | `onWindowClose(handler)`, for every window | the `Window`; without a handler the window closes |
| `text_changed` | `onTextChange(handler)` | the `Window` |
| `open_file` | `onOpenFile(handler)` | the path, a `String` |
| `quit_requested` | `onQuit(handler)`, a `Function<bool, Reference<State>>` | nothing; `true` lets `run` return |
| every event | `afterEvent(handler)`, a `Function<bool, Reference<State>>`, after the event's handler (or none) | nothing; `false` ends `run` |
| `pointer_enter` (feature 1) | `onMouseOver(widget, handler)`, any control or text view as a `Widget` (`button.widget()`, `text.widget()`) | a `PointerEvent`: no button, the position, the modifiers, `clickCount` 0 |
| `mouse_down`, `mouse_up` | `onMouseDown`, `onMouseUp(widget, handler)` | a `PointerEvent`: the button, the position, the modifiers, the click count |
| `key_down`, `key_up` | `onKeyDown`, `onKeyUp(widget, handler)`, while the widget has focus | a `KeyEvent`: the key, the modifiers, `isRepeat`; a text view's handlers see only the keys it does not keep |
| `tree_file` (feature 4) | `onTreeFile(handler)`, a `Function<void, Reference<State>, String>`, for every tree `app.folderTree()` made (the last handler registered is called) | the file's path, a `String` |
| `display_click` (feature 6) | `onDisplayClick(handler)`, a `Function<void, Reference<State>, String>`, for every display `window.developmentDisplay()` made (the last handler registered is called) | the clicked box's id, a `String` |
| `display_resize` (feature 6) | none: the editor reads `Display.areaWidth()` after every event and describes again when it changed (the handler loop only has to know the event kind) | nothing |
| `folder_changed` (feature 3) | `onFolderChange(handler)`, a `Function<void, Reference<State>, FolderChange>`, for every watch `app.watchFolder(path)` started (the last handler registered is called) | a `FolderChange`: the watch, a `FolderChangeKind` (`created`, `changed`, `deleted`) and the path, a `String` |
| `first_frame` (feature 2) | `onFirstFrame(handler)`, a `Function<void, Reference<State>, Window>`; registering one makes `run` ask for the event, and a backend without the feature has the handler called before the first wait | the first window the app showed, drawn; once |

- **Ids stay inside.** `command` and `commandRange` hand out ids from `first_command_id()` (1000000) up, in the order
  of registration, above the ids programs pick for `waitEvent`; app code holds the `Command` or `CommandRange`. One
  `Command` in a menu and a toolbar calls one closure, so its `mut` captures are shared between the two. The controls
  that take consecutive ids (toolbar segments, recent files) take a range, whose one handler gets the offset; so does a
  family of items that differ by a number (Show Tab 1 to 9). A command id without a handler (a hand-picked one) is
  dropped by `run`, as is a control change of a control without one.
- **Controls made later.** Handlers are registered once, at setup (principle 7), but a window built on first use
  (PrimeScroll's settings window) has no controls yet then. The `...Of` registrations take a `find` closure instead of
  the control: `run` asks it for the control's handle when a control changes, so the state holds the handles and the
  handlers stay registered once.
- **After every event.** `afterEvent(handler)` runs after each event, whether a handler took it or not. It is where an
  app brings what its handlers changed on screen once (PrimeScroll: the toolbars follow the windows, the session is
  saved after a command, Open Recent is rebuilt), so each handler does its own work and sets a flag in the state.
- **When `run` returns.** On a request to quit that no quit handler refuses, and after a close request (handled or
  not) when no window is open any more (`ps_ui_window_count() == 0`). With an `afterEvent` handler, the app decides:
  `run` returns when it gives false (and still on an unrefused quit request), and the window count is not asked.
- **`waitEvent` stays.** `run` reads the same events, so a program keeps its own loop or uses handlers; one program
  uses one of the two. PrimeScroll moved to handlers (TODO-5710, below).
- **As built, and why so.** The table and the state live in a generic struct, not in `App`, `Button` or `Menu`: those
  are `u64` handles with nowhere to keep closures, and there is no global state, so registration goes through the one
  object that knows `State`; this is the shape of `WebApp<State>` (`state` field, controls registered on it). `onChange`,
  `item`, `button` and `setChecked` are overloaded on the control or the command; the per-control `onChange` names and
  `commandItem`/`commandButton` remain as methods by name, for an argument that is a method call (its type is not known
  to overload selection). `run` reads the ABI
  event kinds itself instead of `pick`ing an `AppEvent`, which has no pointer or key events. The handlers of one type share one vector and
  `run` calls each vector from one place. The arm64 native backend makes struct methods and closure calls real calls
  (TODO-5740); a target with the scalar ABI (x86_64 native, TODO-5752) inlines them and a `Function` call with every
  closure of its type at each call site, so this keeps an app's handlers compiled once there.

```prime
[AppHandlers<Greeter> mut] handlers{AppHandlers<Greeter>{[state] Greeter{[button] hello}}}
[mut] sayHello{[mut said{0i32}]([Reference<Greeter>] greeter, [PointerEvent] event) {
  said = said + 1i32
  greeter.say(greeting(said))
}}
handlers.onClick(hello, sayHello)
window.show()
app.run(handlers)
```

`examples/native_ui/hello_button.prime` is the whole program; `tests/fixtures/ui/handlers.prime` uses every row of the
table. `PrimeStruct_cpp_native_ui_*` runs both on the VM against the headless backend and compiled with `optexe`, with
the same call logs.

## 6. The text editor example

`apps/text_editor/main.prime` is a single-window plain-text editor:

- **File menu:** New, Open… (⌘O), Save (⌘S), Save As… (⇧⌘S), Reload (reads the current tab's file again from disk; with unsaved edits it first asks Reload or Cancel, is greyed for a tab with no file, and says so when the file cannot be read; `ps_ui_menu_set_enabled` greys the item), Close (⌘W). **Edit menu:** the standard items.
- The window title is the file name (or `Untitled`), and the window shows the platform's unsaved-changes marker once
  the text changes.
- Closing or quitting with unsaved changes asks Save / Don't Save / Cancel.
- Open and Save read and write UTF-8 files; a read or write error is shown in an alert instead of quitting.
- The text view uses the system monospace font; everything else about editing comes from the native control.
- **Line numbers:** View > Show Line Numbers (⇧⌘L) shows or hides a bar of line numbers to the left of the text in every
  tab (new tabs follow the current setting; the item carries a check mark). The choice is the `lineNumbers` preference (stored with
  `ps_ui_pref_set_bool`, off until chosen), also a check box of the settings window (section 15). The AppKit bar is an `NSRulerView` that numbers the TextKit 2 layout fragments of the visible
  part only.
- **Wrapping:** View > Wrap Lines (check-marked, on by default) wraps long lines at the window width or lets them
  run to the right with a horizontal scroll bar, in every tab; new tabs follow the current setting.
- **Session:** the first window is named for frame autosave, so its position and size come back. The files the
  tabs hold (in tab-bar order) and the active tab are kept as the list `session.files` and the integer
  `session.active`, saved after every command and before the tabs close on quit; the next launch reopens them one
  tab each and selects the active one (a file that is gone is skipped, a file named on the command line replaces the
  restore, and closing the last tab leaves the session as it was, since the app ends then like it does on quit; closing
  one of several tabs drops it from the session). The restore waits for the first frame (`onFirstFrame`, TODO-5753):
  the empty first window is drawn first, then the tabs come back. A file the system asks the app to open at launch (a
  double click in the Finder) arrives before the first frame and opens in the first window; the session's tabs then
  open behind it, without that file twice, and it stays selected. Until the restore has run the session is not saved
  over.
- **Open Recent:** File > Open Recent lists up to ten recently used files (opened or saved by the editor, or given on
  the command line), most recent first, with a Clear Menu item. The submenu is rebuilt after every open, save and
  clear with `Menu.clear()` and `Menu.addRecentFileCommands(range)`; choosing a file opens it like Open does.
- **Dispatch (TODO-5710).** The editor runs on handlers (section 5): its state is an `Editor` (the app, the menus and
  toolbars that follow the documents, the settings window, the commands as `EditorCommands`), every menu item and
  toolbar button is a `handlers.command` or one of a `handlers.commandRange` (scroll modes, view modes, format
  operations, headings, tables, alignments, Show Tab 1 to 9, recent files), the settings window's controls, built on
  first use, are found through `onCheckBoxChangeOf` and its siblings, and one `afterEvent` handler does what follows
  every event (the preferences shown again, Open Recent rebuilt, the toolbars synced, the session saved after a
  command, the tabs closed after Quit, the app ended with the last document). The ids come from `AppHandlers`
  (1000000 up) instead of the editor's own numbers; the call logs are otherwise those of the `waitEvent` loop, without
  the queries it made for nothing (the active window before each wait, the settings-window check before an event that
  did not use it).

## 7. Runtime gaps and how this plan closes them

| Gap | Resolution |
| --- | --- |
| Programs cannot build, slice or own text; run-time strings are never freed during a run | Owned `String`, the `string` text view and slices ([Strings, Text and Slices](../spec/strings-and-views.md), TODO-5537 to TODO-5542); whole-file text read and write as `String` (TODO-5530). Text from `getText()` is then a `String` freed when dropped, so a long editing session does not grow memory. |
| Host calls are VM-only | The runner embeds the VM; compiled backends follow in TODO-5534. |
| Each `Script::call` is a fresh run | The program owns the loop inside one long `main` run, so its state persists. |
| No callbacks | Events are values (`AppEvent` sum) returned by `waitEvent()`. |
| Native file I/O bugs (TODO-5514) | Not on the VM path; fixed separately. |

## 8. Packaging

- CMake: `PRIMESTRUCT_BUILD_NATIVE_UI` (default ON on `APPLE`) builds the AppKit backend and `primestruct_app`.
- `scripts/packaging/bundle_macos_app.sh <app.prime> <Name>` makes `Name.app`: the runner, compiled bytecode, the stdlib if
  needed, an `Info.plist`, and an ad-hoc signature for local runs. Notarization is out of scope.

## 9. Platform coverage (contract)

| Feature | macOS (AppKit) | Headless | Windows (Win32) | Linux (GTK 4) | iOS (UIKit) |
| --- | --- | --- | --- | --- | --- |
| Window, title, edited marker | full | full | title only (marker drawn as `*` in the title) | title only (`*`) | one window; title in the navigation bar |
| Multi-line text view | `NSTextView` | in-memory | RichEdit | `GtkTextView` | `UITextView` |
| Menu bar + shortcuts | full | full | window menu + accelerators | `GtkPopoverMenuBar` + accelerators | none (commands via toolbar) |
| Standard edit items | responder chain | recorded | `WM_*` messages | GTK actions | system edit menu |
| Open/Save panels | `NSOpenPanel`/`NSSavePanel` | scripted | common dialogs | `GtkFileDialog` | document picker |
| Alerts | `NSAlert` | scripted | `MessageBox` | `GtkAlertDialog` | `UIAlertController` |
| Pointer hover, press, release on a watched widget (feature 1) | `NSTrackingArea` added by the watch; presses read off the pumped events | scripted (`enter`, `down`, `up`) | `WM_MOUSEMOVE`/`TrackMouseEvent`, `WM_*BUTTON*` | `GtkEventControllerMotion`, `GtkGestureClick` | touches (no hover) |
| Keys of the focused watched widget (feature 1) | key events read off the pump; a text view's unused commands through its delegate | scripted (`keydown`, `keyup`), a modelled text view | `WM_KEYDOWN`/`WM_KEYUP` | `GtkEventControllerKey` | hardware keyboard `pressesBegan` |

Planned columns are design intent; only macOS and headless are in the first slices.

**Backend contract.** `tests/unit/ui/test_native_ui_contract.cpp` (suite `primestruct.ui.contract`, CTest entry
`PrimeStruct_native_ui_contract`) is the set of behaviors every backend must show, written against
`runtime/ui/include/primec/ui/NativeUi.h` only: C calls, no `headless::` scripting, no event loop and no visible window. Its one
backend-specific part is the class `ContractBackend`: `setUp()` gives a fresh app that has not started (headless:
`reset()`, and `PRIMESTRUCT_UI_RECENT` set so the recent files list is in memory), `tearDown()` ends the app the scenario
started (`ps_ui_quit` and `reset()`), and `callFromSecondThread(call)` runs a call on another thread and returns the
fault message the backend reported (headless: its fault hook; a backend that ends the process with exit code 3 runs the
call in a child process and returns what it printed). A new backend runs the same suite by giving `ContractBackend` its
own three functions; the scenarios do not change. Each scenario names the ABI functions it checks in the comment above
it:

- `ps_ui_abi_version`, `ps_ui_init`, `ps_ui_platform`: version 0; a call before `ps_ui_init` fails like a bad handle; a
  second `ps_ui_init` is false; the platform is one of `PS_UI_PLATFORM_*`.
- `ps_ui_folder_watch`, `ps_ui_folder_unwatch`, `ps_ui_event_folder_change`: an empty path and a bad watch fail, the
  event field reads 0 outside a folder event.
- `ps_ui_tree_*`, `ps_ui_window_set_sidebar`, `ps_ui_window_set_development_area`, `ps_ui_path_is_folder`,
  `ps_ui_path_is_file`, `ps_ui_text_view_changed_on_disk`: a bad tree, window or view fails, a window with no
  sidebar has no development area, a path that is not a folder is no root (or not a file for `is_file`), and a
  backend without trees makes none.
- `ps_ui_supports`, `ps_ui_widget_watch`, `ps_ui_watch_first_frame`: an answer for each feature id, `false` for ids
  outside the list, and the calls of a feature agree with the answer.
- `ps_ui_window_create`, `ps_ui_text_view_create`, `ps_ui_menu_create`, `ps_ui_checkbox_create`, `ps_ui_popup_create`,
  `ps_ui_label_create`, `ps_ui_form_create`, `ps_ui_window_set_content`, `ps_ui_form_add_row`: a non-zero handle for
  each; `0` for a window that is not positive in size; `false` for a bad parent, a widget of the wrong kind and a
  control a form already holds; the state of check boxes and pop-ups reads back.
- `ps_ui_text_view_set_text`, `ps_ui_text_view_get_text`: round trips of UTF-8, newlines and the empty string; a program's
  own change does not modify the view; a bad handle reads as `""`.
- `ps_ui_text_view_add_style`, `ps_ui_text_view_clear_styles`: ranges on code point boundaries are accepted, ranges inside
  a code point, empty, backward and out of the text are refused.
- `ps_ui_text_view_save_file`, `ps_ui_text_view_load_file`, `ps_ui_last_error`: a file under the test scratch directory
  round trips; a missing file, a missing folder and a file that is not UTF-8 fail, leave the view as it was and are
  explained by `ps_ui_last_error` (empty before the first failure).
- `ps_ui_pref_get_bool`, `ps_ui_pref_set_bool`, `ps_ui_pref_get_int`, `ps_ui_pref_set_int`, `ps_ui_pref_list_clear`,
  `ps_ui_pref_list_add`, `ps_ui_pref_list_count`, `ps_ui_pref_list_get`: round trips, the fallback for a key never
  stored, `""` for an index out of range, an empty key refused.
- `ps_ui_recent_add`, `ps_ui_recent_path`, `ps_ui_recent_clear`: newest first, a repeated path moves to the front, an
  empty path is refused.
- any call from a second thread (shown with `ps_ui_window_create` and `ps_ui_init`): the fault
  `ui call off the main thread: <function>` and the failure value.

The contract has run against the headless backend only; the AppKit backend is checked by its own smoke tests, and
running the contract against it is the first use of the seam.

## 10. Later

- **Compiled programs.** Let the C++ emitter (`--emit=exe`/`optexe`) call the ABI directly through `extern "C"`, then
  the native backend through a platform shim; programs stop needing the VM runner (TODO-5534).
- **More widgets:** label, button, single-line field, checkbox, list/table, split view, toolbar, status bar, layout
  stacks; each added to the ABI and the coverage matrix together.
- **Second and third platforms** (TODO-5533).

**Goal (2026-10-21): PrimeScroll compiled to native code through the C++ emitter, implemented properly.**
`primec --emit=cpp` and `--emit=native` currently reject every `[host]` call (verified on hello_window and the editor),
and the editor depends on host-returned text (panel results, error text, per-tab paths), which the compiled backends
cannot hold until the string work exists. So the order is: bytes (TODO-5537), real slices (TODO-5538), owned `String`
(TODO-5539), the `string` view (TODO-5540), host functions with `String`/`string` (TODO-5541), compiled-backend parity
(TODO-5542), then `[host]` lowering in the C++ emitter (TODO-5534), a native app build path (TODO-5559), the editor
compiling and matching its VM scenarios (TODO-5560), and the native bundle and install (TODO-5561). No VM-only
shortcut is taken for text on the way.

Status: the build path exists. `scripts/packaging/build_native_app.sh app.prime out` compiles a program with
`primec --emit=optexe` and links the AppKit backend (`--backend headless` links the scripted test backend), so the
result is a native executable with no VM or compiler in it; `PrimeStruct_cpp_native_ui_*` replays hello_window and the
editor's scenarios on the VM and as compiled programs with identical call logs, and
`PrimeStruct_native_ui_compiled_app_<part>` snapshots the compiled AppKit builds. Every scenario of the editor gate
(section 13: the `primestruct.ui.editor` and `primestruct.ui.editor_acceptance` suites, highlight samples included)
also runs on the compiled editor linked with the headless backend (`tests/unit/ui/CompiledEditorMirror.h`), and the
call log, exit code and files must equal the VM run's.

**Direct native build (primec's own backend, macOS/arm64).** `primec --emit=native app.prime -o out --link-arg
path/libps_ui_appkit.dylib` writes the Mach-O itself, with no C++ compiler and no linker: the AppKit backend is built as
`libps_ui_appkit.dylib` (target `primec_ui_appkit_dylib`), the image loads it (`LC_LOAD_DYLIB`), binds the program's
`[host]` functions to it by flat lookup at launch, and declares the SDK it was built with (`LC_BUILD_VERSION`,
`LC_UUID`) so AppKit draws the current look. `scripts/packaging/build_native_app.sh --direct` copies the dylib next to the output
and loads it through `@executable_path`; `PrimeStruct_native_ui_compiled_app_<part>` builds hello_window this way and checks
that it draws a window of the same size as the C++ build. The editor compiles this way too and opens a highlighted
Unicode file in snapshot mode. Every editor scenario (section 13) also runs on the editor built this way, linked with
`libps_ui_headless.dylib` (the headless backend and the call-log fixture), and must leave the VM's call log, exit code
and files. `scripts/packaging/bundle_macos_app.sh --native` builds PrimeScroll from it: `Contents/MacOS` holds the native
executable (about 0.5 MB) and the AppKit dylib, both ad-hoc signed, and `codesign --verify --deep --strict` passes.

## 11. TODO slices

| TODO | Slice | Verifiable here |
| --- | --- | --- |
| TODO-5528 (done) | C ABI header, headless backend, engine bindings, unit tests | yes |
| TODO-5529 | `/std/ui/native` surface and `AppEvent`, VM compile-run tests on the headless backend | yes |
| TODO-5530 | Read and write whole files as `String` (after the string slices) | yes |
| TODO-5531 | AppKit backend, `primestruct_app` runner, CMake and `.app` bundling | builds and runs on a Mac only |
| TODO-5532 | Text editor example with headless golden scenarios | yes (macOS run by hand) |
| TODO-5533 | Windows and Linux backends | per platform |
| TODO-5534 | Compiled backends call the ABI | yes for the C++ emitter |
| TODO-5535 | Launch-time harness and the reference Objective-C++ editor | on a Mac only |
| TODO-5536 | Small, lazily loaded bytecode for apps | yes |

## 13. Editor acceptance gate

"The text editor is acceptable" means the CTest entries `PrimeStruct_native_ui_editor` and `_editor_acceptance`
pass (`ctest -R native_ui_editor`: the doctest suites `primestruct.ui.editor` and `primestruct.ui.editor_acceptance`
of `PrimeStruct_native_ui_tests`, run against the headless backend, so they are part of
`./scripts/compile.sh --release` on every platform), plus the Apple-only
`PrimeStruct_native_ui_appkit_smoke_*`. Requirement to test:

| # | Requirement | Where it is checked |
| --- | --- | --- |
| 1 | Syntax highlighting for PrimeStruct, C/C++, Python, JSON, Markdown | `test_native_ui_editor_highlight.cpp`: one sample per language (`tests/fixtures/ui/highlight/`) opened in the editor, expected runs by slice, run order and boundaries, extension mapping, unknown extensions unstyled, restyle after typing; `test_native_ui_headless.cpp` for the style ABI itself (validation, replace vs typing) |
| 2 | Unicode: load, display, save | `test_native_ui_editor_acceptance.cpp`: byte-exact round trips of `tests/fixtures/ui/unicode_sample.txt` (accents, CJK, emoji, combining marks, RTL), CRLF, no final newline, empty file, typed text, invalid UTF-8 refused with the error shown; grapheme-cluster cursor and selection come from `NSTextView` (section 12); display in the smoke picture below |
| 3 | Saving and loading | `test_native_ui_editor.cpp` (type then save, save as, cancelled save and open panels, open, failing open and save with the error in an alert, close/new with each prompt answer) and `test_native_ui_editor_acceptance.cpp` (open, edit, save, reopen equality; save-as copy) |
| 4 | Standard menus and shortcuts | `acceptance: the menu bar has the standard macOS structure and shortcuts`: the exact `headless::menuBarOutline()` of App, File, Edit, View, Window and Help, and the command ids |
| 5 | Screenshots | `PrimeStruct_native_ui_appkit_smoke_*` bundles the editor and checks two drawn PNGs, the highlighted Unicode file and the File menu open (hooks in section 12); the menu structure itself is requirement 4 |

Highlighted languages and their extensions (one asserted fixture each in `test_native_ui_editor_highlight.cpp`):
PrimeStruct `.prime .ps`; C/C++/Objective-C `.c .h .cc .cpp .cxx .hpp .hh .hxx .m .mm`; Python `.py .pyw`; JSON `.json`;
Markdown `.md .markdown`; JavaScript/TypeScript `.js .mjs .cjs .jsx .ts .tsx .mts .cts`; Rust `.rs`; Go `.go`; Java
`.java`; Kotlin `.kt .kts`; Swift `.swift`; shell `.sh .bash .zsh .ksh`; SQL `.sql`; CMake `.cmake`, `CMakeLists.txt`;
HTML/XML `.html .htm .xhtml .xml .svg .plist`; CSS `.css`; YAML `.yml .yaml`; TOML `.toml`; INI `.ini .cfg .conf`.

The editor is called PrimeScroll. It keeps one native tab per document (`test_native_ui_editor.cpp`: new tab, independent
saves, open into a reused or new tab, closing and quitting with per-tab prompts; `test_native_ui_editor_highlight.cpp`:
each tab styled for its own file); the AppKit smoke test also runs it with two extra tabs.

Hand checks on a Mac (typing, shortcuts, real panels, cursor stepping over grapheme clusters) stay in TODO-5545.

## 12. macOS backend as built (TODO-5531)

- `runtime/ui/src/appkit/NativeUiAppKit.mm` implements the whole ABI with a plain `NSWindow` (no `NSDocument`, no state
  restoration), `NSScrollView` + `NSTextView` (TextKit 2 default stack), `NSMenu` with key equivalents and
  responder-chain standard items, `NSOpenPanel`/`NSSavePanel` and `NSAlert`. `ps_ui_wait_event` pumps the AppKit
  queue itself, so the program owns the loop; the application delegate turns window close, Cmd+Q and edits into events
  and never terminates the process on its own.
- `tools/primestruct_app` runs a program: `primestruct_app app.prime` compiles at launch (development),
  `primestruct_app app.psir` runs bytecode, and `primestruct_app_runtime` (no compiler linked, about 1 MB) is the
  bundle runner. `scripts/packaging/bundle_macos_app.sh app.prime Name` makes `Name.app` with the runtime runner, the bytecode in
  `Contents/Resources/app.psir`, an `Info.plist` and an ad-hoc signature. `PRIMESTRUCT_BUILD_NATIVE_UI` (default ON
  on Apple, OFF elsewhere) controls the Objective-C++ targets.
- **Snapshots without Screen Recording permission.** With `PRIMESTRUCT_UI_SNAPSHOT=/path/out.png`, the first shown
  window is rendered by its own view hierarchy (`cacheDisplayInRect`) into a PNG once its layout has settled, and the
  program is then told to quit. The app cannot become active (`NSApplicationActivationPolicyProhibited`; a run that
  does exits with status 3), and nothing appears on screen (TODO-5820): every window is transparent from its creation,
  casts no shadow, ignores the mouse and, once ordered in, is parked past the bottom right corner of the screens
  (AppKit keeps a corner of about 40 by 32 points of a titled window on a screen; leaving every screen would change
  the backing scale of the picture and mark the window occluded, which stops a web view from drawing). It still lays
  out and draws as for a user, so the pictures and the launch phases are unchanged (both checked pixel for pixel and
  by `scripts/dev/measure_startup.sh`). `PRIMESTRUCT_UI_SHOW_WINDOWS=1` shows the windows, for a person watching a run;
  the bundles the UI drivers build are agent apps (`PS_UI_ELEMENT=1` makes `scripts/packaging/bundle_macos_app.sh` write
  `LSUIElement`), so their Launch Services launches show no Dock icon either. CTest
  `PrimeStruct_native_ui_appkit_smoke_*` bundles `examples/native_ui/hello_window.prime`, runs the bundle in snapshot
  mode and checks the PNG; it also bundles the editor and checks two pictures of it (below). A snapshot run never
  outlives the process that started it (TODO-5823): it watches its parent (or `PRIMESTRUCT_UI_WATCH_PID`, for a
  Launch Services launch, whose parent is launchd) with a kqueue `NOTE_EXIT` and exits with status 70 once that
  process is gone, so a driver CTest kills at its limit leaves no app behind; the drivers set no time limit of their
  own, and a snapshot waits for a loading preview page without a slice cap. `PRIMESTRUCT_UI_SNAPSHOT_HOLD=1` keeps
  the picture from being taken; `PrimeStruct_native_ui_appkit_smoke_orphan` uses it to check the guard
  (`scripts/dev/start_orphaned_snapshot_run.py`).
- **Snapshot hooks for pictures of the editor.** `PRIMESTRUCT_UI_TYPE=text` types into the first text view,
  `PRIMESTRUCT_UI_OPEN=file` loads a file into it and highlights it (the title becomes the path), and
  `PRIMESTRUCT_UI_MENU=File` pops that menu-bar menu open for the picture. A pop-up menu is a window of its own
  whose Liquid Glass backdrop does not draw offscreen, so the picture draws a rounded backdrop and then each real
  menu row (`NSContextMenuItemView`) on it: the text, shortcuts and separators are AppKit's own rendering, the
  backdrop is ours. Example: `PRIMESTRUCT_UI_OPEN=$PWD/tests/fixtures/ui/screenshot/showcase.prime
  PRIMESTRUCT_UI_MENU=File PRIMESTRUCT_UI_SNAPSHOT=/path/out.png primestruct_app apps/text_editor/main.prime`.
  The editor's menu structure is asserted exactly by the headless gate; the picture is a visual check.
  `PRIMESTRUCT_UI_TRACE=1` logs the document and styling calls to the unified log (subsystem `com.primestruct.ui`).
  `PRIMESTRUCT_UI_OPEN_PANEL=file` makes the Open panel answer with that path, and `PRIMESTRUCT_UI_TARGET_LAST=1`
  aims the open/type hooks and the picture at the newest tab (the tab bar does draw in these pictures when the app
  has run the New command, e.g. `PRIMESTRUCT_UI_COMMANDS=1000000,1000000` opens a file into the first and a second
  tab; the editor's command ids are listed with `EditorCommands` in main.prime).

**Unicode (TODO-5548).** Text crosses the ABI as UTF-8 and files are read and written byte for byte by the backend
(no newline translation, a missing final newline stays missing, invalid UTF-8 is refused with `ps_ui_last_error()`).
Cursor movement, selection, deletion and double-click word selection are not implemented by PrimeStruct: AppKit's
`NSTextView` (TextKit) moves by extended grapheme clusters, so an emoji with a skin-tone modifier, a ZWJ sequence, a
flag or a base letter with combining marks is one cursor step, and bidirectional text is laid out by the platform.
Checked by the gate cases in `tests/unit/ui/test_native_ui_editor_acceptance.cpp` (round trips of
`tests/fixtures/ui/unicode_sample.txt`, CRLF, no final newline, empty file, typed text, invalid UTF-8) and, for
rendering, by the snapshot of TODO-5553; stepping the cursor over clusters by hand is part of TODO-5545.

**Pointer and key events (TODO-5725).** Nothing is installed at launch: `ps_ui_wait_event` hands each pumped event
to `NSApp` at once while no widget is watched. `ps_ui_widget_watch` with the hover bit adds an `NSTrackingArea`
(entered and exited, active in the active app, the visible rect) to the widget's view, whose owner reports
`pointer_enter` and `pointer_leave`; dropping the bit removes it. With any watch, the pump looks at presses, releases
and keys before AppKit handles them, so the controls keep their own behaviour: a press is hit-tested to the innermost
watched widget, and when a control's tracking loop (a button's) takes the release from the queue the release is
reported once the loop returns, ahead of the click the control made of it. A key goes to the watched widget that
holds the window's first responder; a text view gets the key first, and the program hears of it only when the view
had no use for it: its delegate sees `noop:` (an unbound combination), `cancelOperation:` (Escape) or a command the
view does not implement while the key is handed to it. Snapshot runs drive it through `PRIMESTRUCT_UI_CLICK`
(`enter:H:X:Y`, `leave:H:X:Y`, `press:H:X:Y` hit-tested but not handed to the control, `key:H:K:M` sent to a window
that is not key, so nothing takes focus); `PrimeStruct_native_ui_compiled_app_<part>` runs
`tests/fixtures/ui/input_handlers.prime` that way.

Smoke checklist (macOS 27, arm64, 2026-10-08): window and title, text view with preset text, bundle launch from
bytecode, snapshot, quit request ending the loop: checked by the automated smoke. Typing, menu shortcuts, open/save
panels and the alert need a person at the keyboard: TODO-5545.

## 14. Markdown preview

**Goal (2026-10-23): PrimeScroll shows a markdown file as it will read next to its source, in every compile mode.**
View > Show Markdown Preview (Command-Shift-M) splits the active tab into the text view and a rendered page, and the
page follows the text as it is edited. It is done when the installed native PrimeScroll can show it.

- **One converter for every mode.** `primec::ui::markdownToHtml` / `markdownPreviewPage` (`runtime/ui/include/primec/ui/Markdown.h`,
  `runtime/ui/src/Markdown.cpp`, in `primec_ui_highlight_lib`) is plain text in and text out. It lives behind the C ABI, so the
  editor program only makes host calls and runs the same in the VM, the optimized C++ build and the direct native
  build. It covers a CommonMark and GitHub subset (headings, paragraphs, fenced and indented code, quotes, nested and
  task lists, tables, emphasis, strikethrough, links, images, autolinks, bare URLs); raw HTML in the source is shown as
  text, and link and image targets are limited to http, https, mailto, relative references and `data:image/`, so a
  preview cannot run scripts. `PrimeStruct_native_ui_markdown` pins its output.
- **The web view is loaded only when needed.** The AppKit backend creates the `WKWebView` the first time a preview
  turns on (WebKit is `dlopen`ed then and its classes are used by name, so neither the compiled editor nor the AppKit
  dylib lists WebKit, which `PrimeStruct_native_ui_compiled_app_<part>` checks with `otool -L`), and destroys it when the
  preview turns off, so a session that never previews has the launch time and memory it has today (the installed
  PrimeScroll peaks at about 118 MB resident; with a preview on, the main process is about 25 to 30 MB larger, and the
  WebKit processes are separate).
- **As built (AppKit).** The preview is an `NSSplitView` with the text view on the left and the web view on the right,
  half and half, created for the tab that asked. JavaScript is off in the page; navigation is locked (the page the
  preview loads is allowed, in-page `#fragment` links work, a click on an http, https or mailto link opens the default
  browser and nothing navigates the preview). Refreshes are coalesced to one page load per run-loop turn. Scrolling is
  locked between the two views by source line: the converter tags every block and list item of the page with the line it
  starts on (`data-line`, `markdownToHtml(text, true)`), the text view reports the line, with the fraction through it,
  at its top, and the page scrolls to that place by interpolating between the tops of the blocks around it (and the
  other way round), so a tall code block or table does not put the views out of step; the end of either view is the end
  of the other, and a view that cannot scroll leaves the other alone. This is one of four scroll modes
  (`ps_ui_preview_set_scroll_mode`): independently; linearly (the same fraction of what each can scroll); by block
  (above, the default); and with the cursor (the page scrolls when the text cursor moves, putting its line a third of
  the page's height below the top, and scrolling either view alone moves nothing). The text is laid out in full before a
  line is mapped to a position, because TextKit only estimates the height of what it has not laid out and a line far
  down the source was put in the wrong place. A page that is reloaded (every edit) starts at the top, so after each load
  the position is put back by mode (together: to the text view; with the cursor: to the cursor's line; independent: to
  where it was), the mode can be chosen from View > Scroll Preview as well as Settings, and a document opens with its
  cursor at the start. The top line of the text view is read from its TextKit 2 layout fragments, not from a character
  index (after an edit that returned the end of the text). `PrimeStruct_native_ui_appkit_scroll_*` asserts the modes
  with the snapshot harness (`PRIMESTRUCT_UI_CARET`, `PRIMESTRUCT_UI_TYPE_AFTER_SCROLL`, `PRIMESTRUCT_UI_REPORT`);
  `docs/guides/PreviewScrollTests.md` lists the scenarios and the by-hand checks. The session remembers which tabs had their
  preview on (`session.previews`, "1" or "0" per tab with a file, in the order of `session.files`) and the next launch
  switches those previews on again; restoring a session also selects the tab that was active, the first one included. The text view is observed directly (the bounds
  notification of its clip view) and moves the page with a script; the page has no scroll notification, so a local event
  monitor sees the wheel, keys and drags over it, reads its position back with a script and moves the text view (again
  after 250 ms, for the page's scrolling animation). A page that finishes loading goes to where the text view is, so an
  edit does not lose the reader's place. Snapshot runs scroll one view with `PRIMESTRUCT_UI_SCROLL=text:1` or
  `preview:1`, and the smoke test checks the other follows. The View item's check
  mark follows the active tab through `validateMenuItem:`. A snapshot (`PRIMESTRUCT_UI_SNAPSHOT`) waits for the page
  and draws the web view through `takeSnapshotWithConfiguration:`; the smoke test takes one of
  `tests/fixtures/ui/screenshot/preview.md` with `PRIMESTRUCT_UI_COMMANDS=1000008` (Show Markdown Preview).
- **ABI.** Four functions (section 4): `ps_ui_window_set_preview(window, on)`, `ps_ui_window_has_preview(window)`,
  `ps_ui_window_refresh_preview(window)` and `ps_ui_menu_follow_preview(menu, commandId)`. The backend owns the
  preview view; the editor decides when it shows (View > Show Markdown Preview, one preview per tab, its check mark
  following the active tab) and when it refreshes (every text change and every file opened into a tab).
- **Slices (all done).** The converter (TODO-5588), the ABI with the headless backend and the editor menu (TODO-5589:
  the editor scenarios run it on the VM, the optimized C++ build and the native build), and the AppKit split view with
  the lazily loaded web view (TODO-5590). The installed native PrimeScroll shows it.

## 15. Settings window

**Goal (2026-10-24): PrimeScroll has a proper settings window.** Command-Comma (the application menu's Settings...)
opens one window with tabs. Every setting is kept between runs, takes effect at once, and keeps the View menu in
step with it.

- **General:** Reopen the files of the last session (`restoreSession`, on).
- **Editor:** Show line numbers (`lineNumbers`, off; it replaced the application menu's Start with Line Numbers),
  Wrap long lines (`wrapLines`, on), Font size (`fontSize`, 13; a pop-up of 11, 12, 13, 14, 16, 18, 20 and 24).
- **Markdown:** Open markdown files with the preview on (`previewMarkdown`, off), and how the source and the preview scroll
  together (`scrollMode`, by block: independently, linearly, by block or with the cursor).
- **Controls.** The ABI grows a small widget set (section 4, Controls and forms): labels, check boxes, pop-ups, forms,
  tabs, the settings window style and the control-changed event. The headless backend prints a control tree as text
  (`headless::controlOutline`), so an acceptance test can pin the whole window like the menu bar's outline.
- **Not a document.** A settings window is never a tab and does not count as an open document: closing the last
  document ends the app and closes the settings window with it.
- **Slices (all done).** The controls ABI with the headless backend, the bindings and the stdlib (TODO-5592), the
  AppKit controls and the settings window style (TODO-5593), then the editor's window and its preferences (TODO-5594).
- **In the editor.** `main.prime` keeps a `Settings` struct of the window and control handles (0 while closed). A
  control event is matched against those handles, the matching preference is written, and `refresh_preferences` applies
  the editor preferences to every document and updates the View menu items and the check boxes. Documents are the
  windows other than the settings window; menu commands that arrive while it is active act on the first document.

## 16. File associations

**Goal (2026-10-26): PrimeScroll can be made the default application for a set of file types from its settings
window, including `.prime`; choosing another editor is the system's own way (Open With, Change All), which the declared types
support.**

- **What the app declares.** `apps/text_editor/file_types.txt` lists the file types as `name|extensions|optional
  type identifier`: Plain text, Markdown, PrimeStruct source (`.prime`, with the exported identifier
  `org.primestruct.prime-source`), JSON, YAML, Configuration, C and C++, Shell scripts, Python, Web scripts and styles,
  and Logs. `scripts/packaging/bundle_macos_app.sh` turns the file next to a program into `CFBundleDocumentTypes` (ranked as an
  alternate handler, so installing the app changes nothing by itself) and, for entries with an identifier,
  `UTExportedTypeDeclarations` conforming to `public.source-code`. The program reads the list back with
  `ps_ui_document_type_count/name/extensions`, so the bundle is the one source; the headless backend has a fixed copy
  that a test keeps equal to the file.
- **Making the default.** `ps_ui_set_default_app(extensions, appPath)` makes the application at `appPath` ("" is the
  app itself) the system's default for a comma separated list of extensions (AppKit: `NSWorkspace
  setDefaultApplicationAtURL:toOpenContentType:completionHandler:`; the system may ask the user to confirm), and
  `ps_ui_default_app(extension)` reads the current handler. Choosing another editor than PrimeScroll is left to
  the system (Finder's Open With and Change All); the app has no chooser of its own. The system asks the user to
  confirm every content type it is asked to change, one question each, so a request is cut down to what it must ask:
  extensions that share a content type (txt and text, md and markdown) count once, and the types the application already
  opens are left out; the Files tab sends all selected types in one request. Launch Services' older
  `LSSetDefaultRoleHandlerForContentType` is no way around the questions: tried on a scratch type it returns success
  and changes nothing. `PRIMESTRUCT_UI_DEFAULT_APP_PLAN=file` is a dry run that writes the content types of the request
  (each once, also those the application already opens) to the file.
- **Opening.** A double click, Open With or a drop on the icon reaches the program as `PS_UI_EVENT_OPEN_FILE`
  (`AppEvent.openFile`, the path from `App.eventText()`).
- **Drag and drop.** The text views take files dropped on them as open requests (`PSDropTextView`: each dropped file is a
  `PS_UI_EVENT_OPEN_FILE`; the path is not pasted; dragging text is unchanged). The catch-all "Any file" document type
  (`public.data`, handler rank None) of the bundle lets any file be dropped on the Dock icon and offers the app in Open
  With for every file, without making it anybody's default. Checked with the harness drop and with a real
  Launch Services open of an undeclared extension; a real mouse drag and a Dock drop are tried by hand. The markdown
  preview (a web view) takes dropped files the same way (`PSDropWebView`, a runtime subclass of `WKWebView`: it used to
  refuse the navigation a drop asks for and so did nothing); the harness drops on it with `PRIMESTRUCT_UI_DROP_PREVIEW=path`.
- **Settings.** A Files tab: a selectable list (`ps_ui_list_*`: rows of text, any number selected, a change of the
  selection is a `PS_UI_EVENT_CONTROL_CHANGED`) with one row per declared file type, "✓ Markdown (.md, .markdown) -
  PrimeScroll": a check mark when PrimeScroll is the default of the type's first extension, then the application that is.
  The Make Default button makes PrimeScroll the default of the selected rows (selecting alone changes nothing; with
  nothing selected it does nothing). Opening a file the system asks for opens it in the untitled tab or a new one, or
  selects the tab that already holds it.
- **Test bundles.** A bundle that declares document types can become the system's handler of the user's files (a
  build-directory test bundle showed up as the default of `.prime` and the configuration types). Tests that do not look
  at the types set `PS_NO_DOCUMENT_TYPES=1` for the bundle script, and the smoke test unregisters the bundles that do
  declare them (`lsregister -u`).
- **No cost at startup.** Everything here happens only when the settings window is built or a button is pressed. The
  bundle's document types are read on the first call, the default application is looked up and set only then, and the
  application panel only opens on a click; nothing of it is on the way to the first window, so the launch time does not
  change. The one launch-time effect is the link to `UniformTypeIdentifiers`, which AppKit loads anyway (a launch loads
  the same libraries as before; checked with `DYLD_PRINT_LIBRARIES`).
- **AppKit.** `NSButton`; `application:openFiles:` for open-file requests (macOS also sends one for a file named on the
  command line, so a program should not open it twice); `CFBundleDocumentTypes` of the Info.plist for the declared types;
  `NSWorkspace` with `UTType` for reading and setting the default.
  The snapshot harness has `PRIMESTRUCT_UI_CLICK=button:H` (and `tab:H:I`, which shows page I of the tabs control H, and `rows:H:1,3`, which selects those rows of the list H),
  `PRIMESTRUCT_UI_OPEN_FILE_EVENT=path` (with `PRIMESTRUCT_UI_OPEN_FILE_EVENT_SLICES=n` idle slices before it, and `PRIMESTRUCT_UI_AWAIT_OPEN_FILE=path` for a run that waits for the system's request instead of an idle time) and `PRIMESTRUCT_UI_DROP=path` (a file dropped on the text view). Setting a default is not exercised by a test (it changes the user's settings); reading
  it is.
- **Slices.** The ABI, the headless backend, the bindings and the stdlib (TODO-5599), the AppKit backend and the bundle's
  Info.plist (TODO-5600), then the editor's tab and open-file handling (TODO-5601). A bytecode-only bundle passes its
  arguments to the program like a native one (TODO-5602).

## 17. Markdown toolbar and editing

**Goal (2026-10-26): a toolbar that shows up by context, starting with markdown: a markdown document has one, other file
types do not.** The toolbar switches between the text editor, a split view and the preview, and inserts the common
markdown constructs; tables get the most help.

- **Context.** A window shows the toolbar when its file is markdown (`.md`, `.markdown`) or when its preview is on; the
  editor decides per window (`ps_ui_window_set_toolbar`, 0 hides it) whenever the file opens, is saved under another name
  or the preview changes. Nothing of it is built for other files, and the toolbar's items are made when the first
  markdown window needs them, so the launch time does not change.
- **View modes.** The preview of a window has three modes (`ps_ui_window_set_preview_mode`): 0 the text editor alone,
  1 split (the existing preview), 2 the preview alone. View > Show Markdown Preview still toggles 0 and 1, and the
  mode is part of the saved session. The toolbar's segmented control (Editor, Split, Preview) shows and sets it; View
  gets the same three commands with shortcuts.
- **A toolbar is a list of commands.** `ps_ui_toolbar_*` describes buttons (a command id, a title, an SF Symbol name),
  a segmented control (consecutive command ids), menu buttons (an existing `Menu`) and separators; a click is a
  `PS_UI_EVENT_COMMAND`, exactly like a menu item, so the program has one place that handles a command whether it came
  from the toolbar, the menu bar or a shortcut, and the Format menu offers the same commands with shortcuts. AppKit makes
  an `NSToolbar` per window from the description (the toolbar's own overflow handles a narrow window).
- **Insertions are text transformations, written once.** `primec::ui::markdownEdit` (`runtime/ui/include/primec/ui/MarkdownEdit.h`)
  takes the text, the selection and an operation and returns the change and the new selection; the backends only apply
  it as one undoable edit (`ps_ui_text_view_markdown_edit`), so the behaviour is the same on every backend and is tested
  as plain strings. How editors usually do it, and what this does:
  - *Inline marks* (bold `**`, italic `*`, strikethrough `~~`, code `` ` ``): wrap the selection and keep it selected;
    with no selection wrap the word at the cursor, or insert the pair with the cursor between; a second use takes the
    marks off again (bold and italic together `***` are told apart by counting the stars); spaces at the edges of the
    selection stay outside the marks. Link and image: `[text](url)` with the selection as the text and `url` selected for
    typing (a selected URL becomes the target instead).
  - *Line formats* (heading level 1 to 6 or none, bulleted, numbered and task lists, quote): apply to every line the
    selection touches, convert one list kind into another, and toggle off when every line already has it; blank lines are
    left alone; numbers count up. A fenced code block wraps the selected lines (or inserts an empty one with the cursor
    inside) and unwraps when it is already wrapped; a horizontal rule goes on its own line between blank lines.
  - *Tables.* Raw pipe tables are hard to type, so the help comes in four parts, as in the table editors of the popular
    editors: Insert Table (columns and rows from a menu: 2 by 2, 3 by 3, 4 by 3, 5 by 4) makes a formatted skeleton with the
    first header selected for typing; Format Table aligns the columns (padding by the column's alignment, `:--`, `:-:`, `--:`
    kept); with the cursor in a table Add Row, Add Column, Delete Row, Delete Column and Align Left, Center, Right edit it
    and reformat it; and, in a markdown text view, Tab and Shift-Tab move between cells (selecting the cell's text),
    formatting the table first, and Tab in the last cell adds a row. Outside a table Tab is an ordinary tab. A table is
    the lines around the cursor that contain pipes with a delimiter row as the second line (GitHub's rule); escaped pipes
    `\|` stay in their cell.
- **Slices.** The editing library (TODO-5609), the ABI, headless backend, bindings and stdlib (TODO-5610), the AppKit
  toolbar, preview-only layout and edits (TODO-5611), then the editor's toolbar, Format menu and commands (TODO-5612).
  Smart list continuation on Return (a new bullet after a bullet) is the usual next step and is not part of these.

## 18. Running scripts

**Goal (2026-10-27): editing a `.prime` file offers a Run button; the editor runs the script on the PrimeScript interpreter
and shows its text output in a pane at the bottom of the window, like the markdown preview but simpler.**

How it is read: the editor's text is compiled and run by the interpreter (`primec::embed::ScriptEngine`, docs/guides/Embedding.md)
**in a process of its own**. A run takes no arguments and shows what the script prints (stdout and stderr, in program
order) plus the compile or runtime diagnostic or the exit code. A script that does not end can be stopped, and a script
that opens windows is an app of its own.

- **Cancellation (TODO-5613, done).** `Vm::setCancelFlag` / `RunOptions::cancel`: the plain interpreter polls an atomic
  flag every 1024 steps and fails with "execution stopped"; a run with a flag skips the fast kernel. Output goes to a
  `RunOptions::output` callback (the VM's `VmOutputSink`). The editor no longer uses it (it ends a process instead); it
  stays for embedders.
- **The runner process (TODO-5617, done).** `primestruct_app --script-host NAME` (the development runner: compiler,
  interpreter and the native UI bindings; bundled as `Contents/MacOS/PrimeScriptRunner`) reads the script from stdin,
  runs it with the native UI bound and prints its last line ("[exit code N]", or the diagnostic) to stderr; stdout is
  unbuffered and shares one pipe with stderr, so the output stays in program order. `runtime/ui/src/ScriptProcess.cpp` (in
  `primec_ui_highlight_lib`, plain C functions `ps_script_start/stop/release`, `runtime/ui/include/primec/ui/ScriptRunner.h`) spawns
  it with `posix_spawn`, writes the text, reads the pipe on a worker thread, and ends the process on Stop or when its
  window closes (SIGTERM, SIGKILL after three seconds). It finds the runner through `PRIMESTRUCT_SCRIPT_RUNNER`, then
  `PrimeScriptRunner` beside the library or program, then the build tree's `primestruct_app`. The stdlib directory goes to
  the child as `PRIMESTRUCT_STDLIB`. An earlier in-process version (a 19 MB dylib loaded with dlopen) was replaced: it
  could not run scripts that use the UI, could not stop a blocked script, and its allocator clashed with the compiler
  arena's global `operator new` inside libc++.
- **ABI (TODO-5614, done).** `ps_ui_script_run(window, name, text, endCommand)`, `ps_ui_script_stop`,
  `ps_ui_script_running`, `ps_ui_window_set_output_visible/output_visible`. The backend owns the pane: a run clears and
  shows it and appends the output as it arrives (queued to the main thread); the end of a run is a command event with
  `endCommand` and the window. Headless: the output and the end are handed over only when no user action is left, or at
  a `wait` scenario step (`pushWaitScript`), so a scenario is deterministic; `WindowState.output/outputVisible/
  scriptRunning`.
- **AppKit (TODO-5615, done).** The output pane is a read-only monospaced NSTextView in an NSSplitView with a horizontal
  divider under the window's content (about a third of the height); a run clears and shows it, appends the output on the
  main thread (`dispatch_async` plus a wake-up event, since `ps_ui_wait_event` sleeps in `nextEvent`) and enqueues the end
  command. Turning a preview on closes the pane first. `scripts/packaging/bundle_macos_app.sh` copies `primestruct_app` into
  `Contents/MacOS/PrimeScriptRunner` and `stdlib/` into `Contents/Resources`. Nothing is started at launch. The harness
  delivers `PRIMESTRUCT_UI_COMMANDS=+1000058` (Run) after `PRIMESTRUCT_UI_OPEN` has loaded its file and a snapshot
  waits for a running script.
- **Editor (TODO-5616, done).** A `.prime` window gets a toolbar with Run (`play.fill`), Stop (`stop.fill`) and,
  after a separator, Output (`rectangle.bottomhalf.inset.filled`: hides or shows the output pane, the same command as
  the menu's Show Output); the Run menu has Run Cmd+R, Stop Cmd+period and Show Output (Cmd+Option+O); the end of a run
  is the command `scriptDone` (`window.runScriptCommand`; nothing to do but what follows every command). The text run is the tab's text as it is, saved or not, named by the tab's path (or
  "untitled.prime"). `sync_toolbars` takes the kind of toolbar (1 markdown, 2 script) and is called once for each; a
  window of neither kind has none. The Run menu shifts the handles of every window created after the menus by one.
  A compiled (optexe) editor crashed freeing a reassigned `String` local, so `run_script` builds its strings with
  locals and branches.

## 19. Open Folder

**Goal (2026-12-01, TODO-6341, done 2026-12-02): File > Open Folder... shows a folder as a file tree beside the tabs.**
The first step of the development mode of the editor (docs/architecture/AiWorkflowPlan.md section 4.1); the mode itself is TODO-6335.

How it is read: the editor (`apps/text_editor`) asks for a folder (`App.chooseFolder`, the panel of
`ps_ui_open_folder_panel`), shows it as a tree in a sidebar at the left of every tab, with the operating system's own
file icons, and watches it (`App.watchFolder`).

- **The tree.** Folders first, then by name; a folder is listed when the user opens it, never before, so a folder of ten
  thousand items costs nothing until it is opened and the icons are made only for the rows on screen. The tree is the
  ABI's `ps_ui_tree_*` (section 4, "Folder trees") over one shared model, `primec::ui::FolderTree`; every tab holds the
  same tree in its sidebar and the tabs follow each other's opened folders. Clicking a file opens it as a tab
  (`onTreeFile`, the same path as a file the system asks to open: an open tab of the file is selected instead); clicking a
  folder opens or closes it.
- **Watching.** A change under the folder (`onFolderChange`) makes the tree list the folder that holds the item again
  (`itemChanged`; open folders below it stay open) and is followed by the tabs: a tab with the changed file whose text
  the editor did not change loads the file again, a tab with unsaved edits keeps its text and shows "changed on disk" in
  its title (saving puts the title back), and the editor's own save is no change (`ps_ui_text_view_changed_on_disk`
  compares the file with what the view saw when it last read or wrote it).
- **Recents and the session.** The folder joins File > Open Recent (choosing it there opens it as a folder, not as a
  document) and is kept as the `session.folder` list, restored after the first frame with the tabs (and under the same
  preference, "Reopen the files of the last session").
- **Startup.** Nothing of this loads at launch unless a folder is restored: the launch makes no tree, no watch, no
  sidebar, and reads no folder (a test of the call log of a launch with no folder checks it; the numbers are in
  docs/roadmap/todo_log.md, TODO-6341). The restored folder is made after the first frame, as the session's tabs are.
- **Development mode (TODO-6335).** A folder with a `main.prime` or `make.prime` at its root, or a `.ps` folder,
  is a PrimeStruct project (`is_project_folder` in the editor, which asks `App.isFile` and `App.isFolder`): its
  windows get an empty development area between the tree and the tab (`Window.setDevelopmentArea`,
  `ps_ui_window_set_development_area`; the placeholder of the box view), and a later folder that is no project
  takes it away. There is no menu item for it and nothing is created for a folder that is no project. AppKit adds
  one more subview to the sidebar's split view, so nothing of it exists before a project opens.
- **Lowered pane (TODO-7130).** A `lowered` choice in the first row of the box view turns the development area into the
  lowered form of the definition last chosen: a click on a leaf of the box view chooses it (and still opens its source),
  and with the pane on `primec --emit=vm --dump-stage ir-lowered --dump-definition <path>` runs in a background process
  (`LoweredPane`, stdlib/std/ui/native/lowered_pane.prime, a `BackgroundRun`) for the project's entry file; the text
  shows as muted lines, a template (`instances` of the outline, `instanceCount`) lists `instance <n>` choices that ask for
  `--dump-instance <n>`, and a run that fails (a definition that the entry point does not reach, or one inlined at every
  call) keeps the last text with a note. Nothing runs while the pane is off, and a folder that is no project has no pane.
  The pane follows the text cursor: `ps_ui_text_view_cursor_line(view) -> i32` (`TextView.cursorLine()`; the line, from 1, that holds the start of the selection; 0 for a bad view) is read after every event while the pane is on, `/std/outline` `definition_at(outlineText, file, line)` names the innermost function that holds the line, and a cursor that moved into another definition than the pane shows chooses that one (a move inside the definition shown, or outside every definition, starts nothing; a cursor that did not move starts nothing). A text view that asked with `ps_ui_text_view_watch_selection(view, true)` (`TextView.watchSelection`; every document of the editor does) raises `PS_UI_EVENT_SELECTION_CHANGED` (26) when its selection moves (an arrow key, a click in the text; AppKit through `textViewDidChangeSelection:`, one event per turn of the run loop; the headless backend from `pushSelectText` when the selection differs), and the check runs after it like after every event the editor receives. A selection the program sets itself (`goto_line`, `load_file`, `markdown_edit`) raises none; a typed character moves the selection too, and `PS_UI_EVENT_TEXT_CHANGED` comes with it. The pane in a real window
  is a hand check (docs/roadmap/todo_log.md).
- **Level lens and Fix all (TODO-7133).** `ps_ui_text_view_replace_range(view, startLine, startColumn, endLine, endColumn, text)`
  (`TextView.replaceRange`; lines and columns from 1, columns in UTF-8 bytes, `primec/ui/TextPosition.h`) replaces a range as one
  undoable change that marks the view modified and raises `PS_UI_EVENT_TEXT_CHANGED`. The editor's level lens runs
  `primec --emit=outline --lint=raise` in a background process (only while the lens is chosen) and its `Fix all` row applies the
  lint's replacements, one edit per file, to the tabs that hold the files; a tab with unsaved edits refuses the whole action.
  The headless backend has no undo stack, so one `replace_range` call per file stands for one undo step; the lens and the undo in a
  real window are a hand check.
- **Box view (TODO-6337).** In development mode every document window draws the display description of the outline
  (`/std/outline` `describe`, 640 layout units wide) in its development area with native components
  (`Window.developmentDisplay`, `Display.addBox`, `addLabel`, `addBadge`; a `BoxPainter` in the editor walks the
  description's JSON). A click on a box that holds others enters it (the description then has its header report on top
  and the editor puts a row `< parent` above it that goes up one box); a click on a leaf opens its source file at
  its line (`/std/outline` `locate`, `TextView.gotoLine`; a file that is not on disk opens nothing). The view redraws
  when the outline run changes (`outline.runs`, a run going or failing: until the first outline it shows one muted
  line saying so) and a window that opens later draws too. Nothing of it exists before a project opens: the launch
  makes no display call, and `afterEvent` only tests `developmentMode`. The development area is 480 points wide at
  first and scrolls in both directions. Callers and callees are the link rows of the entered box's report; no edges
  are drawn. The review of a definition (docs/architecture/AiWorkflowPlan.md section 4.3): when an outline arrives the editor reads
  `ProjectRoot/.ps/metadata.json` (once per project), records the stamp of each summary whose text changed (the file is
  written only then) and draws the boxes with the review notes of `/std/outline_metadata`; a click on a `mark-reviewed<path>`
  box stores the Reviewed mark with `App.today()` (`ps_ui_today`, `YYYY-MM-DD`; the headless backend answers `2000-01-01`),
  and a metadata file of another version is left alone and takes no mark. The three calls it needs have no feature flag:
  `ps_ui_read_text(path) -> text` ("" for a missing file), `ps_ui_write_text(path, text) -> bool` (makes the folder) and
  `ps_ui_note_step(text) -> bool` (names a step the program took: the headless backend writes it to the call log, the editor notes one `describe box view` per description it builds, AppKit ignores it), `ps_ui_today() -> text`; `/std/outline_metadata` file functions do not run in the compiled editor (TODO-7160). The first row of the area is the choice of lens: boxes with the ids `lens-effects` (the default),
  `lens-structure`, `lens-purity` and `lens-change`, the one in use drawn as a title; a click on one sets the editor's `boxLens` and redraws once, and
  a new outline is drawn in the lens already chosen (the lenses are described in docs/spec/stdlib-reference.md,
  Outline display description; the row that goes up moves below the lens row). The ids hold no `:` or `;`, which a
  headless scenario uses as separators. The `change` lens compares the outline with the one of the last commit
  (`BaseOutline`, `stdlib/std/ui/native/base_outline.prime`, docs/spec/stdlib-reference.md): choosing it starts, one after
  the other, `git rev-parse HEAD`, then for a commit not seen before `git archive`, `tar`, `rm` and `primec --emit=outline`
  on the unpacked tree under `.ps/base/`; nothing runs before the lens is chosen. A project that is no git repository, or a
  run that fails, draws one line `no base: <why>` and leaves the other lenses alone.
- **Coverage lens.** `lens-coverage` is the last lens choice. Run > Run Tests (Cmd-Option-T, command 1000080) runs
  `primec --test --emit-coverage` on the project's entry in a background process, on that action only: opening a project
  and choosing the lens start no test run. The document of a run that passed is kept, written to `.ps/coverage.json`, and
  `primec --emit=outline --coverage .ps/coverage.json` merges it into the outline the lens colors by (also again with every
  new outline while the lens is chosen). A run that fails (a failing test ends with status 1) keeps the coverage of the last
  good run, and the lens row says `tests failed, coverage of the last good run`; `running tests...` shows while one runs.
  Before the first good run the lens says `no coverage`.
- **Trust lens.** `lens-trust` follows `lens-coverage` and reads the same outline (`primec --emit=outline --coverage`, which
  carries `trust`): boxes are `none`, `tested` or `contracted`, a namespace the lowest of its functions with a tooltip naming
  the function, and Reviewed shows as the badge and in the tooltip. Like the coverage lens it starts no test run and says
  `no coverage` before the first good Run Tests.
- **Review queue.** `lens-queue` follows `lens-trust`, reads the same outline and lists in the report of the development area
  the impure, unreviewed functions with trust `none` or `tested` (`/std/outline` `reviewQueue`); a click on an entry is a
  click on the box (a function opens its source), `mark reviewed` on an entry stores the mark and the entry leaves the
  list. No test run starts for it; before the first good Run Tests it says `no coverage`.
- **Not here.** The outline rebuild (TODO-6382), a Close Folder item, a "reveal in tree" for the active tab, and a
  drawn "changed on disk" bar: the mark is the tab's title.

## 20. Canvases, audio and HTTP

A program whose whole window is its own design (a media player, a game board) draws it itself instead of composing
native controls. Three features of the C ABI serve it (`runtime/ui/include/primec/ui/NativeUi.h`, section "Canvases");
`/std/ui/canvas` (`stdlib/std/ui/canvas/canvas.prime`) wraps them. The first program built on them is the Lur music player
(github.com/ChristofferGreen/Lur).

- **Canvas (`PS_UI_FEATURE_CANVAS`, 8).** `ps_ui_canvas_create(window, underTitlebar)` makes a view that fills the window
  (with `underTitlebar` also its title bar, made transparent, the platform's window buttons kept on top, and the top 28
  points moving the window when dragged). The program describes a frame between `ps_ui_canvas_begin` and
  `ps_ui_canvas_end` as rounded rectangles (filled, stroked, gradients, soft shadows), circles, lines, triangles, one-line
  text in the system font with tabular digits (`ps_ui_canvas_text_width` measures it), images, and nested clips and
  transforms (`push_clip`, `push_transform`, `pop`). The backend keeps the frame and redraws it itself, so a resize or
  exposure never waits on the program. Positions are points as doubles; colors are `0xRRGGBBAA` in a `u64`, because the
  C++ emitter's host types have no `u32`. A canvas gets its pointer, wheel and key events without `ps_ui_widget_watch`:
  `MOUSE_DOWN`/`UP` (with the click count), `POINTER_MOVE` (35, coalesced; carries the pressed button while a press lasts),
  `POINTER_LEAVE`, `SCROLL` (36, distances `ps_ui_event_scroll_x`/`_y` in points), `KEY_DOWN`, `CANVAS_RESIZE` (37).
  Timers (`ps_ui_timer_start`, `PS_UI_EVENT_TIMER` 34, never more than one queued per timer) and `ps_ui_clock_ms` (with `ps_ui_unix_time` for the time of day to tell a service) drive
  animation; `ps_ui_image_load` and `ps_ui_image_accent` (the image's dominant saturated hue) load pictures;
  `ps_ui_window_set_content_size` and `ps_ui_window_set_size_limits` size the window; `ps_ui_data_folder` and
  `ps_ui_music_folder` name the app's and the user's folders (`PS_UI_DATA_DIR` and `PS_UI_MUSIC_DIR` name other ones, on
  both backends, so a test run leaves the user's alone).
- **Design size.** `ps_ui_canvas_set_design(canvas, width, height, minHeight, maxHeight, minScale, maxScale)` makes the
  window scale instead: the canvas is `width` units wide whatever the window's width, and drawing, event positions,
  scroll distances and `ps_ui_canvas_width`/`_height` are in units, which the backend scales (text and lines are drawn at
  the scaled size, not stretched). Dragging a corner or a side of the window scales it between the two scales; dragging
  the top or bottom edge changes the height in units between the two heights (equal ones fix it); the zoom button keeps
  the scale and takes the height the screen allows. A scaling drag never grows the window past the edge of the screen:
  the canvas gets lower in units first, down to `minHeight`, and there the scale stops. The window's saved frame carries
  the scale to the next launch, because the scale is the window's width over the design width. It replaces
  `ps_ui_window_set_content_size` and `ps_ui_window_set_size_limits` for that window.
- **Context menus on a canvas.** `ps_ui_canvas_popup_menu(canvas, menu, x, y)` opens a menu of `ps_ui_menu_create`
  at a point of the canvas (units) and returns when it has closed; a chosen item is a `PS_UI_EVENT_COMMAND` like any
  menu item's. The menu is the system's, so it reaches past a small window, and its check marks are those of
  `ps_ui_menu_set_checked`. A program opens it on a press of `PS_UI_BUTTON_SECONDARY` (or a Control-click); no release
  follows that press. Headless logs the call, and a script chooses with `command:ID` (a right click is
  `down:X:Y:1:0:1`).
- **Text fields on a canvas.** A program that draws its own form still wants real text fields: paste, selection, undo,
  input methods and VoiceOver are the system's. `ps_ui_canvas_place(canvas, field, x, y, width, height)` puts a text
  field nothing else holds on the canvas at a rectangle in units, above the drawing; it follows the canvas's scale, one
  line of text is centred in the height, and Tab walks the placed fields in reading order. A width of 0 takes the field
  off again, and so does closing the window, so a program makes its fields once and places them each time its window
  opens. `ps_ui_text_field_set_plain(field, size, color)` strips the bezel, background and focus ring and sets the
  text's size (in units) and colour, so the program draws the well around the field; such a field reports the keyboard
  coming and going as `PS_UI_EVENT_TEXT_FIELD_FOCUS` (43, command 1 or 0) for the program to light the well.
  `ps_ui_secure_field_create` is a field that shows dots (a token, a password); showing the secret is two fields
  swapped on the same rectangle. `ps_ui_canvas_scale` gives the points per unit, so a second window opens at the first
  one's scale, and `ps_ui_open_url` opens an http(s) address in the browser. A window that closes drops its canvas.
- **Audio (`PS_UI_FEATURE_AUDIO`, 9).** `ps_ui_audio_*` plays one file or http(s) stream at a time (AVPlayer on macOS) and
  reports state changes as `PS_UI_EVENT_AUDIO` (38). `ps_ui_audio_level(player, band, bands)` gives log-spaced spectrum
  levels and `ps_ui_audio_sample` the newest samples, from an `MTAudioProcessingTap` and a vDSP FFT. `ps_ui_waveform_create`
  reads a local file's loudness in the background (`PS_UI_EVENT_WAVEFORM`, 39). `ps_ui_media_tags` reads a file's tags as one
  0x1F-separated record, `ps_ui_media_artwork` writes its embedded picture, and `ps_ui_media_scan` walks a folder in the
  background (`PS_UI_EVENT_MEDIA_FOUND` 40 per file, `PS_UI_EVENT_MEDIA_DONE` 41).
- **HTTP (`PS_UI_FEATURE_HTTP`, 10).** `ps_ui_http_get`, `ps_ui_http_post`, `ps_ui_http_put` and `ps_ui_http_download` run on
  NSURLSession and end with `PS_UI_EVENT_HTTP` (42: status, body or path), so a program talks to a web service (Plex,
  Jellyfin) without blocking its loop. The status is 0 when nothing answered; `ps_ui_http_set_timeout` sets how long the requests started after it
  wait (30 seconds at first), so a first question to a server that may not be there can give up sooner. A program
  that signs its user in to a service does it in the browser (`ps_ui_open_url`) and asks the service for the outcome,
  so no password comes near it; `ps_ui_new_uuid` gives it a name of its own for the service to know it by.
- **Headless.** `runtime/ui/src/headless/NativeUiHeadlessCanvas.cpp` keeps each frame as commands and writes it as SVG.
  `PS_UI_CANVAS_SCRIPT` plays a session against the first canvas (`tick:N`, `down:X:Y[:CLICKS[:MODIFIERS[:BUTTON]]]`, `move:X:Y[:BUTTON]`,
  `wheel:DY:X:Y`, `key:K`, `size:W:H`, `ended`, `snap:NAME`, `quit`) and `PS_UI_CANVAS_SNAPSHOTS` names the folder `snap` writes
  to, so a compiled program's frames can be looked at on a machine without a screen. With a design size, `size:W:H` with
  another width scales the canvas and with the same width changes its height in units; pointer positions of the script
  are points of the window, as a user's are, and the SVG's `viewBox` is in units. Time is the delivered timer events, so
  the frames are the same on every run. Tags come from `<file>.tags` sidecars, image accents from `<image>.accent`, HTTP
  answers from the files of `PS_UI_HTTP_FIXTURES` (a POST is answered as a GET of its address), and `ps_ui_new_uuid`
  counts. A program with a second window is scripted too: `command:ID` is a menu
  command, `canvas:N` turns the script (and `snap`) to the Nth canvas, `field:N:TEXT`, `submit:N` and `focus:N` type
  into, press Return in and give the keyboard to the Nth field placed on it (a frame shows the fields' text, dots for a
  secure one, and the caret of the focused one), and `status:N` is the status of the requests no fixture answers from
  there on (404 at first, 0 for no answer), so a program's handling of a server that is away or refuses can be drawn.
- **Not yet.** A canvas on Windows or Linux backends, controls other than text fields on a canvas, drag and drop from
  other apps onto a canvas, waveforms of remote streams, and gapless playback.
