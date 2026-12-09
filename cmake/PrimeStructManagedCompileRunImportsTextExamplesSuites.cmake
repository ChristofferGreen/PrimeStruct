list(APPEND PrimeStructManagedCompileRunSuites
  primestruct.compile.run.imports
  primestruct.compile.run.text_filters
  primestruct.compile.run.bindings
  primestruct.compile.run.examples
  primestruct.compile.run.math_conformance
)

addPrimeStructManagedDoctestSuite("primestruct.compile.run.imports"
                                  TIMEOUT 300
                                  SHARD_PREFIX "versioned_import_resolution"
                                  SOURCE_FILE "*test_compile_run_imports_versions.cpp"
                                  TOTAL_CASES 14
                                  CASES_PER_SHARD 1)
# TODO-5354: the archive-import cases live in a header included by the
# versions file, so the *_versions.cpp SOURCE_FILE glob never matched them.
addPrimeStructManagedDoctestSuite("primestruct.compile.run.imports"
                                  TIMEOUT 300
                                  SHARD_PREFIX "versioned_archive_imports"
                                  SOURCE_FILE "*test_compile_run_imports_versions_archive.h"
                                  TOTAL_CASES 8
                                  CASES_PER_SHARD 2)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.imports"
                                  TIMEOUT 300
                                  SHARD_PREFIX "block_and_operator_rewrites"
                                  SOURCE_FILE "*test_compile_run_imports_blocks.cpp"
                                  TOTAL_CASES 26
                                  CASES_PER_SHARD 1)
# The map conformance shards (roughly 83-132) compile and run real programs on
# vm/native/exe; a 2-case shard takes up to ~30s alone and doubles under
# full-suite load, so allow 120s.
addPrimeStructManagedDoctestSuite("primestruct.compile.run.imports"
                                  TIMEOUT 300
                                  SHARD_PREFIX "operations_and_collections"
                                  SOURCE_FILE "*test_compile_run_imports_operations.cpp"
                                  TOTAL_CASES 58
                                  CASES_PER_SHARD 2)
# Cases 29 to 32 and 67 to 70 took 61 to 127 s per pair in a loaded gate, so they are single-case shards.
foreach(importsPart2Range "1;28;2" "29;32;1" "33;66;2" "67;70;1" "71;131;2")
  list(GET importsPart2Range 0 importsPart2First)
  list(GET importsPart2Range 1 importsPart2Last)
  list(GET importsPart2Range 2 importsPart2PerShard)
  addPrimeStructManagedDoctestSuite("primestruct.compile.run.imports"
                                    TIMEOUT 300
                                    SHARD_PREFIX "operations_and_collections_part2"
                                    SOURCE_FILE "*test_compile_run_imports_operations_part2.cpp"
                                    RANGE_FIRST ${importsPart2First}
                                    RANGE_LAST ${importsPart2Last}
                                    CASES_PER_SHARD ${importsPart2PerShard})
endforeach()

addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "flag_and_transform_basics"
                                  SOURCE_FILE "*test_compile_run_text_filters_core_lists.cpp"
                                  TOTAL_CASES 27
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "semantic_transform_rules"
                                  SOURCE_FILE "*test_compile_run_text_filters_semantic_rules.cpp"
                                  TOTAL_CASES 25)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "text_transform_rules"
                                  SOURCE_FILE "*test_compile_run_text_filters_text_rules.cpp"
                                  TOTAL_CASES 32
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "misc_language_and_diagnostics_basics"
                                  SOURCE_FILE "*test_compile_run_text_filters_misc.cpp"
                                  RANGE_FIRST 1
                                  RANGE_LAST 18
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "misc_language_and_diagnostics_extended"
                                  SOURCE_FILE "*test_compile_run_text_filters_misc.cpp"
                                  RANGE_FIRST 19
                                  RANGE_LAST 30
                                  CASES_PER_SHARD 2)

