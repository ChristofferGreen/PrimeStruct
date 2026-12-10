list(APPEND PrimeStructManagedCompileRunSuites
  primestruct.compile.run.native_backend.argv
  primestruct.compile.run.native_backend.control
  primestruct.compile.run.native_backend.pointers
  primestruct.compile.run.native_backend.math_numeric
  primestruct.compile.run.native_backend.collections
  primestruct.compile.run.native_backend.imports
  primestruct.compile.run.reflection_codegen
)

addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.argv"
                                  TIMEOUT 300
                                  SHARD_PREFIX "argv"
                                  CASES_PER_SHARD 5)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.control"
                                  TIMEOUT 300
                                  SHARD_PREFIX "control"
                                  CASES_PER_SHARD 4)
addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.pointers"
                                  TIMEOUT 300
                                  SHARD_PREFIX "pointers"
                                  CASES_PER_SHARD 2)


addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.collections"
                                  TIMEOUT 300
                                  SHARD_PREFIX "array_slice"
                                  SOURCE_FILE "*test_compile_run_native_backend_collections.cpp")


addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.imports"
                                  TIMEOUT 300
                                  SHARD_PREFIX "imports"
                                  CASES_PER_SHARD 5)
# TODO-4711: measured ~68.5s real worst case for this shard (single-case
# shards, TOTAL_CASES 27/CASES_PER_SHARD 1; the SoaSchema storage case is three, one
# per backend, since together they took 183 s in a loaded gate; see TODO-4710/TODO-5230
# for the per-compile subprocess cost root cause).
addPrimeStructManagedDoctestSuite("primestruct.compile.run.reflection_codegen"
                                  TIMEOUT 300
                                  SHARD_PREFIX "reflection_codegen"
                                  CASES_PER_SHARD 1)
