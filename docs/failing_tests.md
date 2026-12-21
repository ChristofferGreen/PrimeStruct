# Failing Tests

Live registry of test cases that fail on the most recent gate. Historical
triage notes live in `docs/roadmap/todo_archive/failing_tests_history.md`.

## Workflow

1. Run the release validation path first (`./scripts/compile.sh --release`).
2. `scripts/compile.sh` refreshes the managed block below after full runs.
3. Add every failing case under "Open Failures" before starting new work:
   one bullet per case, ``- `<exact ctest name>`: <location, command, note>``.
4. Fix the smallest reproducible failure first; rerun the smallest relevant
   release-mode doctest case, then the full gate.
5. Delete the bullet once the fix is verified. CTest
   (`PrimeStruct_failing_tests_doc`) fails if a listed case currently passes,
   so a stale entry cannot linger.

Aborted runs: when `ctest` is stopped before it ends (a signal, a full disk), it writes no `LastTestsFailed.log`.
The build removes the previous run's logs (`cmake/ResetCTestLogs.cmake`) so the block below then says that no failure
entries were found. Never commit the block of an aborted run; restore the file with `git checkout`, because
`PrimeStruct_failing_tests_doc` fails on a block with more than 25 entries.

## Open Failures

None.

## Current Failures

<!-- compile.sh:failing-tests:start -->
- Last updated: `2026-12-21T12:00:00Z`
- Build type: `Release`
- Build dir: `build-release`
- Command: `ctest --test-dir build-release --output-on-failure --parallel 16`
- Result: `ctest` failed with status `8`.
- Failing CTest cases (none involve the borrow checker; checked on the rebased tree of 2026-12-21):
  - `89`: `PrimeStruct_cpp_foreign_calls_27_28` (the C++ compiler's wording for a conflicting header declaration)
  - `383`: `PrimeStruct_native_ui_appkit_smoke_files` (the `.prime` type is missing from the Make Default content types)
  - `401`..`404`: `PrimeStruct_native_ui_compiled_app_hello`, `_handlers`, `_preview_pane`, `_editor_build` (`_CACurrentMediaTime` undefined in `NativeUiAppKitCanvas.mm`: QuartzCore is not linked)
  - `3677`, `3678`: `PrimeStruct_source_file_sizes`, `PrimeStruct_source_file_sizes_self_test` (`NativeUi.h`, `NativeUiAppKitCanvas.mm`, `NativeUiHeadlessCanvas.cpp`, `NativeUiHeadlessState.h` exceed 1200 lines)
<!-- compile.sh:failing-tests:end -->
