set(PrimeStructMiscTestSuites
  primestruct.dumps.ast_ir
  primestruct.dumps.namespace
  primestruct.imports.errors
  primestruct.imports.multiple
  primestruct.imports.resolver
  primestruct.lexer
  primestruct.printers.manual
  primestruct.scene.renderer
  primestruct.semantics.manual
  primestruct.stdlib.map_ownership
  primestruct.ir_printer
  primestruct.diagnostics.codes
  primestruct.dumps.normalization
  primestruct.options.optimization
  primestruct.stdlib.collection_struct_annotation_detection
  primestruct.stdlib.collection_registry_dynamic_discovery
  primestruct.support.compile_arena
)

set(PrimeStructBackendIrTestSuites
  primestruct.ir.pipeline.serialization
  primestruct.ir.pipeline.pointers
  primestruct.ir.pipeline.conversions
  primestruct.ir.pipeline.entry_args
  primestruct.ir.pipeline.type_resolution_parity
  primestruct.ir.pipeline.gpu
  primestruct.ir.pipeline.validation
)

set(PrimeStructBackendRuntimeTestSuites
  primestruct.ir.pipeline.backends.registry
  primestruct.ir.pipeline.backends.glsl
  primestruct.ir.pipeline.backends.cpp_vm
  primestruct.ir.pipeline.to_cpp
  primestruct.ir.pipeline.to_glsl
  primestruct.vm.debug.session
  primestruct.vm.execution.kernel
)

set(PrimeStructBackendTestSuites
  ${PrimeStructBackendIrTestSuites}
  ${PrimeStructBackendRuntimeTestSuites}
)

set(PrimeStructSemanticsTestSuites
  primestruct.semantics.entry
  primestruct.semantics.resolution
  primestruct.semantics.parameters
  primestruct.semantics.return_inference
  primestruct.semantics.operators
  primestruct.semantics.math_imports
  primestruct.semantics.tags
  primestruct.semantics.builtins_numeric
  primestruct.semantics.executions
  primestruct.semantics.transforms
  primestruct.semantics.effects
  primestruct.semantics.struct_transforms
  primestruct.semantics.builtin_calls
  primestruct.semantics.bindings.core
  primestruct.semantics.bindings.pointers
  primestruct.semantics.bindings.assignments
  primestruct.semantics.bindings.float_conversions
  primestruct.semantics.bindings.control_flow
  primestruct.semantics.bindings.struct_defaults
  primestruct.semantics.struct_helpers
  primestruct.semantics.result_helpers
  primestruct.semantics.calls_flow.control
  primestruct.semantics.calls_flow.collections
  primestruct.semantics.calls_flow.access
  primestruct.semantics.calls_flow.named_args
  primestruct.semantics.calls_flow.numeric_builtins
  primestruct.semantics.calls_flow.comparisons_literals
  primestruct.semantics.calls_flow.effects
  primestruct.semantics.calls_flow.sendable
  primestruct.semantics.calls_flow.pure
  primestruct.semantics.calls_flow.atomics
  primestruct.semantics.calls_flow.mutexes
  primestruct.semantics.calls_flow.channels
  primestruct.semantics.enum
  primestruct.semantics.fixed_width_scalars
  primestruct.semantics.imports
  primestruct.semantics.lambdas
  primestruct.semantics.struct_methods
  primestruct.semantics.text_views
  primestruct.semantics.type_aliases
  primestruct.semantics.construction_only_fields
  primestruct.semantics.read_only_roots
  primestruct.semantics.mut_reference_exclusivity
  primestruct.semantics.proof_constructs
  primestruct.semantics.maybe
  primestruct.semantics.traits
  primestruct.semantics.move
  primestruct.semantics.intra_body_call_diagnostics
  primestruct.semantics.on_error_handler_shape
  primestruct.semantics.effect_inference
  primestruct.semantics.collection_path_predicates
  primestruct.semantics.type_text
  primestruct.semantics.math_names
  primestruct.semantics.call_names
  primestruct.semantics.never_return
  primestruct.semantics.transitive_collection_imports
  primestruct.semantics.software_numeric
  primestruct.semantics.condensation_dag
  primestruct.semantics.scc
  primestruct.semantics.type_resolution_graph
  primestruct.semantics.uninitialized_fields
  primestruct.semantics
  primestruct.semantics.definition_partitioner
  primestruct.semantics.definition_prepass
  primestruct.semantics.symbol_interner
  primestruct.semantics.type_table
  primestruct.semantics.hir
  primestruct.semantics.type_packs
  primestruct.semantics.type_resolution_return_solver
  primestruct.semantics.builtin_array_access_name_classifier
  primestruct.semantics.collection_spelling_classifier
  primestruct.semantics.receiver_element_family_classifier
  primestruct.semantics.trait_wrapper_helpers
  primestruct.semantics.effect_checker
  primestruct.semantics.c_struct_layout
  primestruct.semantics.shaders
  primestruct.semantics.borrow_checker
  primestruct.semantics.name_resolver
  primestruct.semantics.type_checker
)

set(PrimeStructTextFilterTestSuites
  primestruct.text_filters.pipeline.basics
  primestruct.text_filters.pipeline.rewrites
  primestruct.text_filters.pipeline.implicit_utf8
  primestruct.text_filters.pipeline.implicit_i32
  primestruct.text_filters.pipeline.collections
  primestruct.text_filters.offset_map
  primestruct.text_filters.helpers
)

set(PrimeStructParserTestSuites
  primestruct.parser.executions
  primestruct.parser.execution.whitespace
  primestruct.parser.basic
  primestruct.parser.proof_transforms
  primestruct.parser.errors
  primestruct.parser.errors.identifiers
  primestruct.parser.errors.punctuation
  primestruct.parser.errors.literals
  primestruct.parser.errors.named_args
  primestruct.parser.errors.transforms
  primestruct.parser.templates
  primestruct.stdlib_symbol_manifest
)


