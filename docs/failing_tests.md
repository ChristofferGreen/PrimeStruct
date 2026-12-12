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
- Last updated: `2026-12-12T12:09:59Z`
- Build type: `Release`
- Build dir: `build-release`
- Command: `ctest --test-dir build-release --output-on-failure --parallel 22`
- Result: `ctest` failed with status `8`.
- Failing CTest cases:
  - `181`: `PrimeStruct_file_listing_optexe`
  - `190`: `PrimeStruct_build_graph_optcpp`
  - `1423`: `PrimeStruct_primestruct_compile_run_vm_outputs_ir_and_output_modes_emitters_23_32_32_32`
  - `2273`: `PrimeStruct_primestruct_ir_pipeline_backends_cpp_vm`
  - `2466`: `PrimeStruct_primestruct_ir_optexe_tasks_7_8`
  - `2469`: `PrimeStruct_primestruct_ir_optexe_tasks_13_14`
<!-- compile.sh:failing-tests:end -->
