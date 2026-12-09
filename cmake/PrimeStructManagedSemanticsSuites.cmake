list(APPEND PrimeStructManagedSemanticsSuites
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
  primestruct.semantics.bindings.control_flow
  primestruct.semantics.bindings.struct_defaults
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
  primestruct.semantics.imports
  primestruct.semantics.lambdas
  primestruct.semantics.struct_methods
  primestruct.semantics.text_views
  primestruct.semantics.type_aliases
  primestruct.semantics.construction_only_fields
  primestruct.semantics.read_only_roots
  primestruct.semantics.maybe
  primestruct.semantics.type_resolution_graph
  primestruct.semantics.move
  primestruct.semantics.intra_body_call_diagnostics
  primestruct.semantics.on_error_handler_shape
  primestruct.semantics.effect_inference
  primestruct.semantics.definition_partitioner
  primestruct.semantics.collection_path_predicates
  primestruct.semantics.type_text
  primestruct.semantics.math_names
  primestruct.semantics.call_names
)

set(PrimeStructManagedSemanticsCommon
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 300
  LABEL "parallel-safe"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.parameters"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 34
  SHARD_PREFIX "parameters"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.return_inference"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 18
  SHARD_PREFIX "return_inference"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.operators"
  ${PrimeStructManagedSemanticsCommon}
  SOURCE_FILE "*test_semantics_entry_operators.cpp"
  RANGE_FIRST 1
  RANGE_LAST 5
  SHARD_PREFIX "matrix_and_shape_rules_core"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.operators"
  ${PrimeStructManagedSemanticsCommon}
  SOURCE_FILE "*test_semantics_entry_operators.cpp"
  RANGE_FIRST 6
  RANGE_LAST 10
  SHARD_PREFIX "matrix_and_shape_rules_shapes"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.operators"
  ${PrimeStructManagedSemanticsCommon}
  SOURCE_FILE "*test_semantics_entry_operators.cpp"
  RANGE_FIRST 11
  RANGE_LAST 15
  SHARD_PREFIX "matrix_and_shape_rules_products"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.operators"
  ${PrimeStructManagedSemanticsCommon}
  SOURCE_FILE "*test_semantics_entry_operators.cpp"
  RANGE_FIRST 16
  RANGE_LAST 27
  CASES_PER_SHARD 5
  SHARD_PREFIX "scalar_and_mixed_numeric_rules"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.operators"
  ${PrimeStructManagedSemanticsCommon}
  SOURCE_FILE "*test_semantics_entry_operators.cpp"
  RANGE_FIRST 28
  RANGE_LAST 30
  SHARD_PREFIX "bitwise"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.math_imports"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 300
  LABEL "parallel-safe"
  TOTAL_CASES 32
  CASES_PER_SHARD 4
  SHARD_PREFIX "math_imports"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.tags"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 16
  SHARD_PREFIX "tags"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.builtins_numeric"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 15
  CASES_PER_SHARD 5
  SHARD_PREFIX "builtins_numeric"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.executions"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 23
  SHARD_PREFIX "executions"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.transforms"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 59
  SHARD_PREFIX "transforms"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.effects"
  ${PrimeStructManagedSemanticsCommon}
  # Override the common 300s TIMEOUT: "generate SoaSchema chunk helpers
  # split wide reflected schemas deterministically"
  # (test_semantics_capabilities_structs_metadata.cpp) exercises reflected
  # SoaSchema generation for a wide struct and measured ~579s standalone -
  # the same non-linear reflected/template-generation cost pattern already
  # documented for SoaColumnsN in TODO-4706/TODO-4713
  # (docs/TestRuntimeOptimization.md), not a hang or test bug.
  TIMEOUT 300
  TOTAL_CASES 119
  SHARD_PREFIX "effects"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.struct_transforms"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 53
  SHARD_PREFIX "struct_transforms"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.builtin_calls"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 26
  SHARD_PREFIX "builtin_calls"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.bindings.core"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 66
  SHARD_PREFIX "bindings_core"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.bindings.pointers"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 132
  SHARD_PREFIX "bindings_pointers"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.bindings.assignments"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 59
  SHARD_PREFIX "bindings_assignments"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.bindings.float_conversions"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 9
  SHARD_PREFIX "bindings_float_conversions"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.bindings.control_flow"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 45
  SHARD_PREFIX "bindings_control_flow"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.bindings.struct_defaults"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 35
  SHARD_PREFIX "bindings_struct_defaults"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.result_helpers"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 300
  LABEL "parallel-safe"
  TOTAL_CASES 111
  CASES_PER_SHARD 2
  SHARD_PREFIX "result_helpers"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.control"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 95
  SHARD_PREFIX "calls_flow_control"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.collections"
  ${PrimeStructManagedSemanticsCommon}
  # Override the common 300s TIMEOUT: this suite's SoaColumnsN (N=2..16)
  # coverage (test_semantics_calls_and_flow_collections_container_error_and_result_helpers.cpp)
  # exercises stdlib templates with up to 16 type parameters, and
  # per-case wall time scales sharply non-linearly with column count
  # (measured: 2-col ~12s, 12-col ~41s, 16-col ~426s standalone, serial,
  # no parallel contention). The worst shard (calls_flow_collections_201_210,
  # which stacks the 13-16 column cases together) measured 1762s total.
  # This is genuine template-monomorphization cost on real production
  # stdlib code, not a hang or test bug - see docs/TestRuntimeOptimization.md
  # (TODO-4706, TODO-4713) for the investigation and the follow-up TODO on
  # the underlying scaling itself. TODO-4712 (grow shard size once
  # cross-test-case pollution is fixed) is the better long-term fix for
  # this blanket override applying to hundreds of otherwise-fast shards.
  TIMEOUT 300
  TOTAL_CASES 1225
  SHARD_PREFIX "calls_flow_collections"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.access"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 46
  SHARD_PREFIX "calls_flow_access"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.named_args"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 15
  SHARD_PREFIX "calls_flow_named_args"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.numeric_builtins"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 30
  CASES_PER_SHARD 5
  SHARD_PREFIX "calls_flow_numeric_builtins"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.comparisons_literals"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 40
  SHARD_PREFIX "calls_flow_comparisons_literals"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.effects"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 167
  SHARD_PREFIX "calls_flow_effects"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.sendable"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 26
  SHARD_PREFIX "calls_flow_sendable"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.pure"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 7
  SHARD_PREFIX "calls_flow_pure"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.atomics"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 9
  SHARD_PREFIX "calls_flow_atomics"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.mutexes"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 9
  SHARD_PREFIX "calls_flow_mutexes"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.calls_flow.channels"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 8
  SHARD_PREFIX "calls_flow_channels"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.imports"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 300
  LABEL "parallel-safe"
  TOTAL_CASES 87
  CASES_PER_SHARD 1
  SHARD_PREFIX "imports"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.lambdas"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 51
  SHARD_PREFIX "lambdas"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.struct_methods"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 24
  SHARD_PREFIX "struct_methods"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.text_views"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 15
  SHARD_PREFIX "text_views"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.type_aliases"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 6
  SHARD_PREFIX "type_aliases"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.construction_only_fields"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 9
  SHARD_PREFIX "construction_only_fields"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.read_only_roots"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 27
  SHARD_PREFIX "read_only_roots"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.maybe"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 17
  SHARD_PREFIX "maybe"
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.type_resolution_graph"
  ${PrimeStructManagedSemanticsCommon}
  TOTAL_CASES 169
  SHARD_PREFIX "type_resolution_graph"
)

# TODO-5838: one 23-case entry took 2.4 s alone and timed out (30 s) at
# load 65; the later cases validate through the stdlib import pipeline.
# Shards of three: a shard of five took 18 s in one loaded gate and passed
# 30 s in the next.
addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.move"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 29
  CASES_PER_SHARD 3
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.intra_body_call_diagnostics"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 9
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.on_error_handler_shape"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 3
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.effect_inference"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 10
)

# Sharded: the cases that compile a whole app for two worker counts take seconds each, and the suite as one entry
# did not fit its timeout on a loaded machine.
addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.definition_partitioner"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 24
  CASES_PER_SHARD 3
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.collection_path_predicates"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 4
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.type_text"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 5
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.math_names"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 4
)

addPrimeStructManagedDoctestSuite(
  "primestruct.semantics.call_names"
  TARGET PrimeStruct_semantics_tests
  TIMEOUT 30
  LABEL "parallel-safe"
  TOTAL_CASES 7
)