set(PrimeStructManagedMiscSuites)
set(PrimeStructManagedBackendSuites)
set(PrimeStructManagedSemanticsSuites)
set(PrimeStructManagedTextFilterSuites)
set(PrimeStructManagedParserSuites)
set(PrimeStructManagedCompileRunSuites)
include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedUnitBackendSuites.cmake" OPTIONAL)
include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedSemanticsSuites.cmake" OPTIONAL)
include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedParserTextMiscSuites.cmake" OPTIONAL)
include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedCompileRunSuites.cmake" OPTIONAL)

foreach(suite IN LISTS PrimeStructMiscTestSuites)
  if (suite IN_LIST PrimeStructManagedMiscSuites)
    continue()
  endif()
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_misc_tests> "--test-suite=${suite}")
  add_test(NAME "${testName}" COMMAND ${testCommand})
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 600)
endforeach()

foreach(suite IN LISTS PrimeStructBackendTestSuites)
  if (suite IN_LIST PrimeStructManagedBackendSuites)
    continue()
  endif()
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  primeStructSelectDoctestTarget(suiteTarget "${suite}")
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:${suiteTarget}> "--test-suite=${suite}")
  add_test(NAME "${testName}" COMMAND ${testCommand})
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()

foreach(suite IN LISTS PrimeStructSemanticsTestSuites)
  if (suite IN_LIST PrimeStructManagedSemanticsSuites)
    continue()
  endif()
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  # TODO-4711: 600s/900s were untuned defaults. Real measurements
  # (docs/architecture/TestRuntimeOptimization.md) show every suite that actually
  # reaches this branch (math_imports/imports/operators are already
  # routed through PrimeStructManagedSemanticsSuites.cmake and never
  # reach here) measures well under 6s worst case, so 30s gives ample
  # margin.
  set(semanticsTimeout 30)
  set(semanticsLabels "parallel-safe")
  if (suite STREQUAL "primestruct.semantics.math_imports" OR
      suite STREQUAL "primestruct.semantics.imports")
    set(semanticsTimeout 900)
  elseif(suite STREQUAL "primestruct.semantics.result_helpers")
    set(semanticsTimeout 30)
  endif()
  if (suite STREQUAL "primestruct.semantics.operators")
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_semantics_tests>
                     "--test-suite=${suite}"
                     "--source-file=*test_semantics_entry_operators.cpp"
                     "--order-by=file"
                     "--first=1"
                     "--last=5")
    add_test(NAME "${testName}_matrix_and_shape_rules_core"
             COMMAND ${testCommand})
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_semantics_tests>
                     "--test-suite=${suite}"
                     "--source-file=*test_semantics_entry_operators.cpp"
                     "--order-by=file"
                     "--first=6"
                     "--last=10")
    add_test(NAME "${testName}_matrix_and_shape_rules_shapes"
             COMMAND ${testCommand})
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_semantics_tests>
                     "--test-suite=${suite}"
                     "--source-file=*test_semantics_entry_operators.cpp"
                     "--order-by=file"
                     "--first=11"
                     "--last=15")
    add_test(NAME "${testName}_matrix_and_shape_rules_products"
             COMMAND ${testCommand})
    primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_semantics_tests>
                     "--test-suite=${suite}"
                     "--source-file=*test_semantics_entry_operators.cpp"
                     "--order-by=file"
                     "--first=16"
                     "--last=29")
    add_test(NAME "${testName}_scalar_and_mixed_numeric_rules"
             COMMAND ${testCommand})
    # Semantics-only shards avoid the compile-run temp-artifact conflicts that still
    # require serialization elsewhere in the suite.
    set_tests_properties("${testName}_matrix_and_shape_rules_core" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
    set_tests_properties("${testName}_matrix_and_shape_rules_shapes" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
    set_tests_properties("${testName}_matrix_and_shape_rules_products" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
    set_tests_properties("${testName}_scalar_and_mixed_numeric_rules" PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
  else()
    primestructWatchedCommand(testCommand ${semanticsTimeout} $<TARGET_FILE:PrimeStruct_semantics_tests>
                              "--test-suite=${suite}")
    add_test(NAME "${testName}" COMMAND ${testCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT "${semanticsTimeout}" LABELS "${semanticsLabels}")
  endif()
endforeach()

foreach(suite IN LISTS PrimeStructTextFilterTestSuites)
  if (suite IN_LIST PrimeStructManagedTextFilterSuites)
    continue()
  endif()
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_text_filter_tests> "--test-suite=${suite}")
  add_test(NAME "${testName}" COMMAND ${testCommand})
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()

foreach(suite IN LISTS PrimeStructParserTestSuites)
  if (suite IN_LIST PrimeStructManagedParserSuites)
    continue()
  endif()
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  add_test(NAME "${testName}" COMMAND $<TARGET_FILE:PrimeStruct_parser_tests> "--test-suite=${suite}")
  # TODO-4711: real measurements show suites reaching this branch run
  # well under 6s worst case (docs/architecture/TestRuntimeOptimization.md).
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 30 LABELS "parallel-safe")
endforeach()


set(PrimeStructCompileRunSuites
  primestruct.compile.run.generic_requirements
  primestruct.compile.run.smoke
  primestruct.compile.run.vm.core
  primestruct.compile.run.vm.collections
  primestruct.compile.run.vm.bounds
  primestruct.compile.run.vm.cursor
  primestruct.compile.run.vm.reference_capability
  primestruct.compile.run.vm.slice_capability
  primestruct.compile.run.vm.maps
  primestruct.compile.run.vm.math
  primestruct.compile.run.vm.outputs
  primestruct.compile.run.vm.uninitialized
  primestruct.compile.run.vm.temporaries
  primestruct.compile.run.vm.maybe
  primestruct.compile.run.vm.narrow_integers
  primestruct.compile.run.vm.ffi_effect
  primestruct.compile.run.vm.c_struct_layout
  primestruct.compile.run.vm.foreign_call
  primestruct.compile.run.vm.quantifiers
  primestruct.compile.run.vm.proof_constructs
  primestruct.compile.run.vm.proof_ghost_shapes
  primestruct.compile.run.vm.contract_clauses
  primestruct.compile.run.vm.gpu
  primestruct.compile.run.emitters.cpp
  primestruct.compile.run.math_conformance
  primestruct.compile.run.glsl
  primestruct.compile.run.native_backend.collections
  primestruct.compile.run.reflection_codegen
  primestruct.compile.run.benchmark_harness
  primestruct.compile.run.imports
  primestruct.compile.run.text_filters
  primestruct.compile.run.bindings
  primestruct.compile.run.examples
  primestruct.compile.run.lazy_stdlib_imports
)
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
  list(APPEND PrimeStructCompileRunSuites
    primestruct.compile.run.native_backend.core
    primestruct.compile.run.native_backend.math_numeric
  )
endif()
# These suites' own source-level platform guards (see
# test_compile_run_native_backend_{argv,control,imports,maybe,pointers,
# uninitialized}.cpp) also accept Linux/x86_64 now that a working native
# backend exists there; native_backend.core and .math_numeric stay
# Apple/arm64-only above because they hit a pre-existing, architecture-
# agnostic Result<T,E>.why() hang (reproduces on --emit=vm too, so it's
# unrelated to either native backend) - their guards were deliberately
# left disabled everywhere else.
if((APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$") OR
   (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$"))
  list(APPEND PrimeStructCompileRunSuites
    primestruct.compile.run.native_backend.uninitialized
    primestruct.compile.run.native_backend.maybe
    primestruct.compile.run.native_backend.argv
    primestruct.compile.run.native_backend.control
    primestruct.compile.run.native_backend.pointers
    primestruct.compile.run.native_backend.imports
  )
endif()

# The arm64 native backend suites are compiled only on Apple/arm64 (see the
# source-level guards in tests/unit/compile_run/native_backend), so their
# shards are registered only there; they do not exist in Linux/x86_64 builds.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
  # Cases 71 to 100 took 78 to 108 s per ten in a loaded gate, so they are shards of five.
  foreach(appleCoreRange "1;70;10" "71;100;5" "101;END;10")
    list(GET appleCoreRange 0 appleCoreFirst)
    list(GET appleCoreRange 1 appleCoreLast)
    list(GET appleCoreRange 2 appleCorePerShard)
    addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.core"
                                      TIMEOUT 300
                                      SHARD_PREFIX "apple_core"
                                      RANGE_FIRST ${appleCoreFirst}
                                      RANGE_LAST ${appleCoreLast}
                                      CASES_PER_SHARD ${appleCorePerShard})
  endforeach()
  addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.math_numeric"
                                    TIMEOUT 300
                                    SHARD_PREFIX "apple_math_numeric"
                                    CASES_PER_SHARD 10)
  # The one case in test_compile_run_native_backend_collections.cpp has its own
  # shard (array_slice) in PrimeStructManagedCompileRunNativeOtherSuites.cmake.
  # Cases 221 to 230 took 11 s alone (TODO-6027): shards of five there, of ten elsewhere.
  foreach(appleCollectionsRange "1;220;10" "221;230;5" "231;END;10")
    list(GET appleCollectionsRange 0 appleCollectionsFirst)
    list(GET appleCollectionsRange 1 appleCollectionsLast)
    list(GET appleCollectionsRange 2 appleCollectionsPerShard)
    addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.collections"
                                      TIMEOUT 300
                                      SHARD_PREFIX "apple_collections"
                                      SOURCE_FILE "*test_compile_run_native_backend_collections_*"
                                      RANGE_FIRST ${appleCollectionsFirst}
                                      RANGE_LAST ${appleCollectionsLast}
                                      CASES_PER_SHARD ${appleCollectionsPerShard})
  endforeach()
endif()

foreach(suite IN LISTS PrimeStructCompileRunSuites)
  if (suite IN_LIST PrimeStructManagedCompileRunSuites)
    continue()
  endif()
  if (suite STREQUAL "primestruct.compile.run.vm.core")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_01a"
                               SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 1 LAST 14)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_01b"
                               SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 15 LAST 28)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_02"
                               SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 29 LAST 56)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_03a"
                               SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 57 LAST 70)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_03b"
                               SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 71)
  elseif(suite STREQUAL "primestruct.compile.run.vm.collections")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "alias_and_basics"
                               SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 1 LAST 60)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "templated_wrapper_parity"
                               SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 61 LAST 138)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims"
                               SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 139 LAST 254)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "user_shadow_and_receiver_precedence"
                               SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 255 LAST 331)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "growth_limits_and_syntax"
                               SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 332)
  elseif(suite STREQUAL "primestruct.compile.run.vm.bounds")
    # TODO-5838: one 35-case entry took 2.7 s alone and 10 s in a loaded gate (30 s timeout).
    # Cases 1 to 18 took 18 s in a loaded gate (30 s timeout) and two shards of six timed out in the TODO-5981 gate
    # rerun (load average over 100): shards of three.
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_1_3"
                               SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 1 LAST 3)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_4_6"
                               SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 4 LAST 6)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_7_9"
                               SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 7 LAST 9)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_10_12"
                               SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 10 LAST 12)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_13_15"
                               SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 13 LAST 15)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_16_18"
                               SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 16 LAST 18)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_19_end"
                               SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 19)
  elseif(suite STREQUAL "primestruct.compile.run.vm.temporaries")
    # TODO-7239: nine cases of 2.3 to 2.8 s each (a VM run and an optexe build) took 24 s alone and 154 s in a loaded
    # gate as one entry: shards of three.
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "temporaries_1_3"
                               SOURCE_FILE "*test_compile_run_vm_temporaries.cpp" FIRST 1 LAST 3)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "temporaries_4_6"
                               SOURCE_FILE "*test_compile_run_vm_temporaries.cpp" FIRST 4 LAST 6)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "temporaries_7_9"
                               SOURCE_FILE "*test_compile_run_vm_temporaries.cpp" FIRST 7 LAST 9)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "temporaries_10_11"
                               SOURCE_FILE "*test_compile_run_vm_temporaries.cpp" FIRST 10 LAST 11)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "temporaries_12_14"
                               SOURCE_FILE "*test_compile_run_vm_temporaries.cpp" FIRST 12 LAST 14)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "temporaries_15_end"
                               SOURCE_FILE "*test_compile_run_vm_temporaries.cpp" FIRST 15)
  elseif(suite STREQUAL "primestruct.compile.run.vm.cursor")
    # 14 cases, 21 s in a loaded gate and past the 60 s timeout in a heavier one: two shards.
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "forward_traversal_1_3"
                               SOURCE_FILE "*test_compile_run_vm_cursor.cpp" FIRST 1 LAST 3)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "forward_traversal_4_7"
                               SOURCE_FILE "*test_compile_run_vm_cursor.cpp" FIRST 4 LAST 7)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "forward_traversal_8_end"
                               SOURCE_FILE "*test_compile_run_vm_cursor.cpp" FIRST 8)
  elseif(suite STREQUAL "primestruct.compile.run.vm.reference_capability")
    # 10 cases, 41 s in a loaded gate (30 s timeout): shards of two.
    addPrimeStructManagedDoctestSuite("${suite}" TIMEOUT 30
                                      SHARD_PREFIX "capability_parameterized_references"
                                      SOURCE_FILE "*test_compile_run_vm_reference_capability.cpp"
                                      CASES_PER_SHARD 2)
  elseif(suite STREQUAL "primestruct.compile.run.vm.slice_capability")
    # 13 cases, 31 s in a loaded gate (30 s timeout): shards of three.
    addPrimeStructManagedDoctestSuite("${suite}" TIMEOUT 30
                                      SHARD_PREFIX "capability_parameterized_slices"
                                      SOURCE_FILE "*test_compile_run_vm_slice_capability.cpp"
                                      CASES_PER_SHARD 3)
  elseif(suite STREQUAL "primestruct.compile.run.vm.maps")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_1"
                               SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 1 LAST 4)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_2"
                               SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 5 LAST 9)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_3"
                               SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 10 LAST 13)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_4"
                               SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 14)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "map_wrapper"
                               SOURCE_FILE "*test_compile_run_vm_map_wrapper.cpp")
  elseif(suite STREQUAL "primestruct.compile.run.vm.math")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "math_helpers"
                               SOURCE_FILE "*test_compile_run_vm_math.cpp")
  elseif(suite STREQUAL "primestruct.compile.run.vm.outputs")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_basics"
                               SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 1 LAST 22)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_emitters"
                               SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 23 LAST 44)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_exe_backend"
                               SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 45 LAST 66)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_argv_arrays"
                               SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 67)
  elseif(suite STREQUAL "primestruct.compile.run.native_backend.core")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "01a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 1 LAST 10)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "01b"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 11 LAST 20)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "02a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 21 LAST 30)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "02b"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 31 LAST 40)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "03a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 41 LAST 50)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "03b"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 51 LAST 60)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "04a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 61 LAST 70)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "04b"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 71 LAST 80)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "05a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 81 LAST 90)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "05b"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 91 LAST 100)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "06a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 101 LAST 110)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "06b"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 111 LAST 120)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "07a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 121 LAST 130)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "07b"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 131 LAST 140)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "08a"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 141 LAST 147)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "08b1"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 148 LAST 151)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "08b2"
                               SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 152)
  elseif(suite STREQUAL "primestruct.compile.run.emitters.cpp")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "lambda_and_mutator_resolution"
                               SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 1 LAST 45)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "collection_access_and_alias_forwarding"
                               SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 46 LAST 100)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "map_wrapper_and_fallback_inference"
                               SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 101 LAST 160)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "numeric_math_and_control_flow_core"
                               SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 161 LAST 176)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "numeric_math_and_control_flow_loops"
                               SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 177)
  elseif(suite STREQUAL "primestruct.compile.run.math_conformance")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "harness_and_docs"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 1 LAST 4)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                               SHARD_NAME "scalar_basics"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 5 LAST 8)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "trig_quadrant_axes"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 9 LAST 9)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "trig_quadrant_symmetries"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 10 LAST 10)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "trig_quadrant_range_reduction"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 11 LAST 11)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_parser_helpers"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 12 LAST 13)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "trig_basics"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 14 LAST 14)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "inverse_trig_and_atan2"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 15 LAST 15)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "hyperbolic"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 16 LAST 16)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "inverse_hyperbolic"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 17 LAST 17)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "exp_and_log"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 18 LAST 18)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "exp_log_domains"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 19 LAST 19)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float64_basics"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 20 LAST 20)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float64_inverse_trig_logs"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 21 LAST 21)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float64_hyperbolic"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 22 LAST 22)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float64_grids"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 23 LAST 23)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float64_rounding"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 24 LAST 24)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                               SHARD_NAME "roots_rounding_and_misc"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 25 LAST 27)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "stress_grid"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 28 LAST 28)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_baseline_trigonometric"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 29 LAST 29)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_baseline_transcendental"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 30 LAST 30)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_baseline_composition"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 31 LAST 31)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_grid_sin"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 32 LAST 32)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_grid_cos"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 33 LAST 33)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_grid_exp_log"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 34 LAST 34)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "float_grid_hypot"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 35 LAST 35)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "native_approximation_limits"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 36 LAST 36)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "heavy_trig_workload"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 37 LAST 37)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                               SHARD_NAME "heavy_exp_log_workload"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 38 LAST 38)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                               SHARD_NAME "array_dense_and_deterministic"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 39 LAST 41)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                               SHARD_NAME "deterministic_and_conversions"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 42 LAST 44)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                               SHARD_NAME "policy_and_edge_cases"
                               SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 45)
  elseif(suite STREQUAL "primestruct.compile.run.native_backend.collections")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_aliases_and_wrappers"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 1 LAST 63)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "templated_wrapper_parity"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 64 LAST 141)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 142 LAST 180)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims_extended"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 181 LAST 218)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims_accessors"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 219 LAST 257)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "user_shadow_and_receiver_precedence_core"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 258 LAST 296)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "user_shadow_and_receiver_precedence_advanced"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 297 LAST 335)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "growth_limits_and_map_access"
                               SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                               FIRST 336)
  elseif(suite STREQUAL "primestruct.compile.run.native_backend.math_numeric")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "math_builtins"
                               SOURCE_FILE "*test_compile_run_native_backend_math_numeric.cpp"
                               FIRST 1 LAST 22)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "numeric_and_boolean_flow"
                               SOURCE_FILE "*test_compile_run_native_backend_math_numeric.cpp"
                               FIRST 23 LAST 34)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "conversions_and_rejections"
                               SOURCE_FILE "*test_compile_run_native_backend_math_numeric.cpp"
                               FIRST 35)
  elseif(suite STREQUAL "primestruct.compile.run.imports")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "versioned_import_resolution"
                               SOURCE_FILE "*test_compile_run_imports_versions.cpp")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "block_and_operator_rewrites"
                               SOURCE_FILE "*test_compile_run_imports_blocks.cpp")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "operations_and_collections"
                               SOURCE_FILE "*test_compile_run_imports_operations.cpp")
  elseif(suite STREQUAL "primestruct.compile.run.text_filters")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "flag_and_transform_basics"
                               SOURCE_FILE "*test_compile_run_text_filters_core_lists.cpp" FIRST 1)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "semantic_transform_rules"
                               SOURCE_FILE "*test_compile_run_text_filters_semantic_rules.cpp")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "text_transform_rules"
                               SOURCE_FILE "*test_compile_run_text_filters_text_rules.cpp")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "misc_language_and_diagnostics_basics"
                               SOURCE_FILE "*test_compile_run_text_filters_misc.cpp" FIRST 1 LAST 18)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "misc_language_and_diagnostics_extended"
                               SOURCE_FILE "*test_compile_run_text_filters_misc.cpp" FIRST 19)
  elseif(suite STREQUAL "primestruct.compile.run.examples")
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "spinning_cube_pipeline_and_scripts"
                               SOURCE_FILE "*test_compile_run_examples_*.cpp"
                               FIRST 1 LAST 23)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "spinning_cube_argument_validation"
                               SOURCE_FILE "*test_compile_run_examples_*.cpp"
                               FIRST 24 LAST 47)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "native_window_launcher_and_preflight"
                               SOURCE_FILE "*test_compile_run_examples_*.cpp"
                               FIRST 48 LAST 62)
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                               SHARD_NAME "metal_pipeline_and_borrow_checker"
                               SOURCE_FILE "*test_compile_run_examples_*.cpp"
                               FIRST 63)
  elseif(suite STREQUAL "primestruct.compile.run.benchmark_harness")
    # TODO-6027: one entry of 61 cases took 13 s alone; one entry per source file.
    foreach(harnessPart "" "_part2" "_part3")
      string(REPLACE "_" "" harnessShard "harness${harnessPart}")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "${harnessShard}"
                                 SOURCE_FILE "*test_compile_run_benchmark_harness${harnessPart}.cpp")
    endforeach()
  else()
    addPrimeStructDoctestSuite("${suite}" TIMEOUT 900)
  endif()
