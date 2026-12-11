list(APPEND PrimeStructManagedBackendSuites
  primestruct.ir.pipeline.serialization
  primestruct.ir.pipeline.pointers
  primestruct.ir.pipeline.conversions
  primestruct.ir.pipeline.to_cpp
  primestruct.ir.pipeline.to_glsl
  primestruct.ir.pipeline.validation
  primestruct.vm.debug.session
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.serialization"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  RANGE_FIRST 1
  RANGE_LAST 52
  CASES_PER_SHARD 4
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.serialization"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  RANGE_FIRST 53
  RANGE_LAST 64
  CASES_PER_SHARD 2
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.serialization"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  RANGE_FIRST 65
  RANGE_LAST 104
  CASES_PER_SHARD 4
)

# TODO-5354: cases 105-110 were never registered.
addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.serialization"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  RANGE_FIRST 105
  RANGE_LAST 110
  CASES_PER_SHARD 3
)

# Cases 111-128 (the tail of test_ir_pipeline_serialization_structs.h and
# control-flow inliner tests).
addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.serialization"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  RANGE_FIRST 111
  CASES_PER_SHARD 4
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.pointers"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  CASES_PER_SHARD 3
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  SOURCE_FILE "*test_ir_pipeline_conversions_core.h"
  SHARD_PREFIX "core"
  CASES_PER_SHARD 10
)

# TODO-5303: this file's 10 cases were never matched by any SOURCE_FILE
# group in this suite (a coverage gap letting a real lowering bug -
# "ir lowerer supports map method calls" - go unexercised by CTest
# indefinitely; see docs/roadmap/todo_finished.md). core.h's TOTAL_CASES above was
# also silently stale (21 vs. the file's real 23 cases) until this same
# audit found it.
addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  SOURCE_FILE "*test_ir_pipeline_conversions_method_calls_and_argv.cpp"
  SHARD_PREFIX "method_calls_and_argv"
  CASES_PER_SHARD 10
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  SOURCE_FILE "*test_ir_pipeline_conversions_numbers.cpp"
  SHARD_PREFIX "numbers"
  CASES_PER_SHARD 10
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  SOURCE_FILE "*test_ir_pipeline_conversions_numbers_part2.cpp"
  SHARD_PREFIX "numbers_part2"
  CASES_PER_SHARD 10
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_basics.cpp"
  SHARD_PREFIX "variadic_basics"
  CASES_PER_SHARD 10
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_results.cpp"
  SHARD_PREFIX "variadic_results"
  CASES_PER_SHARD 9
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_file_errors.cpp"
  SHARD_PREFIX "variadic_file_errors"
  CASES_PER_SHARD 6
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_file_handles.cpp"
  SHARD_PREFIX "variadic_file_handles"
  CASES_PER_SHARD 1
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_borrowed_vectors.cpp"
  SHARD_PREFIX "variadic_borrowed_vectors"
  CASES_PER_SHARD 8
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_collection_refs.cpp"
  SHARD_PREFIX "variadic_collection_refs"
  CASES_PER_SHARD 9
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_pointer_refs.cpp"
  SHARD_PREFIX "variadic_pointer_refs"
  CASES_PER_SHARD 8
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_field_refs_and_maps.cpp"
  SHARD_PREFIX "variadic_field_refs_and_maps"
  CASES_PER_SHARD 7
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_pointer_maps.cpp"
  SHARD_PREFIX "variadic_pointer_maps"
  CASES_PER_SHARD 4
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.conversions"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 600
  SOURCE_FILE "*test_ir_pipeline_conversions_variadic_pointer_vectors.cpp"
  SHARD_PREFIX "variadic_pointer_vectors"
  CASES_PER_SHARD 7
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.to_cpp"
  TARGET PrimeStruct_backend_runtime_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  CASES_PER_SHARD 10
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.to_glsl"
  TARGET PrimeStruct_backend_runtime_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  CASES_PER_SHARD 10
)

addPrimeStructManagedDoctestSuite("primestruct.ir.pipeline.validation"
  TARGET PrimeStruct_backend_ir_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  CASES_PER_SHARD 10
)

addPrimeStructManagedDoctestSuite("primestruct.vm.debug.session"
  TARGET PrimeStruct_backend_runtime_tests
  LABEL "parallel-safe"
  TIMEOUT 300
  CASES_PER_SHARD 10
)