# These text_filters files were compiled into the compile-run binary but never
# registered with CTest, so their cases silently stopped running. Keep one
# registration per file family; TOTAL_CASES must match the file's case count.
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "dumps"
                                  SOURCE_FILE "*test_compile_run_text_filters_dumps.cpp"
                                  TOTAL_CASES 27
                                  CASES_PER_SHARD 10)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "dumps_part2"
                                  SOURCE_FILE "*test_compile_run_text_filters_dumps_part2.cpp"
                                  TOTAL_CASES 41
                                  CASES_PER_SHARD 10)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "allow_effects"
                                  SOURCE_FILE "*test_compile_run_text_filters_allow_effects.cpp"
                                  TOTAL_CASES 11
                                  CASES_PER_SHARD 5)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "allow_import"
                                  SOURCE_FILE "*test_compile_run_text_filters_allow_import.cpp"
                                  TOTAL_CASES 10
                                  CASES_PER_SHARD 5)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "emit_deps"
                                  SOURCE_FILE "*test_compile_run_text_filters_emit_deps.cpp"
                                  TOTAL_CASES 7
                                  CASES_PER_SHARD 5)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "emit_interface"
                                  SOURCE_FILE "*test_compile_run_text_filters_emit_interface.cpp"
                                  TOTAL_CASES 14
                                  CASES_PER_SHARD 4)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "emit_outline"
                                  SOURCE_FILE "*test_compile_run_text_filters_emit_outline.cpp"
                                  TOTAL_CASES 18
                                  CASES_PER_SHARD 4)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "library_consume"
                                  SOURCE_FILE "*test_compile_run_text_filters_library_consume.cpp"
                                  TOTAL_CASES 11
                                  CASES_PER_SHARD 2)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "library_link"
                                  SOURCE_FILE "*test_compile_run_text_filters_library_link.cpp"
                                  TOTAL_CASES 19
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "library_uses"
                                  SOURCE_FILE "*test_compile_run_text_filters_library_uses.cpp"
                                  TOTAL_CASES 7
                                  CASES_PER_SHARD 2)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "library_corpus"
                                  SOURCE_FILE "*test_compile_run_text_filters_library_corpus.cpp"
                                  TOTAL_CASES 38
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "library_stdlib"
                                  SOURCE_FILE "*test_compile_run_text_filters_library_stdlib.cpp"
                                  TOTAL_CASES 14
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "emit_lib"
                                  SOURCE_FILE "*test_compile_run_text_filters_emit_lib.cpp"
                                  TOTAL_CASES 7
                                  CASES_PER_SHARD 2)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "profile"
                                  SOURCE_FILE "*test_compile_run_text_filters_profile.cpp"
                                  TOTAL_CASES 8
                                  CASES_PER_SHARD 4)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "namespace_definitions"
                                  SOURCE_FILE "*test_compile_run_text_filters_namespace_definitions.cpp"
                                  TOTAL_CASES 14
                                  CASES_PER_SHARD 7)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "summary_transform"
                                  SOURCE_FILE "*test_compile_run_text_filters_summary_transform.cpp"
                                  TOTAL_CASES 9
                                  CASES_PER_SHARD 5)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "runtime_if"
                                  SOURCE_FILE "*test_compile_run_text_filters_runtime_if.cpp"
                                  TOTAL_CASES 19
                                  CASES_PER_SHARD 10)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.text_filters"
                                  TIMEOUT 300
                                  SHARD_PREFIX "diagnostics"
                                  SOURCE_FILE "*test_compile_run_text_filters_diagnostics_*.cpp"
                                  TOTAL_CASES 253
                                  CASES_PER_SHARD 25)

# TODO-4711: reverted to the original 900s -
# test_compile_run_bindings_and_examples.cpp uses the same
# .primec_test_cache/ content-addressed native-compile cache as
# primestruct.compile.run.emitters.cpp (see that suite's own note in
# cmake/PrimeStructManagedCompileRunEmittersNativeCoreSuites.cmake for
# the full explanation) - this leaf's real-time measurement reflected a
# warm cache from earlier manual runs in the same session, not a
# representative cold-cache cost.
addPrimeStructManagedDoctestSuite("primestruct.compile.run.bindings"
                                  TIMEOUT 900
                                  SHARD_PREFIX "bindings"
                                  TOTAL_CASES 11
                                  CASES_PER_SHARD 1)

addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "examples_ir_and_spinning_cube"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 1
                                  RANGE_LAST 26
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "spinning_cube_demo_script"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 27
                                  RANGE_LAST 30
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "spinning_cube_argument_validation"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 31
                                  RANGE_LAST 46
                                  CASES_PER_SHARD 5)
# Cases 47-51 together took 20-28s against the 30s ceiling and timed out under
# full-suite load, so run them one per shard. Case 48 alone takes ~15s and is
# scheduled first, when machine load peaks, so it doubles; allow 120s.
addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "spinning_cube_argument_validation"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 47
                                  RANGE_LAST 51
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "native_window_launcher_and_preflight"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 52
                                  RANGE_LAST 67
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "metal_pipeline_and_borrow_checker"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 68
                                  RANGE_LAST 74
                                  CASES_PER_SHARD 1)
# TODO-4711: measured ~32s real worst case for this shard; 120s = ~4x margin,
# still above the 30s ceiling (see TODO-4710/TODO-5230 for the per-compile
# subprocess-cost root cause this depends on).
addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "language_level_examples"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 75
                                  RANGE_LAST 80
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.examples"
                                  TIMEOUT 300
                                  SHARD_PREFIX "metal_pipeline_and_borrow_checker"
                                  SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                  RANGE_FIRST 81
                                  RANGE_LAST 82
                                  CASES_PER_SHARD 1)

addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "harness_and_docs"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 1
                                  RANGE_LAST 4)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "scalar_basics"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 5
                                  RANGE_LAST 8
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "trig_quadrant_axes"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 9
                                  RANGE_LAST 9)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "trig_quadrant_symmetries"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 10
                                  RANGE_LAST 10)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "trig_quadrant_range_reduction"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 11
                                  RANGE_LAST 11)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_parser_helpers"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 12
                                  RANGE_LAST 13)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "trig_basics"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 14
                                  RANGE_LAST 14)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "inverse_trig_and_atan2"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 15
                                  RANGE_LAST 15)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "hyperbolic"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 16
                                  RANGE_LAST 16)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "inverse_hyperbolic"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 17
                                  RANGE_LAST 17)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "exp_and_log"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 18
                                  RANGE_LAST 18)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "exp_log_domains"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 19
                                  RANGE_LAST 19)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float64_basics"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 20
                                  RANGE_LAST 20)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float64_inverse_trig_logs"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 21
                                  RANGE_LAST 21)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float64_hyperbolic"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 22
                                  RANGE_LAST 22)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float64_grids"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 23
                                  RANGE_LAST 23)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float64_rounding"
                                  SOURCE_FILE "*test_compile_run_math_conformance.cpp"
                                  RANGE_FIRST 24
                                  RANGE_LAST 24)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "roots_rounding_and_misc_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 1
                                  RANGE_LAST 3
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "stress_grid_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 4
                                  RANGE_LAST 4)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_baseline_trigonometric_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 5
                                  RANGE_LAST 5)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_baseline_transcendental_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 6
                                  RANGE_LAST 6)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_baseline_composition_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 7
                                  RANGE_LAST 7)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_grid_sin_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 8
                                  RANGE_LAST 8)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_grid_cos_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 9
                                  RANGE_LAST 9)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_grid_exp_log_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 10
                                  RANGE_LAST 10)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "float_grid_hypot_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 11
                                  RANGE_LAST 11)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "native_approximation_limits_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 12
                                  RANGE_LAST 12)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "heavy_trig_workload_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 13
                                  RANGE_LAST 13)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "heavy_exp_log_workload_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 14
                                  RANGE_LAST 14)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "array_dense_and_deterministic_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 15
                                  RANGE_LAST 17
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "deterministic_and_conversions_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 18
                                  RANGE_LAST 20
                                  CASES_PER_SHARD 1)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.math_conformance"
                                  TIMEOUT 300
                                  LABEL "math-conformance"
                                  SHARD_PREFIX "policy_and_edge_cases_part2"
                                  SOURCE_FILE "*test_compile_run_math_conformance_part2.cpp"
                                  RANGE_FIRST 21
                                  RANGE_LAST 23
                                  CASES_PER_SHARD 1)