endforeach()


addPrimeStructSuiteRegistration(
  PrimeStruct_misc_suite_registration
  PrimeStruct_misc_tests
  expected_misc_doctest_suites.txt
  ${PrimeStructMiscTestSuites}
)
set(PrimeStructIrCfgTestSuites
  primestruct.ir.cfg
  primestruct.ir.cfg.stack_effects
)
foreach(suite IN LISTS PrimeStructIrCfgTestSuites)
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_ir_cfg_tests> "--test-suite=${suite}")
  add_test(NAME "${testName}" COMMAND ${testCommand})
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 300)
endforeach()
addPrimeStructSuiteRegistration(
  PrimeStruct_ir_cfg_suite_registration
  PrimeStruct_ir_cfg_tests
  expected_ir_cfg_doctest_suites.txt
  ${PrimeStructIrCfgTestSuites}
)
set(PrimeStructIrSsaTestSuites
  primestruct.ir.ssa.signature
  primestruct.ir.ssa.printer
  primestruct.ir.ssa.verifier
  primestruct.ir.ssa.from_psir
  primestruct.ir.ssa.structure
  primestruct.ir.ssa.range
)
foreach(suite IN LISTS PrimeStructIrSsaTestSuites)
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_ir_ssa_tests> "--test-suite=${suite}")
  add_test(NAME "${testName}" COMMAND ${testCommand})
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 300)
endforeach()
addPrimeStructSuiteRegistration(
  PrimeStruct_ir_ssa_suite_registration
  PrimeStruct_ir_ssa_tests
  expected_ir_ssa_doctest_suites.txt
  ${PrimeStructIrSsaTestSuites}
)
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_ir_ssa_corpus_tests> "--test-suite=primestruct.ir.ssa.corpus")
add_test(NAME "PrimeStruct_primestruct_ir_ssa_corpus" COMMAND ${testCommand})
set_tests_properties("PrimeStruct_primestruct_ir_ssa_corpus" PROPERTIES TIMEOUT 300)
addPrimeStructSuiteRegistration(
  PrimeStruct_ir_ssa_corpus_suite_registration
  PrimeStruct_ir_ssa_corpus_tests
  expected_ir_ssa_corpus_doctest_suites.txt
  primestruct.ir.ssa.corpus
)
set(PrimeStructIrOptimizerTestSuites
  primestruct.ir.pure_semantics
  primestruct.ir.local_escape
  primestruct.ir.module_printer
  primestruct.ir.foreign_import
  primestruct.ir.width_memory
  primestruct.ir.passes
  primestruct.ir.optimizer_random
  primestruct.ir.optimizer_cli
  primestruct.ir.dump_definition_cli
  primestruct.ir.format_cli
  primestruct.ir.raise_lint_cli
  primestruct.ir.raise_lint_rules_cli
  primestruct.ir.test_command_cli
  primestruct.ir.test_command_property
  primestruct.ir.prove_command
  primestruct.ir.prove_command_run
  primestruct.ir.prove_solver
  primestruct.ir.prove_vacuity
  primestruct.ir.prove_diagnose
  primestruct.ir.optexe
  primestruct.ir.simd_backends
  primestruct.ir.simd_intrinsics
  primestruct.ir.simd_cli_parity
  primestruct.ir.simd_vectorize
  primestruct.std.simd
  primestruct.ir.optexe_tasks
  primestruct.ir.wasm_heap
  primestruct.ir.vm_fast_kernel
  primestruct.ir.native_codegen
  primestruct.ir.register_locals
  primestruct.ir.native_regalloc_ssa
)
# The x86-64 native JIT tests are compiled only on Linux/x86_64 (see the
# source-level guard in test_ir_native_jit.cpp).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$")
  list(APPEND PrimeStructIrOptimizerTestSuites primestruct.ir.native_jit)
