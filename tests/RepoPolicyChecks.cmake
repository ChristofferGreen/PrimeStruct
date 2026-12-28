add_test(
  NAME PrimeStruct_include_layers
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_include_layers.py
          --root ${CMAKE_SOURCE_DIR}
          --allowlist ${CMAKE_SOURCE_DIR}/scripts/checks/include_layer_allowlist.txt
)
set_tests_properties(PrimeStruct_include_layers PROPERTIES TIMEOUT 60)

# The lowerer helper headers live once under compiler/ir/lowerer; this fails if a
# second copy of one appears (the old hand-kept mirrors caused an ODR bug).
add_test(
  NAME PrimeStruct_testing_mirror_structs
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_testing_mirror_structs.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_testing_mirror_structs PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_test_suite_naming
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_test_suite_naming.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_test_suite_naming PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_vector_surface_traces
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_vector_surface_traces.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_vector_surface_traces PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_vector_surface_trace_checker_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_vector_surface_traces.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_vector_surface_trace_checker_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_migrate_compile_run_cases_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_migrate_compile_run_cases.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_migrate_compile_run_cases_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_adapter_traces
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_map_adapter_traces.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_map_adapter_traces PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_adapter_trace_checker_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_adapter_traces.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_map_adapter_trace_checker_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_semantic_map_wrapper_traces
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_semantic_map_wrapper_traces.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_semantic_map_wrapper_traces PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_semantic_map_wrapper_trace_checker_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_map_wrapper_traces.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_semantic_map_wrapper_trace_checker_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_backing_traces
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_map_backing_traces.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_map_backing_traces PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_backing_trace_checker_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_backing_traces.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_map_backing_trace_checker_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_vector_compiler_knowledge_zero_audit
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_map_vector_compiler_knowledge.py
          --root ${CMAKE_SOURCE_DIR}
          --enforce-zero
)
set_tests_properties(PrimeStruct_map_vector_compiler_knowledge_zero_audit PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_vector_compiler_knowledge_zero_audit_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_vector_compiler_knowledge.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_map_vector_compiler_knowledge_zero_audit_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_surface_strict_audit
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_map_surface_strict_audit.py
          --root ${CMAKE_SOURCE_DIR}
          --enforce-zero
)
set_tests_properties(PrimeStruct_map_surface_strict_audit PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_map_surface_strict_audit_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_surface_strict_audit.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_map_surface_strict_audit_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_soa_surface_trace_zero_audit
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_soa_surface_trace_inventory.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_soa_surface_trace_zero_audit PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_soa_surface_trace_zero_audit_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_soa_surface_trace_inventory.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_soa_surface_trace_zero_audit_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_collection_helper_literals
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_collection_helper_literals.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_collection_helper_literals PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_collection_helper_literals_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_collection_helper_literals.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_collection_helper_literals_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_collection_audit_exemption_count_ratchet
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_collection_audit_exemption_count.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_collection_audit_exemption_count_ratchet PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_collection_audit_exemption_count_ratchet_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_collection_audit_exemption_count.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_collection_audit_exemption_count_ratchet_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_benchmark_report_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_benchmark_report.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_benchmark_report_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_perf_regression_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_perf_regression.py
          --self-test
)
set_tests_properties(PrimeStruct_perf_regression_self_test PROPERTIES TIMEOUT 60)

# The load generator of benchmarks/http: its exit codes and messages only. Nothing in the gate measures time or
# throughput; the measurements are made by hand (benchmarks/http/README.md).
add_test(
  NAME PrimeStruct_http_load_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_http_load.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_http_load_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_graph_budget_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_graph_budget.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_graph_budget_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_include_layers_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_include_layers.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_include_layers_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_semantic_memory_budget_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_memory_budget.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_semantic_memory_budget_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_semantic_memory_phase_one_success_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_memory_phase_one_success.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_semantic_memory_phase_one_success_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_semantic_memory_trend_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_memory_trend.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_semantic_memory_trend_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_test_duration_budget_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_test_duration_budget.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_test_duration_budget_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_test_suite_naming_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_test_suite_naming.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_test_suite_naming_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_testing_mirror_structs_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_testing_mirror_structs.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_testing_mirror_structs_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_callback_alias_count
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_callback_alias_count.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_callback_alias_count PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_callback_alias_count_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_callback_alias_count.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_callback_alias_count_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_check_format_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_format.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_check_format_self_test PROPERTIES TIMEOUT 120)

