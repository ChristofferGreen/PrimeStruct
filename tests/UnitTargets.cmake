# This source-lock test is intentionally large and does not benefit from
# Release optimization; keeping it at O0 avoids long optimizer stalls.
if(MSVC)
  set(PrimeStructStdlibMapOwnershipCompileOptions /Od)
else()
  set(PrimeStructStdlibMapOwnershipCompileOptions -O0)
endif()
set_source_files_properties(
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_map_surface_registry_and_template_monomorph.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_expr_method_and_collection_dispatch_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_collection_access_and_emitter_lowering.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_ir_lowerer_inline_dispatch_and_result_helpers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_experimental_map_production_traces.cpp
  PROPERTIES COMPILE_OPTIONS "${PrimeStructStdlibMapOwnershipCompileOptions}"
)

add_executable(PrimeStruct_misc_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/import_resolver/test_import_resolver.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/import_resolver/test_import_resolver_versions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/import_resolver/test_import_errors.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/import_resolver/test_import_multiple.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_map_surface_registry_and_template_monomorph.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_expr_method_and_collection_dispatch_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_collection_access_and_emitter_lowering.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_ir_lowerer_inline_dispatch_and_result_helpers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_stdlib_map_ownership_experimental_map_production_traces.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ast/test_ast_ir_dump.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ast/test_ast_ir_dump_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ast/test_ast_ir_dump_namespace.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ast/test_printers_manual.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ast/test_ir_printer.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_scene_bgra8_renderer.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/manual/test_semantics_manual.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_lexer.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_diagnostics_codes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_dump_normalization.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_options_optimization.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_support_stdlib_collection_struct_annotation_detection.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/support/test_compile_arena.cpp
)
target_include_directories(PrimeStruct_misc_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR}
  ${CMAKE_SOURCE_DIR}/compiler/ir/lowerer)
target_link_libraries(PrimeStruct_misc_tests PRIVATE primec_driver_lib)
primestructEnableWarnings(PrimeStruct_misc_tests)

# Shared IR CFG utilities and the stack-effect table: structure
# tests plus a cross-check of every opcode's stack effect against the VM.
add_executable(PrimeStruct_ir_cfg_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/cfg/test_ir_cfg.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/cfg/test_ir_cfg_stack_effects.cpp
)
target_include_directories(PrimeStruct_ir_cfg_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_ir_cfg_tests PRIVATE primec_ir_lib primec_runtime_lib)
primestructEnableWarnings(PrimeStruct_ir_cfg_tests)

# The typed SSA IR (compiler/ir/src/ssa): types, signature table, printer, verifier, the PSIR bridges and their corpus.
add_executable(PrimeStruct_ir_ssa_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_signature.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ir_simd.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_printer.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_verifier.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_target_validation.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_inline_link.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_post_lower_transforms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_from_psir.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_structure.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_range_analysis.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_erase_proved_checks.cpp
)
target_include_directories(PrimeStruct_ir_ssa_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_ir_ssa_tests PRIVATE primec_ir_lib primec_runtime_lib)
primestructEnableWarnings(PrimeStruct_ir_ssa_tests)