endif()
foreach(suite IN LISTS PrimeStructIrOptimizerTestSuites)
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  if(suite STREQUAL "primestruct.ir.optexe")
    # 26 cases (including 4 optcpp SIMD parity cases, 2 direct-register MSL cases, and 2 sharded optexe cases) that each
    # build optexe programs: 66 to 111 s in loaded gates as one entry; shards of two timed out at 300 s in the TODO-5981
    # gate (ir_optexe_7_8), so one case per shard (the fault programs are two cases, TODO-6027).
    primestructAddDoctestShards("${testName}" PrimeStruct_ir_optimizer_tests 26 1 300 "--test-suite=${suite}")
    continue()
  endif()
  if(suite STREQUAL "primestruct.ir.optexe_tasks")
    # 21 cases, most of which build one or two optexe programs with the host compiler: shards of two as above.
    primestructAddDoctestShards("${testName}" PrimeStruct_ir_optimizer_tests 21 2 300 "--test-suite=${suite}")
    continue()
  endif()
  if(suite STREQUAL "primestruct.ir.prove_solver")
    # The cases that run z3 or cvc5 on the proofs of `primec --prove`: skipped, with the reason, where neither is on PATH.
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_ir_optimizer_tests> "--test-suite=${suite}")
    add_test(NAME "${testName}" COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/dev/run_with_smt_solver.sh" ${testCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
    continue()
  endif()
  if(suite STREQUAL "primestruct.ir.native_codegen")
    # TODO-6027: 35 cases (macOS arm64) took 11 s alone as one entry: shards of 8.
    primestructAddDoctestShards("${testName}" PrimeStruct_ir_optimizer_tests 36 8 300 "--test-suite=${suite}")
    continue()
  endif()
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_ir_optimizer_tests> "--test-suite=${suite}")
  add_test(NAME "${testName}" COMMAND ${testCommand})
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 300)
endforeach()
addPrimeStructSuiteRegistration(
  PrimeStruct_ir_optimizer_suite_registration
  PrimeStruct_ir_optimizer_tests
  expected_ir_optimizer_doctest_suites.txt
  ${PrimeStructIrOptimizerTestSuites}
)
set(PrimeStructProgramMatrixTestSuites
  primestruct.program_matrix.array_fields
  primestruct.program_matrix.atomics
  primestruct.program_matrix.channels
  primestruct.program_matrix.closures
  primestruct.program_matrix.closures_callables
  primestruct.program_matrix.closures_references
  primestruct.program_matrix.closures_fields
  primestruct.program_matrix.closures_routers
  primestruct.program_matrix.container_copies
  primestruct.program_matrix.control
  primestruct.program_matrix.conversions
  primestruct.program_matrix.early_returns
  primestruct.program_matrix.error_handlers
  primestruct.program_matrix.element_assign
  primestruct.program_matrix.element_copies
  primestruct.program_matrix.element_receivers
  primestruct.program_matrix.indirect_calls
  primestruct.program_matrix.frontend_accept
  primestruct.program_matrix.lifecycle
  primestruct.program_matrix.math
  primestruct.program_matrix.runtime_faults
  primestruct.program_matrix.mutexes
  primestruct.program_matrix.uninitialized_slots
  primestruct.program_matrix.rwlocks
  primestruct.program_matrix.optimizer
  primestruct.program_matrix.pack_owners
  primestruct.program_matrix.parameter_modes
  primestruct.program_matrix.pick_returns
  primestruct.program_matrix.pick_value_arms
  primestruct.program_matrix.pick_subjects
  primestruct.program_matrix.pick_values
  primestruct.program_matrix.recursion
  primestruct.program_matrix.results
  primestruct.program_matrix.float_text
  primestruct.program_matrix.foreign_regions
  primestruct.program_matrix.shared_programs
  primestruct.program_matrix.shared_strings
  primestruct.program_matrix.string_arenas
  primestruct.program_matrix.struct_methods
  primestruct.program_matrix.sum_owners
  primestruct.program_matrix.tasks
  primestruct.program_matrix.text_views
  primestruct.program_matrix.user_at_sources
  primestruct.program_matrix.user_shadows
  primestruct.program_matrix.integer_literals
  primestruct.program_matrix.bitwise
  primestruct.program_matrix.arithmetic_edges
  primestruct.program_matrix.range_for
  primestruct.program_matrix.math_accuracy
  primestruct.program_matrix.variadic_packs
  primestruct.program_matrix.vector_owners
  primestruct.program_matrix.vm_threads
  primestruct.program_matrix.vm_sync_replay
)
# Every program runs through each execution config (several compiles per case), so a whole suite took 60 to 110 s
# in loaded gates (load 40 to 140). Each suite is shards of one case (primestructAddDoctestShards); the number
# after the suite is its case count, which ctest PrimeStruct_test_registration checks.
set(PrimeStructProgramMatrixCaseCounts
  float_text=5 foreign_regions=7 array_fields=32 atomics=5 channels=14 closures=13 closures_callables=11 closures_references=10 closures_fields=18 closures_routers=11 container_copies=22
  control=39 conversions=8 early_returns=10 error_handlers=8 element_assign=6 element_copies=17 element_receivers=18 indirect_calls=16 frontend_accept=11 lifecycle=30 math=4 runtime_faults=5 mutexes=17 uninitialized_slots=17 rwlocks=5 optimizer=16 pack_owners=5 parameter_modes=11 pick_returns=8 pick_value_arms=6 pick_subjects=21 pick_values=24 recursion=6 results=27 shared_programs=17
  shared_strings=5 string_arenas=12 struct_methods=15 sum_owners=12 tasks=34 text_views=10 user_at_sources=12 user_shadows=17 integer_literals=4 bitwise=2 arithmetic_edges=13 range_for=2 math_accuracy=2 variadic_packs=5 vector_owners=65 vm_threads=4 vm_sync_replay=2)