add_test(
  NAME PrimeStruct_no_direct_stdio_audit
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_no_direct_stdio.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_no_direct_stdio_audit PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_no_direct_stdio_audit_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_no_direct_stdio.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_no_direct_stdio_audit_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_new_collection_zero_cpp_gate_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_new_collection_zero_cpp.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_new_collection_zero_cpp_gate_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_architecture_health_dashboard_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_architecture_health_dashboard.py
          --repo-root ${CMAKE_SOURCE_DIR}
          --scratch-dir ${CMAKE_BINARY_DIR}/architecture_health_dashboard_self_test
)
set_tests_properties(PrimeStruct_architecture_health_dashboard_self_test PROPERTIES TIMEOUT 60)

add_custom_target(
  primestruct_graph_budget_check
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_graph_budget.py
          --primec $<TARGET_FILE:primec>
          --repo-root ${CMAKE_SOURCE_DIR}
          --baseline ${CMAKE_SOURCE_DIR}/benchmarks/type_graph_budget_baseline.json
  DEPENDS primec
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Checking type-graph budget thresholds"
  VERBATIM
)

add_test(
  NAME PrimeStruct_graph_budget
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_graph_budget.py
          --primec $<TARGET_FILE:primec>
          --repo-root ${CMAKE_SOURCE_DIR}
          --baseline ${CMAKE_SOURCE_DIR}/benchmarks/type_graph_budget_baseline.json
)
set_tests_properties(PrimeStruct_graph_budget PROPERTIES TIMEOUT 120 LABELS "parallel-safe")

set(PRIMESTRUCT_SEMANTIC_MEMORY_POLICY
    ${CMAKE_SOURCE_DIR}/benchmarks/semantic_memory_budget_policy.json)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(PRIMESTRUCT_SEMANTIC_MEMORY_POLICY
      ${CMAKE_SOURCE_DIR}/benchmarks/semantic_memory_budget_policy_debug.json)
endif()

add_custom_target(
  primestruct_semantic_memory_benchmark
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/dev/semantic_memory_ci_artifacts.py
          --mode benchmark
          --skip-budget-check-in-benchmark
          --run-label semantic_memory_benchmark
          --primec $<TARGET_FILE:primec>
          --repo-root ${CMAKE_SOURCE_DIR}
          --runs 3
          --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
          --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
          --history-limit 2
          --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
          --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
          --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_trend_report.json
          --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
  DEPENDS primec
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Running semantic memory benchmark artifact collection"
  VERBATIM
)

add_test(
  NAME PrimeStruct_semantic_memory_benchmark
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/dev/semantic_memory_ci_artifacts.py
          --mode benchmark
          --skip-budget-check-in-benchmark
          --run-label semantic_memory_benchmark
          --primec $<TARGET_FILE:primec>
          --repo-root ${CMAKE_SOURCE_DIR}
          --runs 3
          --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
          --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
          --history-limit 2
          --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
          --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
          --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_trend_report.json
          --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
)
set_tests_properties(
  PrimeStruct_semantic_memory_benchmark
  PROPERTIES
    RUN_SERIAL TRUE
    TIMEOUT 1800)

add_custom_target(
  primestruct_semantic_memory_definition_worker_parity
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/dev/semantic_memory_ci_artifacts.py
          --mode benchmark
          --skip-budget-check-in-benchmark
          --run-label semantic_memory_definition_worker_parity
          --primec $<TARGET_FILE:primec>
          --repo-root ${CMAKE_SOURCE_DIR}
          --runs 3
          --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
          --benchmark-definition-validation-workers both
          --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_history
          --history-limit 2
          --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_report.json
          --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_budget_check_report.json
          --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_trend_report.json
          --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_artifacts
  DEPENDS primec
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Running semantic memory definition-worker parity artifact collection"
  VERBATIM
)