# The corpus round trip of the typed SSA IR: every module of the IR test corpus goes through SsaModule, the verifier and
# back to PSIR, and the VM runs both.
add_executable(PrimeStruct_ir_ssa_corpus_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/ssa/test_ssa_corpus.cpp
)
target_include_directories(PrimeStruct_ir_ssa_corpus_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_compile_definitions(PrimeStruct_ir_ssa_corpus_tests PRIVATE PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(PrimeStruct_ir_ssa_corpus_tests PRIVATE primec_driver_lib primec_backend_emitters_lib)
primestructEnableWarnings(PrimeStruct_ir_ssa_corpus_tests)

# IR optimizer building blocks:
# shared opcode semantics, local escape analysis, module printer, pass tests,
# random differential tests, the CLI surface, and the optexe emitter.
add_executable(PrimeStruct_ir_optimizer_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_pure_semantics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_local_escape.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_module_printer.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_foreign_import.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_width_memory.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_passes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_optimizer_random.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_optimizer_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_inline_report_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_dump_definition_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_format_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_raise_lint_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_raise_lint_rules_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_test_command_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_test_command_property.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_prove_command.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_prove_command_solver_run.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_prove_solver.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_prove_vacuity.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_prove_diagnose.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_optexe.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_optexe_sharded.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_optcpp_simd.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_shader_msl.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_simd_backends.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_simd_intrinsics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_simd_cli_parity.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_simd_vectorize.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_std_simd.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_optexe_tasks.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_wasm_heap.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_vm_fast_kernel.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_vm_simd.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_native_codegen.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_register_locals.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_native_regalloc_ssa.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ir_pipeline/optimizer/test_ir_native_jit.cpp
)
target_include_directories(PrimeStruct_ir_optimizer_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_compile_definitions(PrimeStruct_ir_optimizer_tests PRIVATE PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(PrimeStruct_ir_optimizer_tests PRIVATE primec_driver_lib primec_backend_emitters_lib primec_native_jit_lib)
primestructEnableWarnings(PrimeStruct_ir_optimizer_tests)

# One program, many execution forms: each case runs through the VM kernels,
# the native backend and (opt-in) the C++ emitters via the built primec/primevm.
add_executable(PrimeStruct_program_matrix_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_atomics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_bitwise.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_arithmetic_edges.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_range_for.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_math_accuracy.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_mutexes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_uninitialized_slots.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_rwlocks.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_channels.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_closures.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_indirect_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_array_fields.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_container_copies.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_control.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_conversions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_early_returns.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_error_handlers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_frontend_accept.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_element_assign.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_element_copies.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_element_receivers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_lifecycle.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_math.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_runtime_faults.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_optimizer.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_parameter_modes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_pick_returns.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_pick_value_arms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_pick_subjects.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_pick_values.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_pack_owners.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_recursion.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_results.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_float_text.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_foreign_regions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_shared_strings.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_string_arenas.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_struct_methods.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_sum_owners.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_shared_programs.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_tasks.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_text_views.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_user_at_sources.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_user_shadows.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_integer_literals.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_variadic_packs.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_vector_owners.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_vm_threads.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix/test_program_matrix_vm_sync_replay.cpp
)
target_include_directories(PrimeStruct_program_matrix_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR}
                           ${CMAKE_SOURCE_DIR}/tests/unit/program_matrix)
target_link_libraries(PrimeStruct_program_matrix_tests PRIVATE primec_support_lib)
add_dependencies(PrimeStruct_program_matrix_tests primec primevm)
primestructEnableWarnings(PrimeStruct_program_matrix_tests)

# Collection helper target parity matrix (TODO-5349): dump spelling vs published
# semantic-product targets vs lowering/VM behavior for every helper call shape.
add_executable(PrimeStruct_collection_parity_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/collection_parity/test_collection_helper_parity.cpp
)
target_include_directories(PrimeStruct_collection_parity_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR}
                           ${CMAKE_SOURCE_DIR}/tests/unit/collection_parity)
target_compile_definitions(PrimeStruct_collection_parity_tests PRIVATE
                           PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(PrimeStruct_collection_parity_tests PRIVATE primec_driver_lib)
primestructEnableWarnings(PrimeStruct_collection_parity_tests)
# One shard per helper family (each row costs two pipeline runs, so a family
# takes tens of seconds; running them in parallel keeps the gate short), plus
# the structure/doc checks.
foreach(parityShard "vector;1 of 2" "vector;2 of 2" "array;" "string;" "map;1 of 2" "map;2 of 2" "soa;1 of 2" "soa;2 of 2")
  list(GET parityShard 0 parityFamily)
  list(GET parityShard 1 parityPart)
  if (parityPart)
    set(parityTestName "PrimeStruct_collection_parity_${parityFamily}_part_${parityPart}")
    string(REPLACE " " "_" parityTestName "${parityTestName}")
    set(parityCaseName "collection parity ${parityFamily} rows part ${parityPart}")
  else()
    set(parityTestName "PrimeStruct_collection_parity_${parityFamily}")
    set(parityCaseName "collection parity ${parityFamily} rows")
  endif()
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_collection_parity_tests>
            "--test-suite=primestruct.collection_parity"
            "--test-case=${parityCaseName}")
  add_test(
    NAME ${parityTestName}
    COMMAND ${testCommand})
  set_tests_properties(${parityTestName}
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endforeach()
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_collection_parity_tests>
          "--test-suite=primestruct.collection_parity"
          "--test-case=every helper family*,docs/roadmap/CollectionHelperTargets.md*")
add_test(
  NAME PrimeStruct_collection_parity_matrix
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_collection_parity_matrix
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

add_executable(PrimeStruct_compile_time_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/compile_time/test_compile_time_callable.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/compile_time/test_compile_time_evaluation_facade.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/compile_time/test_compile_time_value.cpp
)
target_include_directories(PrimeStruct_compile_time_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_compile_time_tests PRIVATE primec_frontend_lib)
primestructEnableWarnings(PrimeStruct_compile_time_tests)
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_compile_time_tests>
          "--test-suite=primestruct.compile_time.facade"
          "--order-by=file")
add_test(
  NAME PrimeStruct_compile_time_facade
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_compile_time_facade
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_compile_time_tests>
          "--test-suite=primestruct.compile_time.callable"
          "--order-by=file")
add_test(
  NAME PrimeStruct_compile_time_callable
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_compile_time_callable
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_compile_time_tests>
          "--test-suite=primestruct.compile_time.value"
          "--order-by=file")
add_test(
  NAME PrimeStruct_compile_time_value
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_compile_time_value
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

# The progress beat writer the test watchdog reads (docs/guides/TestWatchdog.md).
add_executable(PrimeStruct_progress_beat_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/support/test_progress_beat.cpp
)
target_include_directories(PrimeStruct_progress_beat_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_progress_beat_tests PRIVATE primec_support_lib)
# The primec stage beats are checked by running the binary.
add_dependencies(PrimeStruct_progress_beat_tests primec)
target_compile_definitions(PrimeStruct_progress_beat_tests PRIVATE
  PRIMESTRUCT_TEST_PRIMEC_PATH="$<TARGET_FILE:primec>")
primestructEnableWarnings(PrimeStruct_progress_beat_tests)
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_progress_beat_tests>
          "--test-suite=primestruct.support.progress_beat"
          "--order-by=file")
add_test(
  NAME PrimeStruct_progress_beat
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_progress_beat
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

add_executable(PrimeStruct_embed_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_script_engine.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_diagnostics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_bytecode.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_threads.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_task_threads.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_sync_replay.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_host_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_host_language.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_exports.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_libraries.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_lifetime.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_order_independence.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_no_process.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_run_options.cpp
)
target_include_directories(PrimeStruct_embed_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/unit/embed)
target_link_libraries(PrimeStruct_embed_tests PRIVATE primec_embed_lib)
# CLI-level host call tests shell out to primec (emit rejection, offline bytecode).
add_dependencies(PrimeStruct_embed_tests primec primevm)
target_compile_definitions(PrimeStruct_embed_tests PRIVATE
  PRIMESTRUCT_TEST_PRIMEC_PATH="$<TARGET_FILE:primec>"
  PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
primestructEnableWarnings(PrimeStruct_embed_tests)
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.script_engine"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_script_engine
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_script_engine
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.diagnostics"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_diagnostics
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_diagnostics
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.bytecode"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_bytecode
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_bytecode
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(PrimeStruct_embed_host_calls_command 300
                          $<TARGET_FILE:PrimeStruct_embed_tests>
                          "--test-suite=primestruct.embed.host_calls"
                          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_host_calls
  COMMAND ${PrimeStruct_embed_host_calls_command}
)
set_tests_properties(PrimeStruct_embed_host_calls
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.host_language"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_host_language
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_host_language
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# 29 cases, 98 s in a loaded gate: shards of ten.
primestructAddDoctestShards(PrimeStruct_embed_exports PrimeStruct_embed_tests 29 10 300
                            "--test-suite=primestruct.embed.exports")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.libraries"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_libraries
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_libraries
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.lifetime"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_lifetime
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_lifetime
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.order_independence"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_order_independence
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_order_independence
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.no_process"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_no_process
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_no_process
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.run_options"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_run_options
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_run_options
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.threads"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_threads
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_threads
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.task_threads"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_task_threads
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_task_threads
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
          "--test-suite=primestruct.embed.sync_replay"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_sync_replay
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_sync_replay
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

# Installs to a scratch prefix and builds/runs examples/embed against the
# installed package (TODO-5338).
add_test(
  NAME PrimeStruct_embed_install_package
  COMMAND ${CMAKE_COMMAND}
          -DBUILD_DIR=${CMAKE_BINARY_DIR}
          -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
          -DPRIMEC=$<TARGET_FILE:primec>
          -DWORK_DIR=${CMAKE_BINARY_DIR}/embed_package_test
          -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
          -DC_COMPILER=${CMAKE_C_COMPILER}
          -P ${CMAKE_SOURCE_DIR}/cmake/EmbedPackageTest.cmake
)
set_tests_properties(PrimeStruct_embed_install_package
                     PROPERTIES TIMEOUT 600 RESOURCE_LOCK embed_package_test)

# Links only the runtime-only embed library: proves precompiled bytecode runs
# without any compiler code in the binary.
add_executable(PrimeStruct_embed_runtime_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_runtime_only.cpp
)
target_include_directories(PrimeStruct_embed_runtime_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/unit/embed)
target_link_libraries(PrimeStruct_embed_runtime_tests PRIVATE primec_embed_runtime_lib)
primestructEnableWarnings(PrimeStruct_embed_runtime_tests)
primestructWatchedCommand(PrimeStruct_embed_runtime_only_command 300
                          $<TARGET_FILE:PrimeStruct_embed_runtime_tests>
                          "--test-suite=primestruct.embed.runtime_only"
                          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_runtime_only
  COMMAND ${PrimeStruct_embed_runtime_only_command}
)
set_tests_properties(PrimeStruct_embed_runtime_only
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

# IR byte opcodes, the VM's byte regions and its task scheduler, with hand-built IR.
add_executable(PrimeStruct_vm_byte_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_byte_regions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_heap_arenas.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_text_heap.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_tasks.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_threads.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_threads_sync.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_threads_host.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_serve_workers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_os_random.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_sync_replay.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_atomics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_mutexes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_vm_conditions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_ir_link.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_ir_link_strings.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_ir_link_instantiations.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_ir_link_cli.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_ir_indirect_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_library_archive.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/runtime/test_executable_build_id.cpp
)
target_include_directories(PrimeStruct_vm_byte_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_vm_byte_tests PRIVATE primec_embed_lib)
# The IR link CLI tests (TODO-5922) run `primevm <program.psir> --link <module.psir>`.
add_dependencies(PrimeStruct_vm_byte_tests primevm compiler_source_id)
target_compile_definitions(PrimeStruct_vm_byte_tests PRIVATE
  PRIMESTRUCT_TEST_PRIMEVM_PATH="$<TARGET_FILE:primevm>"
  PRIMESTRUCT_TEST_COMPILER_SOURCE_ID_TOOL="$<TARGET_FILE:compiler_source_id>"
  PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
primestructEnableWarnings(PrimeStruct_vm_byte_tests)
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.byte_regions,primestruct.runtime.text_heap,primestruct.runtime.tasks,primestruct.runtime.atomics,primestruct.runtime.mutexes,primestruct.runtime.conditions"
          "--order-by=file")
add_test(
  NAME PrimeStruct_vm_byte_regions
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_vm_byte_regions
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The IR link (TODO-5922) of hand-built serialized modules: functions, layouts, host imports, strings; and the
# primevm --link command line with the schema version 38.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.ir_link,primestruct.runtime.ir_link_strings,primestruct.runtime.ir_indirect_calls"
          "--order-by=file")
add_test(
  NAME PrimeStruct_ir_link
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_ir_link PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.ir_link_cli"
          "--order-by=file")
add_test(
  NAME PrimeStruct_ir_link_cli
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_ir_link_cli PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The container of the library archive: layout, determinism and every refusal of the reader.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.library_archive"
          "--order-by=file")
add_test(
  NAME PrimeStruct_library_archive
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_library_archive PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The VM's threads mode (--vm-threads), with hand-built IR.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.vm_threads"
          "--order-by=file")
add_test(
  NAME PrimeStruct_vm_threads
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_vm_threads
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Atomics, mutexes and conditions under --vm-threads, each program run 100 times (no sleeps, no timing).
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.vm_threads_sync"
          "--order-by=file")
add_test(
  NAME PrimeStruct_vm_threads_sync
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_vm_threads_sync
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Host functions registered reentrant or main-thread only under --vm-threads, each program run 20 times.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.vm_threads_host"
          "--order-by=file")
add_test(
  NAME PrimeStruct_vm_threads_host
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_vm_threads_host
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# serveWorkers on the VM over a scripted net: the eager schedule, seeds 1 to 3 and task threads. Each case compiles
# programs with primec, so the suite is three shards that a loaded gate finishes well inside the watchdog's cap.
# The last shard has no upper bound, so adding a case needs no edit here (END).
foreach(primestructServeShard "1;4" "5;9" "10;END")
  list(GET primestructServeShard 0 primestructServeFirst)
  list(GET primestructServeShard 1 primestructServeLast)
  set(primestructServeLastArg "--last=${primestructServeLast}")
  if (primestructServeLast STREQUAL "END")
    set(primestructServeLastArg)
  endif()
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.vm_serve_workers"
            "--order-by=file"
            "--first=${primestructServeFirst}"
            ${primestructServeLastArg})
  add_test(
    NAME PrimeStruct_vm_serve_workers_${primestructServeFirst}_${primestructServeLast}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_serve_workers_${primestructServeFirst}_${primestructServeLast}
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endforeach()
# /std/os randomHex on the VM with a scripted host function.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.vm_os_random"
          "--order-by=file")
add_test(
  NAME PrimeStruct_vm_os_random
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_vm_os_random
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Sync-order record and replay (TODO-5901): threaded runs write a log and the deterministic scheduler follows it.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.vm_sync_replay"
          "--order-by=file")
add_test(
  NAME PrimeStruct_vm_sync_replay
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_vm_sync_replay
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The per-thread heap arenas of generated programs (VmHeapArenas.h), driven by std::threads.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
          "--test-suite=primestruct.runtime.heap_arenas"
          "--order-by=file")
add_test(
  NAME PrimeStruct_vm_heap_arenas
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_vm_heap_arenas
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

# The `u8` scalar on the VM: literals, wrapping arithmetic, conversions, fields, host calls.
add_executable(PrimeStruct_u8_scalar_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/language/test_u8_scalar.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/language/test_u8_containers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/language/test_string_owned.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/language/test_slice_values.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/language/test_host_text.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/language/test_integer_literals.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/language/test_ffi_aliases.cpp
)
target_include_directories(PrimeStruct_u8_scalar_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_u8_scalar_tests PRIVATE primec_embed_lib)
primestructEnableWarnings(PrimeStruct_u8_scalar_tests)
# One ctest entry per suite: together they ran long enough to hit the timeout under load.
# string_owned (50 cases, 171 s in a loaded gate) is shards of five cases (up to 15 s alone at ten, TODO-6026) and
# slices (21 cases, 67 s) of ten.
primestructAddDoctestShards(PrimeStruct_u8_scalar_string_owned PrimeStruct_u8_scalar_tests 50 5 300
                            "--test-suite=primestruct.language.string_owned")
primestructAddDoctestShards(PrimeStruct_u8_scalar_slices PrimeStruct_u8_scalar_tests 21 10 300
                            "--test-suite=primestruct.language.slices")
foreach(u8ScalarSuite u8_scalar u8_containers host_text integer_literals ffi_aliases)
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_u8_scalar_tests>
            "--test-suite=primestruct.language.${u8ScalarSuite}"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_u8_scalar_${u8ScalarSuite}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_u8_scalar_${u8ScalarSuite}
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endforeach()


add_executable(PrimeStruct_semantics_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_builtins.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_lifecycle.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_core.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_metadata.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_clear.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_compare.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_default.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_equal.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_serde.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_validate.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_assignments.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_core.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_core_transforms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_float_conversions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_control_flow.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_control_flow_borrowing.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_pointers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/bindings/test_semantics_bindings_struct_defaults.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_access.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_count_helpers_and_bare_map_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_public_soa_helper_count.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_experimental_soa_field_view.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_column_storage_experimental_soa.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_helper_soa_validates_binding.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_to_aos_soa_helper_validates.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_soa_vector_builtins_named_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_temporary_access_resolution.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_user_array_helper_precedence.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_relocation_trivial_vector_elements.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_bare_vector_pop_helper_resolution.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_method_target_resolver_promotion_regressions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_mutator_named_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_helper_reordered_expression.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_stdlib_map_constructor_resolution.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_experimental_map_result_payloads.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_experimental_map_deref_and_struct_storage.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_experimental_map_auto_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_stdlib_map_constructor_parameter_shapes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_field_bound_map_compatibility_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_temporary_tryat_contains_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_variadic_fileerror_and_file_handles.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_returned_map_method_resolution.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_namespaced_collection_statement_body_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_bare_map_call_form_statement_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_method_alias_struct_diagnostics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_namespaced_alias_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_alias_unknown_expected_forwarding.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_temporary_templated_vector_methods.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_capacity_alias_named_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_stdlib_push_auto_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_map_compatibility_explicit_template_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_returned_map_string_branch_paths.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_returned_map_count_expression.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_helper_call_form_named_receivers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_user_named_map_block_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_comparisons_literals.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_control_core.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_control_misc.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_named_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_numeric_builtins.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_condensation_dag.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_effects.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_effects_part2.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_effects_part3.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_sendable.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_pure.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_atomics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_mutexes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_channels.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_builtins_numeric.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_entry.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_executions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_math_imports.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_operators.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_tags.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_enum.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_fixed_width_scalars.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_lambdas.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_struct_methods.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_text_views.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_type_aliases.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_move.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_intra_body_call_diagnostics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_on_error_handler_shape.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_effect_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_collection_path_predicates.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_type_text.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_math_names.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_call_names.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_never_return.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_transitive_collection_imports.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_numeric_software.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_strongly_connected_components.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_struct_helpers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_sum_types.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_traits.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_type_packs.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_require_predicates_facts_ct_if.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_targets_semantic_product_soa.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_targets_semantic_product_soa_part2.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_semantic_product_publishes_ids.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_semantic_product_publishes_ids_part2.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_formatter_module_fact_semantic.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/type_resolution/test_semantics_type_resolution_return_solver.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_symbol_interner.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_type_table.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_uninitialized_fields.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_construction_only_fields.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_read_only_roots.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_mut_reference_exclusivity.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_proof_constructs.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_parameters.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_return_inference.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_resolution.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/entry/test_semantics_entry_transforms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_definition_prepass.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_definition_partitioner.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_imports.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_maybe.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/result_helpers/test_semantics_result_helpers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/result_helpers/test_semantics_result_helpers_file.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/result_helpers/test_semantics_result_helpers_errors.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/result_helpers/test_semantics_result_helpers_gfx.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_collection_spelling_classifier.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_receiver_element_family_classifier.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_builtin_array_access_name_classifier.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_trait_wrapper_helpers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_effect_checker.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_c_struct_layout.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_shaders.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_borrow_checker.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_name_resolver.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_type_checker.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/hir/test_hir_ast_facts.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/hir/test_hir_lowering_and_verifier.cpp
)
target_include_directories(PrimeStruct_semantics_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR}
  ${CMAKE_SOURCE_DIR}/compiler/sema/src
  ${CMAKE_SOURCE_DIR}/compiler/ir/lowerer)
target_link_libraries(PrimeStruct_semantics_tests PRIVATE primec_driver_lib)
primestructEnableWarnings(PrimeStruct_semantics_tests)

add_executable(PrimeStruct_text_filter_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_helpers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_transform_rules.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_pipeline_basics.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_pipeline_rewrites.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_pipeline_implicit_utf8.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_pipeline_implicit_i32.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_pipeline_collections.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/text_filter/test_text_filter_offset_map.cpp
)
target_include_directories(PrimeStruct_text_filter_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_text_filter_tests PRIVATE primec_frontend_lib)
primestructEnableWarnings(PrimeStruct_text_filter_tests)

add_executable(PrimeStruct_parser_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_block_control_flow.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_control_flow.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_definitions_core.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_definition_execution.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_definition_transforms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_expr_forms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_literals.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_parser_helpers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_semantic_transforms_index_template.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_semantic_transforms_nested_indexed.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_basic_sugar.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_proof_transforms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_errors.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_errors_more_identifiers.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_errors_more_punctuation.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_errors_more_literals.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_errors_more_named_args.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_errors_more_transforms.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_parser_errors_more_transforms_canonical.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_stdlib_symbol_manifest.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_execution_parsing.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_execution_whitespace.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/parser/test_template_parsing.cpp
)
target_include_directories(PrimeStruct_parser_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_parser_tests PRIVATE primec_frontend_lib)
primestructEnableWarnings(PrimeStruct_parser_tests)

if(TARGET primec_lsp_lib)
  add_executable(PrimeStruct_lsp_tests
    ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_lsp_server.cpp
  )
  target_include_directories(PrimeStruct_lsp_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_lsp_tests PRIVATE primec_lsp_lib)
  primestructEnableWarnings(PrimeStruct_lsp_tests)
endif()

add_executable(PrimeStruct_compiler_fuzz_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/misc/test_compiler_fuzz.cpp
)
target_include_directories(PrimeStruct_compiler_fuzz_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_link_libraries(PrimeStruct_compiler_fuzz_tests PRIVATE primec_driver_lib)
add_dependencies(PrimeStruct_compiler_fuzz_tests primec primevm)
target_compile_definitions(PrimeStruct_compiler_fuzz_tests PRIVATE
  PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  PRIMESTRUCT_TEST_PRIMEC_PATH="$<TARGET_FILE:primec>"
  PRIMESTRUCT_TEST_PRIMEVM_PATH="$<TARGET_FILE:primevm>")
primestructEnableWarnings(PrimeStruct_compiler_fuzz_tests)

if(PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE)
  add_executable(PrimeStruct_semantics_tsan_smoke
    ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/semantics/test_semantics_tsan_smoke.cpp
  )
  target_include_directories(PrimeStruct_semantics_tsan_smoke PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_semantics_tsan_smoke PRIVATE primec_driver_lib)
  primestructEnableWarnings(PrimeStruct_semantics_tsan_smoke)

  add_executable(PrimeStruct_embed_tsan_smoke
    ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/embed/test_embed_tsan_smoke.cpp
  )
  target_include_directories(PrimeStruct_embed_tsan_smoke PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/unit/embed)
  target_link_libraries(PrimeStruct_embed_tsan_smoke PRIVATE primec_embed_lib)
  primestructEnableWarnings(PrimeStruct_embed_tsan_smoke)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_embed_tsan_smoke>
            "--test-suite=primestruct.embed.tsan_smoke"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_tsan_smoke
    COMMAND ${testCommand})
  set_tests_properties(
    PrimeStruct_embed_tsan_smoke
    PROPERTIES TIMEOUT 600 LABELS "optional-ci;tsan")

  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_semantics_tsan_smoke>
            "--test-suite=primestruct.semantics.tsan_smoke"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_semantics_tsan_smoke
    COMMAND ${testCommand})
  set_tests_properties(
    PrimeStruct_semantics_tsan_smoke
    PROPERTIES TIMEOUT 300 LABELS "optional-ci;tsan")
endif()