foreach(suite IN LISTS PrimeStructProgramMatrixTestSuites)
  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  string(REPLACE "primestruct.program_matrix." "" suiteShort "${suite}")
  set(suiteCases "")
  foreach(entry IN LISTS PrimeStructProgramMatrixCaseCounts)
    if(entry MATCHES "^${suiteShort}=([0-9]+)$")
      set(suiteCases "${CMAKE_MATCH_1}")
    endif()
  endforeach()
  if(suiteCases STREQUAL "")
    message(FATAL_ERROR "program matrix suite ${suite} has no case count in PrimeStructProgramMatrixCaseCounts")
  endif()
  # Every case is a shard of its own: a case runs each program through several configs and builds optexe
  # binaries, so it takes 5 to 25 s alone, and a loaded gate (load 40 to 140) stretched shards of three cases
  # to 70 to 154 s and, for closures_routers and container_copies, past the 300 s limit.
  set(suiteShardCases 1)
  primestructAddDoctestShards("${testName}" PrimeStruct_program_matrix_tests ${suiteCases} ${suiteShardCases} 300
                              "--test-suite=${suite}")
endforeach()
# The slow configs of the matrix (TODO-6326): `optexe-O2` and `exe` compile every program with the host C++
# compiler, about 25 core-minutes for the whole matrix, so the entries above leave them out. These entries rerun the
# same cases with PRIMESTRUCT_MATRIX_CONFIGS=slow (the oracle config plus the slow configs only) in shards of
# PrimeStructProgramMatrixSlowShardCases cases, each under the liveness watchdog like the entries above, so ctest's
# parallelism spreads them. A program that fails to compile or runs wrong on either config fails its shard.
set(PrimeStructProgramMatrixSlowShardCases 3)
# Suites whose slow cases cost more than 4 s each alone take one case per shard (TODO-7240: closures_routers cases
# 7 to 9 took 13 s alone and 151 s in a loaded gate, over half of the 300 s timeout).
set(PrimeStructProgramMatrixSlowSingleCaseSuites closures_routers)
foreach(suite IN LISTS PrimeStructProgramMatrixTestSuites)
  string(REPLACE "." "_" suiteId "${suite}")
  string(REPLACE "primestruct.program_matrix." "" suiteShort "${suite}")
  set(suiteCases "")
  foreach(entry IN LISTS PrimeStructProgramMatrixCaseCounts)
    if(entry MATCHES "^${suiteShort}=([0-9]+)$")
      set(suiteCases "${CMAKE_MATCH_1}")
    endif()
  endforeach()
  set(slowShardCases ${PrimeStructProgramMatrixSlowShardCases})
  if(suiteShort IN_LIST PrimeStructProgramMatrixSlowSingleCaseSuites)
    set(slowShardCases 1)
  endif()
  math(EXPR lastSlowShard "(${suiteCases} + ${slowShardCases} - 1) / ${slowShardCases} - 1")
  foreach(index RANGE ${lastSlowShard})
    math(EXPR first "${index} * ${slowShardCases} + 1")
    math(EXPR last "${first} + ${slowShardCases} - 1")
    if(last GREATER suiteCases)
      set(last ${suiteCases})
    endif()
    primestructWatchedCommand(slowShardCommand 300 $<TARGET_FILE:PrimeStruct_program_matrix_tests>
                              "--test-suite=${suite}" "--order-by=file" "--first=${first}" "--last=${last}")
    set(slowTestName "PrimeStruct_${suiteId}_slow_${first}_${last}")
    add_test(NAME ${slowTestName} COMMAND ${slowShardCommand})
    set_tests_properties(${slowTestName} PROPERTIES TIMEOUT 300 LABELS "parallel-safe"
                         ENVIRONMENT "PRIMESTRUCT_MATRIX_CONFIGS=slow")
  endforeach()