# The parity check compares deterministic output between worker counts, so a
# single run is enough (TODO-5379); the custom target above keeps 3 runs for
# benchmark-quality medians.
add_test(
  NAME PrimeStruct_semantic_memory_definition_worker_parity
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/dev/semantic_memory_ci_artifacts.py
          --mode benchmark
          --skip-budget-check-in-benchmark
          --run-label semantic_memory_definition_worker_parity
          --primec $<TARGET_FILE:primec>
          --repo-root ${CMAKE_SOURCE_DIR}
          --runs 1
          --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
          --benchmark-definition-validation-workers both
          --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_history
          --history-limit 2
          --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_report.json
          --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_budget_check_report.json
          --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_trend_report.json
          --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_artifacts
)
set_tests_properties(
  PrimeStruct_semantic_memory_definition_worker_parity
  PROPERTIES
    RUN_SERIAL TRUE
    TIMEOUT 1800)

add_custom_target(
  primestruct_semantic_memory_trend_check
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/dev/semantic_memory_ci_artifacts.py
          --mode trend
          --run-label semantic_memory_trend
          --primec $<TARGET_FILE:primec>
          --runs 3
          --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
          --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
          --history-limit 2
          --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
          --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
          --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
          --repo-root ${CMAKE_SOURCE_DIR}
  DEPENDS primec primestruct_semantic_memory_benchmark
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Checking semantic memory sustained trend policy with artifact capture"
  VERBATIM
)