endforeach()
# The concurrent corpus (TODO-5900, tests/vm_threads_corpus.txt): every concurrent program runs on the eager
# schedule and under `primevm --vm-threads` PrimeStructVmThreadsCorpusRepeats times, each threads run printing what
# the eager run printed. A `matrix` entry is one case: one primevm process compiles the program once and runs the
# module all 20 times (`--vm-repeat`, runThreadsCorpus in tests/unit/program_matrix/program_matrix.h), so the
# front end (0.1 to 1.1 s) is paid twice per program (the eager run and the threads run), not 21 times, and no
# entry takes more than a second or two alone. A `cases` entry runs a compile-run case whose runs are separate
# `primec --emit=vm` processes, a few per entry and the rest in further rounds (entries stay below the 5 s
# guardrail; a loaded gate stretches them, so no entry is made longer). `matrix`
# lines are program-matrix suites, `cases` lines single doctest cases. scripts/checks/check_vm_threads_corpus.py (a ctest
# entry below) keeps the list complete; scripts/dev/tsan_vm_check.sh runs the same list against a ThreadSanitizer build.
set(PrimeStructVmThreadsCorpusRepeats 20)
set(PrimeStructVmThreadsCorpusCaseRepeatsPerEntry 4)
# A program whose own run is long (not its front end) takes fewer threads runs per entry and more rounds:
# <suite>_<case index>=<runs per entry>. tasks_25 is task_heap_churn, about 1 s a run.
set(PrimeStructVmThreadsCorpusRunsPerEntry tasks_25=2)
set(PrimeStructVmThreadsCorpusList "${CMAKE_SOURCE_DIR}/tests/vm_threads_corpus.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PrimeStructVmThreadsCorpusList}")
file(STRINGS "${PrimeStructVmThreadsCorpusList}" PrimeStructVmThreadsCorpusLines)
function(primeStructAddCorpusRounds namePrefix perEntry)
  math(EXPR rounds "(${PrimeStructVmThreadsCorpusRepeats} + ${perEntry} - 1) / ${perEntry}")
  foreach(round RANGE 1 ${rounds})
    primestructWatchedCommand(corpusCommand 300 ${ARGN})
    add_test(NAME ${namePrefix}_r${round} COMMAND ${corpusCommand})
    set_tests_properties(${namePrefix}_r${round} PROPERTIES
      TIMEOUT 300 LABELS "parallel-safe"
      ENVIRONMENT "PRIMESTRUCT_VM_THREADS_CORPUS=${perEntry}")
  endforeach()
endfunction()
set(primeStructCorpusCaseIndex 0)
foreach(corpusLine IN LISTS PrimeStructVmThreadsCorpusLines)
  string(REGEX REPLACE "#.*$" "" corpusLine "${corpusLine}")
  string(STRIP "${corpusLine}" corpusLine)
  if(corpusLine STREQUAL "")
    continue()
  endif()
  string(REPLACE "|" ";" corpusFields "${corpusLine}")
  list(GET corpusFields 0 corpusKind)
  list(GET corpusFields 1 corpusSuite)
  if(corpusKind STREQUAL "matrix")
    list(GET corpusFields 3 corpusPerEntry)
    string(REPLACE "primestruct.program_matrix." "" corpusShort "${corpusSuite}")
    set(corpusCases "")
    foreach(entry IN LISTS PrimeStructProgramMatrixCaseCounts)
      if(entry MATCHES "^${corpusShort}=([0-9]+)$")
        set(corpusCases "${CMAKE_MATCH_1}")
      endif()
    endforeach()
    if(corpusCases STREQUAL "")
      message(FATAL_ERROR "corpus suite ${corpusSuite} has no case count in PrimeStructProgramMatrixCaseCounts")
    endif()
    foreach(index RANGE 1 ${corpusCases})
      set(corpusEntryRuns ${corpusPerEntry})
      foreach(entry IN LISTS PrimeStructVmThreadsCorpusRunsPerEntry)
        if(entry MATCHES "^${corpusShort}_${index}=([0-9]+)$")
          set(corpusEntryRuns "${CMAKE_MATCH_1}")
        endif()
      endforeach()
      primeStructAddCorpusRounds("PrimeStruct_vm_threads_corpus_${corpusShort}_${index}" ${corpusEntryRuns}
        $<TARGET_FILE:PrimeStruct_program_matrix_tests> "--test-suite=${corpusSuite}" "--order-by=file"
        "--first=${index}" "--last=${index}")
    endforeach()
  elseif(corpusKind STREQUAL "cases")
    list(GET corpusFields 3 corpusCaseName)
    math(EXPR primeStructCorpusCaseIndex "${primeStructCorpusCaseIndex} + 1")
    primeStructSelectDoctestTarget(corpusTarget "${corpusSuite}")
    primeStructAddCorpusRounds("PrimeStruct_vm_threads_corpus_cases_${primeStructCorpusCaseIndex}"
      ${PrimeStructVmThreadsCorpusCaseRepeatsPerEntry}
      $<TARGET_FILE:${corpusTarget}> "--test-suite=${corpusSuite}" "--test-case=${corpusCaseName}"
      "--order-by=file")
  endif()