add_test(
  NAME PrimeStruct_semantic_memory_trend
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/dev/semantic_memory_ci_artifacts.py
          --mode trend
          --run-label semantic_memory_trend
          --primec $<TARGET_FILE:primec>
          --runs 3
          --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
          --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
          --history-limit 2
          --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
          --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
          --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(
  PrimeStruct_semantic_memory_trend
  PROPERTIES DEPENDS PrimeStruct_semantic_memory_benchmark TIMEOUT 600)


# TODO-5366 / TODO-5367: finished-TODO index and failing-tests registry hygiene.
add_test(
  NAME PrimeStruct_todo_finished_index
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/dev/archive_todo_finished.py
          --root ${CMAKE_SOURCE_DIR} --check
)
set_tests_properties(PrimeStruct_todo_finished_index PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_todo_finished_index_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_archive_todo_finished.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_todo_finished_index_self_test PROPERTIES TIMEOUT 60)
# TODO-6380: a stopped ctest run must not publish the previous run's failures (cmake/ResetCTestLogs.cmake).
add_custom_target(primestruct_reset_ctest_logs ALL
  COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/ResetCTestLogs.cmake
  COMMENT "Removing the previous ctest run's logs"
  VERBATIM)
add_test(
  NAME PrimeStruct_ctest_scratch_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_ctest_scratch.py
          --repo-root ${CMAKE_SOURCE_DIR} --ctest ${CMAKE_CTEST_COMMAND}
)
set_tests_properties(PrimeStruct_ctest_scratch_self_test PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_failing_tests_doc
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_failing_tests_doc.py
          --build-dir ${CMAKE_BINARY_DIR} --root ${CMAKE_SOURCE_DIR} --ctest ${CMAKE_CTEST_COMMAND}
)
set_tests_properties(PrimeStruct_failing_tests_doc PROPERTIES TIMEOUT 120)
add_test(
  NAME PrimeStruct_failing_tests_doc_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_failing_tests_doc.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_failing_tests_doc_self_test PROPERTIES TIMEOUT 60)

# TODO-5364: every VM string lookup goes through resolveVmString.
add_test(
  NAME PrimeStruct_vm_string_lookups
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_vm_string_lookups.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_vm_string_lookups PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_vm_string_lookups_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_vm_string_lookups.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_vm_string_lookups_self_test PROPERTIES TIMEOUT 60)
# TODO-5361: one table row per IR opcode.
add_test(
  NAME PrimeStruct_ir_opcode_table
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_ir_opcode_table.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_ir_opcode_table PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_ir_opcode_table_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_ir_opcode_table.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_ir_opcode_table_self_test PROPERTIES TIMEOUT 60)
# TODO-5353: compiler/sema/src files stay under 1200 lines (allowlist only shrinks).
add_test(
  NAME PrimeStruct_source_file_sizes
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_source_file_sizes.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_source_file_sizes PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_source_file_sizes_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_source_file_sizes.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_source_file_sizes_self_test PROPERTIES TIMEOUT 60)

# primec and the embedding library never link libclang or LLVM; only tools/bindgen does (primec-bindgen).
add_test(
  NAME PrimeStruct_bindgen_isolation
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_bindgen_isolation.py
)
set_tests_properties(PrimeStruct_bindgen_isolation PROPERTIES TIMEOUT 60)

# The machine code of the native runtime (compiler/backends/native/src/NativeRuntimeBlobData.h) matches the C sources
# it is generated from.
add_test(
  NAME PrimeStruct_native_runtime_blob
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_native_runtime_blob.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_native_runtime_blob PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_native_runtime_blob_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_native_runtime_blob.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_native_runtime_blob_self_test PROPERTIES TIMEOUT 60)

# TODO-6469: the StepByStep word pictures (apps/hsk1_tutor/course/images/*.svg) are small inert SVG files that
# the vocabulary names, and their contact sheet is current.
add_test(
  NAME PrimeStruct_hsk1_images
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/apps/hsk1_tutor/scripts/check_hsk1_images.py
)
set_tests_properties(PrimeStruct_hsk1_images PROPERTIES TIMEOUT 60)
# The StepByStep course data (apps/hsk1_tutor/course/*.json): every file parses, ids are unique and references
# resolve. It replaced the VM check programs on 2026-12-04 (owner's decision: fast JSON checks only).
add_test(
  NAME PrimeStruct_hsk1_course
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/apps/hsk1_tutor/scripts/check_hsk1_course.py)
set_tests_properties(PrimeStruct_hsk1_course PROPERTIES TIMEOUT 60)
# TODO-6995, TODO-6998, TODO-7018: the compiled StepByStep checks. One entry builds engine_check_native (primec
# --emit=optcpp and clang++ -O0, about a minute alone; a stamp of the inputs skips an unchanged build, and clang++ is
# skipped while the emitted C++ is unchanged), the others run it: the app's own course rules on broken copies of the
# course (where check_hsk1_course.py must agree), and the course rules and engine checks on the shipped course. The
# scripts beat before each command and while it uses CPU (scripts/hsk1_watched.py).
set(PRIMESTRUCT_HSK1_NATIVE_DIR ${CMAKE_BINARY_DIR}/.primec_test_scratch/hsk1_native)
foreach(primestructHsk1Action build course engine)
  if(primestructHsk1Action STREQUAL "build")
    set(primestructHsk1Timeout 1800)
  else()
    set(primestructHsk1Timeout 600)
  endif()
  primestructWatchedCommand(testCommand ${primestructHsk1Timeout} ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/apps/hsk1_tutor/scripts/check_hsk1_native.py
            --primec $<TARGET_FILE:primec> --build-dir ${PRIMESTRUCT_HSK1_NATIVE_DIR} ${primestructHsk1Action})
  add_test(NAME PrimeStruct_hsk1_native_${primestructHsk1Action} COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_hsk1_native_${primestructHsk1Action} PROPERTIES TIMEOUT ${primestructHsk1Timeout})
endforeach()
set_tests_properties(PrimeStruct_hsk1_native_build PROPERTIES FIXTURES_SETUP hsk1_native)
set_tests_properties(PrimeStruct_hsk1_native_course PrimeStruct_hsk1_native_engine PROPERTIES FIXTURES_REQUIRED hsk1_native)
# TODO-6999: builds the StepByStep app (main.prime, optcpp and clang++ -O0, stamped as above), starts it on a free loopback port with a scratch DATA_DIR and checks its core routes, then stops it.
primestructWatchedCommand(testCommand 1800 ${Python3_EXECUTABLE}
          ${CMAKE_SOURCE_DIR}/apps/hsk1_tutor/scripts/check_hsk1_routes.py
          --primec $<TARGET_FILE:primec> --build-dir ${CMAKE_BINARY_DIR}/.primec_test_scratch/hsk1_routes)
add_test(NAME PrimeStruct_hsk1_routes COMMAND ${testCommand})
set_tests_properties(PrimeStruct_hsk1_routes PROPERTIES TIMEOUT 1800)

# TODO-5368: docs/PrimeStruct.md is an index of docs/spec/*.md parts.
add_test(
  NAME PrimeStruct_spec_docs
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_spec_docs.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_spec_docs PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_spec_docs_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_spec_docs.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_spec_docs_self_test PROPERTIES TIMEOUT 60)

# Compiler-backed API reference integrity (docs/api/README.md, docs/api/std/*.md, cpp-embed.md, viewer, Doxyfile).
add_test(
  NAME PrimeStruct_api_docs
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_api_docs.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_api_docs PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_api_docs_unit
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_api_docs.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_api_docs_unit PROPERTIES TIMEOUT 60)

# The tracked stdlib symbol manifests must equal what the generator writes.
add_test(
  NAME PrimeStruct_stdlib_manifests_fresh
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_stdlib_manifests.py
          --root ${CMAKE_SOURCE_DIR}
          --generator $<TARGET_FILE:generate_stdlib_manifest>
          --scratch ${CMAKE_BINARY_DIR}
)
set_tests_properties(PrimeStruct_stdlib_manifests_fresh PROPERTIES TIMEOUT 60)

# TODO-5374: string-tagged collection family comparisons may only shrink.
add_test(
  NAME PrimeStruct_collection_family_compares
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_collection_family_compares.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_collection_family_compares PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_collection_family_compares_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_collection_family_compares.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_collection_family_compares_self_test PROPERTIES TIMEOUT 60)

# The raise lint skips the files docs/guides/CodeExamples.md classes as bridge or substrate code: the list in the lint equals the document's.
add_test(
  NAME PrimeStruct_raise_lint_exemptions
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_raise_lint_exemptions.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_raise_lint_exemptions PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_raise_lint_exemptions_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_raise_lint_exemptions.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_raise_lint_exemptions_self_test PROPERTIES TIMEOUT 60)

# TODO-5396: TODO-id citations in production comments must resolve.
add_test(
  NAME PrimeStruct_todo_references
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_todo_references.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_todo_references PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_todo_references_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_todo_references.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_todo_references_self_test PROPERTIES TIMEOUT 60)

# TODO-7340: a live doc may only cite scripts/ paths that exist.
add_test(
  NAME PrimeStruct_doc_script_paths
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_doc_script_paths.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_doc_script_paths PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_doc_script_paths_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_doc_script_paths.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_doc_script_paths_self_test PROPERTIES TIMEOUT 60)

# The test watchdog wrapper (docs/guides/TestWatchdog.md) has fixture tests that drive fake children with an injected clock.
add_test(
  NAME PrimeStruct_test_watchdog_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_test_watchdog.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_test_watchdog_self_test PROPERTIES TIMEOUT 120)

# TODO-5418: refactor helpers and the finish-TODO flow have fixture tests.
add_test(
  NAME PrimeStruct_finish_todo_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_finish_todo.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_finish_todo_self_test PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_refactor_tools_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_refactor_tools.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_refactor_tools_self_test PROPERTIES TIMEOUT 60)

# TODO-5354: guard CTest registration of the doctest binaries and keep the
# generated test inventory current.
add_test(
  NAME PrimeStruct_test_registration
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_test_registration.py
          --build-dir ${CMAKE_BINARY_DIR} --root ${CMAKE_SOURCE_DIR} --ctest ${CMAKE_CTEST_COMMAND}
)
set_tests_properties(PrimeStruct_test_registration PROPERTIES TIMEOUT 300)
add_test(
  NAME PrimeStruct_test_registration_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_test_registration.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_test_registration_self_test PROPERTIES TIMEOUT 60)
# TODO-5355: dump comparisons must normalize wall-clock values.
add_test(
  NAME PrimeStruct_dump_comparison_audit
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_dump_comparisons.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_dump_comparison_audit PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_dump_comparison_audit_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_dump_comparisons.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_dump_comparison_audit_self_test PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_test_inventory
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/codegen/generate_test_inventory.py
          --root ${CMAKE_SOURCE_DIR} --check
)
set_tests_properties(PrimeStruct_test_inventory PROPERTIES TIMEOUT 60)

# TODO-6870: no generated scratch artifacts (primec_tests/, *.psir, .DS_Store, ...) are tracked by git.
add_test(
  NAME PrimeStruct_repo_hygiene
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_repo_hygiene.py
          --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_repo_hygiene PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_repo_hygiene_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_repo_hygiene.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_repo_hygiene_self_test PROPERTIES TIMEOUT 60)

add_test(
  NAME PrimeStruct_architecture_layers_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_architecture_layers.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_architecture_layers_self_test PROPERTIES TIMEOUT 120)