endforeach()
add_test(
  NAME PrimeStruct_vm_threads_corpus_registration
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/checks/check_vm_threads_corpus.py --root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_vm_threads_corpus_registration PROPERTIES TIMEOUT 60)
add_test(
  NAME PrimeStruct_vm_threads_corpus_registration_self_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_vm_threads_corpus.py
          --repo-root ${CMAKE_SOURCE_DIR}
)
set_tests_properties(PrimeStruct_vm_threads_corpus_registration_self_test PROPERTIES TIMEOUT 60)
addPrimeStructSuiteRegistration(
  PrimeStruct_program_matrix_suite_registration
  PrimeStruct_program_matrix_tests
  expected_program_matrix_doctest_suites.txt
  ${PrimeStructProgramMatrixTestSuites}
)
addPrimeStructSuiteRegistration(
  PrimeStruct_backend_ir_suite_registration
  PrimeStruct_backend_ir_tests
  expected_backend_ir_doctest_suites.txt
  ${PrimeStructBackendIrTestSuites}
)
addPrimeStructSuiteRegistration(
  PrimeStruct_backend_runtime_suite_registration
  PrimeStruct_backend_runtime_tests
  expected_backend_runtime_doctest_suites.txt
  ${PrimeStructBackendRuntimeTestSuites}
)
addPrimeStructSuiteRegistration(
  PrimeStruct_compile_run_suite_registration
  PrimeStruct_compile_run_tests
  expected_compile_run_doctest_suites.txt
  ${PrimeStructCompileRunSuites}
)
addPrimeStructSuiteRegistration(
  PrimeStruct_parser_suite_registration
  PrimeStruct_parser_tests
  expected_parser_doctest_suites.txt
  ${PrimeStructParserTestSuites}
)
addPrimeStructSuiteRegistration(
  PrimeStruct_semantics_suite_registration
  PrimeStruct_semantics_tests
  expected_semantics_doctest_suites.txt
  ${PrimeStructSemanticsTestSuites}
)
addPrimeStructSuiteRegistration(
  PrimeStruct_text_filter_suite_registration
  PrimeStruct_text_filter_tests
  expected_text_filter_doctest_suites.txt
  ${PrimeStructTextFilterTestSuites}
)
if(TARGET PrimeStruct_lsp_tests)
  primestructWatchedCommand(lspTestCommand 300 $<TARGET_FILE:PrimeStruct_lsp_tests>
                            "--test-suite=primestruct.lsp.server" "--order-by=file")
  add_test(NAME "PrimeStruct_lsp_server" COMMAND ${lspTestCommand})
  set_tests_properties("PrimeStruct_lsp_server" PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endif()
if(TARGET PrimeStruct_compiler_fuzz_tests)
  primestructWatchedCommand(compilerFuzzTestCommand 60 $<TARGET_FILE:PrimeStruct_compiler_fuzz_tests>
                            "--test-suite=primestruct.misc.compiler_fuzz" "--order-by=file")
  add_test(NAME "PrimeStruct_compiler_fuzz" COMMAND ${compilerFuzzTestCommand})
  set_tests_properties("PrimeStruct_compiler_fuzz" PROPERTIES TIMEOUT 60 LABELS "parallel-safe")
endif()

