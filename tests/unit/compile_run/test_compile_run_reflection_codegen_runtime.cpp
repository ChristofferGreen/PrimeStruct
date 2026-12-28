#include "test_compile_run_helpers.h"
#include "test_compile_run_reflection_codegen_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.reflection_codegen");

TEST_CASE("reflection codegen helper runtime stays aligned across backends") {
  const std::string source = reflectionCodegenRuntimeSource();
  const std::string srcPath = writeTemp("compile_reflection_codegen_runtime.prime", source);
  const std::string expectedOut = "/Pair {\n  x\n  y\n}\n";

  const std::string vmOutPath = (testScratchPath("") / "primec_reflection_codegen_vm.out.txt").string();
  const std::string vmCmd =
      "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main > " + quoteShellArg(vmOutPath);
  CHECK(runCommand(vmCmd) == 7);
  CHECK(readFile(vmOutPath) == expectedOut);

  const std::string exePath = (testScratchPath("") / "primec_reflection_codegen_exe").string();
  const std::string exeCompileCmd =
      "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  const std::string exeOutPath =
      (testScratchPath("") / "primec_reflection_codegen_exe.out.txt").string();
  const std::string exeRunCmd = quoteShellArg(exePath) + " > " + quoteShellArg(exeOutPath);
  CHECK(runCommand(exeRunCmd) == 7);
  CHECK(readFile(exeOutPath) == expectedOut);

  const std::string nativePath = (testScratchPath("") / "primec_reflection_codegen_native").string();
  const std::string nativeCompileCmd =
      "./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  const std::string nativeOutPath =
      (testScratchPath("") / "primec_reflection_codegen_native.out.txt").string();
  const std::string nativeRunCmd = quoteShellArg(nativePath) + " > " + quoteShellArg(nativeOutPath);
  CHECK(runCommand(nativeRunCmd) == 7);
  CHECK(readFile(nativeOutPath) == expectedOut);
}

TEST_CASE("reflection compare helper runtime stays aligned across backends") {
  const std::string source = R"(
[struct reflect generate(Compare)]
Pair() {
  [i32] x{0i32}
  [i32] y{0i32}
}

[return<int>]
main() {
  [Pair] low{Pair{[x] 1i32, [y] 2i32}}
  [Pair] mid{Pair{[x] 1i32, [y] 5i32}}
  [Pair] high{Pair{[x] 2i32, [y] 0i32}}
  [i32 mut] score{0i32}
  if(less_than(/Pair/Compare(low, mid), 0i32), then() { assign(score, plus(score, 1i32)) }, else() { })
  if(greater_than(/Pair/Compare(high, mid), 0i32), then() { assign(score, plus(score, 2i32)) }, else() { })
  if(equal(/Pair/Compare(low, low), 0i32), then() { assign(score, plus(score, 4i32)) }, else() { })
  return(score)
}
)";
  const std::string srcPath = writeTemp("compile_reflection_compare_runtime.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 7);

  const std::string exePath = (testScratchPath("") / "primec_reflection_compare_exe").string();
  const std::string exeCompileCmd =
      "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 7);

  const std::string nativePath = (testScratchPath("") / "primec_reflection_compare_native").string();
  const std::string nativeCompileCmd =
      "./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 7);
}

TEST_CASE("reflection hash64 helper runtime stays aligned across backends") {
  const std::string source = R"(
[struct reflect generate(Hash64)]
Pair() {
  [i32] x{0i32}
  [i32] y{0i32}
}

[return<int>]
main() {
  [Pair] first{Pair{[x] 3i32, [y] 5i32}}
  [Pair] same{Pair{[x] 3i32, [y] 5i32}}
  [Pair] swapped{Pair{[x] 5i32, [y] 3i32}}
  [u64] firstHash{/Pair/Hash64(first)}
  [u64] sameHash{/Pair/Hash64(same)}
  [u64] swappedHash{/Pair/Hash64(swapped)}
  [bool] sameOk{equal(firstHash, sameHash)}
  [bool] orderOk{not_equal(firstHash, swappedHash)}
  return(if(and(sameOk, orderOk), then() { 7i32 }, else() { 3i32 }))
}
)";
  const std::string srcPath = writeTemp("compile_reflection_hash64_runtime.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 7);

  const std::string exePath = (testScratchPath("") / "primec_reflection_hash64_exe").string();
  const std::string exeCompileCmd =
      "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 7);

  const std::string nativePath = (testScratchPath("") / "primec_reflection_hash64_native").string();
  const std::string nativeCompileCmd =
      "./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 7);
}

TEST_CASE("reflection clear helper runtime stays aligned across backends") {
  const std::string source = R"(
[struct reflect generate(Clear, Default, Compare)]
Pair() {
  [i32] x{1i32}
  [i32] y{2i32}
}

[return<int>]
main() {
  [Pair mut] value{Pair{[x] 9i32, [y] 8i32}}
  /Pair/Clear(value)
  return(if(equal(/Pair/Compare(value, /Pair/Default()), 0i32), then() { 7i32 }, else() { 3i32 }))
}
)";
  const std::string srcPath = writeTemp("compile_reflection_clear_runtime.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 7);

  const std::string exePath = (testScratchPath("") / "primec_reflection_clear_exe").string();
  const std::string exeCompileCmd =
      "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 7);

  const std::string nativePath = (testScratchPath("") / "primec_reflection_clear_native").string();
  const std::string nativeCompileCmd =
      "./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 7);
}

TEST_CASE("reflection validate helper runtime stays aligned across backends") {
  const std::string source = R"(
[struct reflect generate(Validate)]
Pair() {
  [i32] x{0i32}
  [i32] y{0i32}
}

[return<int>]
main() {
  [Pair] value{Pair{[x] 1i32, [y] 2i32}}
  return(if(Result.error(/Pair/Validate(value)), then() { 3i32 }, else() { 7i32 }))
}
)";
  const std::string srcPath = writeTemp("compile_reflection_validate_runtime.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 7);

  const std::string exePath = (testScratchPath("") / "primec_reflection_validate_exe").string();
  const std::string exeCompileCmd =
      "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 7);

  const std::string nativePath = (testScratchPath("") / "primec_reflection_validate_native").string();
  const std::string nativeCompileCmd =
      "./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 7);
}

TEST_CASE("reflection serde helper runtime stays aligned across backends") {
  const std::string source = R"(
[struct reflect generate(Serialize, Deserialize, Equal)]
Pair() {
  [i32] x{0i32}
  [i32] y{0i32}
}

[return<int>]
main() {
  [Pair] source{Pair{[x] 4i32, [y] 9i32}}
  [array<u64>] encoded{/Pair/Serialize(source)}
  [Pair mut] decoded{Pair{}}
  [bool] decodeFailed{Result.error(/Pair/Deserialize(decoded, encoded))}
  return(if(or(decodeFailed, not(/Pair/Equal(source, decoded))), then() { 3i32 }, else() { 7i32 }))
}
)";
  const std::string srcPath = writeTemp("compile_reflection_serialize_deserialize.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 7);

  const std::string exePath =
      (testScratchPath("") / "primec_reflection_serialize_deserialize_exe").string();
  const std::string exeCompileCmd = "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " +
                                    quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(exePath) == 7);

  const std::string nativePath =
      (testScratchPath("") / "primec_reflection_serialize_deserialize_native").string();
  const std::string nativeCompileCmd = "./primec --emit=native " + quoteShellArg(srcPath) + " -o " +
                                       quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(nativePath) == 7);
}

TEST_CASE("reflection SoaSchema helper runtime stays aligned across backends") {
  const std::string source = R"(
import /std/collections/soa_storage/*

[struct reflect generate(SoaSchema)]
Pair() {
  [i32] x{0i32}
  [private bool] ok{true}
  [static i32] shared{9i32}
}

[return<int>]
main() {
  [i32 mut] score{0i32}
  [i32 mut] index{0i32}
  if(equal(/Pair/SoaSchemaFieldCount(), 2i32), then() { assign(score, plus(score, 1i32)) }, else() { })
  if(equal(/Pair/SoaSchemaFieldName(index).count(), 1i32), then() { assign(score, plus(score, 2i32)) }, else() { })
  if(equal(/Pair/SoaSchemaFieldOffset(index), 0i32), then() { assign(score, plus(score, 4i32)) }, else() { })
  increment(index)
  if(equal(/Pair/SoaSchemaFieldType(index).count(), 4i32), then() { assign(score, plus(score, 8i32)) }, else() { })
  if(equal(/Pair/SoaSchemaFieldVisibility(index).count(), 7i32),
     then() { assign(score, plus(score, 16i32)) },
     else() { })
  if(equal(/Pair/SoaSchemaFieldOffset(index), 4i32), then() { assign(score, plus(score, 32i32)) }, else() { })
  if(equal(/Pair/SoaSchemaElementStride(), 8i32), then() { assign(score, plus(score, 64i32)) }, else() { })
  return(score)
}
)";
  const std::string srcPath = writeTemp("compile_reflection_soa_schema_runtime.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 127);

  const std::string exePath = (testScratchPath("") / "primec_reflection_soa_schema_exe").string();
  const std::string exeCompileCmd =
      "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 127);

  const std::string nativePath = (testScratchPath("") / "primec_reflection_soa_schema_native").string();
  const std::string nativeCompileCmd =
      "./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 127);
}

TEST_CASE("reflection SoaSchema chunk helper runtime stays aligned across backends") {
  const std::string source = R"(
import /std/collections/soa_storage/*

[struct reflect generate(SoaSchema)]
Wide() {
  [i32] f0{0i32}
  [i32] f1{0i32}
  [i32] f2{0i32}
  [i32] f3{0i32}
  [i32] f4{0i32}
  [i32] f5{0i32}
  [i32] f6{0i32}
  [i32] f7{0i32}
  [i32] f8{0i32}
  [i32] f9{0i32}
  [i32] f10{0i32}
  [i32] f11{0i32}
  [i32] f12{0i32}
  [i32] f13{0i32}
  [i32] f14{0i32}
  [i32] f15{0i32}
  [i32] f16{0i32}
}

[return<int>]
main() {
  [i32 mut] score{0i32}
  if(equal(/Wide/SoaSchemaChunkCount(), 2i32), then() { assign(score, plus(score, 1i32)) }, else() { })
  if(equal(/Wide/SoaSchemaChunkFieldStart(0i32), 0i32), then() { assign(score, plus(score, 2i32)) }, else() { })
  if(equal(/Wide/SoaSchemaChunkFieldCount(0i32), 16i32), then() { assign(score, plus(score, 4i32)) }, else() { })
  if(equal(/Wide/SoaSchemaChunkFieldStart(1i32), 16i32), then() { assign(score, plus(score, 8i32)) }, else() { })
  if(equal(/Wide/SoaSchemaChunkFieldCount(1i32), 1i32), then() { assign(score, plus(score, 16i32)) }, else() { })
  if(equal(/Wide/SoaSchemaChunkFieldCount(2i32), 0i32), then() { assign(score, plus(score, 32i32)) }, else() { })
  if(equal(/Wide/SoaSchemaElementStride(), 68i32), then() { assign(score, plus(score, 64i32)) }, else() { })
  return(score)
}
)";
  const std::string srcPath = writeTemp("compile_reflection_soa_schema_chunk_runtime.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 127);

  const std::string exePath = (testScratchPath("") / "primec_reflection_soa_schema_chunk_exe").string();
  const std::string exeCompileCmd =
      "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 127);

  const std::string nativePath = (testScratchPath("") / "primec_reflection_soa_schema_chunk_native").string();
  const std::string nativeCompileCmd =
      "./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 127);
}

// The SoaSchema storage program, built and run once per backend: a case (and so a CTest shard) per backend, since the
// three builds together took 183 s in a loaded gate. Each case writes its own source file, so shards running at the
// same time do not share one.
static std::string writeSoaSchemaStorageSource(const std::string &backend) {
  const std::string source = R"(
import /std/collections/soa_storage/*

[struct reflect generate(SoaSchema)]
Wide() {
  [i32] f0{0i32}
  [i32] f1{0i32}
  [i32] f2{0i32}
  [i32] f3{0i32}
  [i32] f4{0i32}
  [i32] f5{0i32}
  [i32] f6{0i32}
  [i32] f7{0i32}
  [i32] f8{0i32}
  [i32] f9{0i32}
  [i32] f10{0i32}
  [i32] f11{0i32}
  [i32] f12{0i32}
  [i32] f13{0i32}
  [i32] f14{0i32}
  [i32] f15{0i32}
  [i32] f16{0i32}
}

[return<int> effects(heap_alloc)]
main() {
  [/Wide/SoaSchemaStorage mut] storage{/Wide/SoaSchemaStorageNew()}
  [i32 mut] score{0i32}
  if(equal(/Wide/SoaSchemaStorageCount(storage), 0i32), then() { assign(score, plus(score, 1i32)) }, else() { })
  if(equal(/Wide/SoaSchemaStorageCapacity(storage), 0i32), then() { assign(score, plus(score, 2i32)) }, else() { })
  /Wide/SoaSchemaStorageReserve(storage, 5i32)
  if(equal(/Wide/SoaSchemaStorageCapacity(storage), 5i32), then() { assign(score, plus(score, 4i32)) }, else() { })
  if(equal(/std/collections/soa_storage/soaColumnCapacity<i32>(storage.chunk0.__pack_columns_0), 5i32), then() { assign(score, plus(score, 8i32)) }, else() { })
  if(equal(/std/collections/soa_storage/soaColumnCapacity<i32>(storage.chunk0.__pack_columns_15), 5i32), then() { assign(score, plus(score, 16i32)) }, else() { })
  if(equal(/std/collections/soa_storage/soaColumnCapacity<i32>(storage.chunk1), 5i32), then() { assign(score, plus(score, 32i32)) }, else() { })
  /Wide/SoaSchemaStorageClear(storage)
  if(equal(/Wide/SoaSchemaStorageCount(storage), 0i32), then() { assign(score, plus(score, 64i32)) }, else() { })
  return(score)
}
)";
  // TODO-4767 (fixed): drop() is deliberately restricted to
  // uninitialized<T> storage; `storage` here is an ordinary mut local
  // (constructed via SoaSchemaStorageNew(), not the uninitialized<T>
  // init/take idiom), so it never needed an explicit drop() call - the
  // original source's trailing `drop(storage)` was stale. Removing it
  // restores the originally-intended passing behavior on all backends.
  return writeTemp("compile_reflection_soa_schema_storage_runtime_" + backend + ".prime", source);
}

TEST_CASE("reflection SoaSchema storage helper runtime stays aligned across backends") {
  const std::string srcPath = writeSoaSchemaStorageSource("vm");
  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == 127);
}

TEST_CASE("reflection SoaSchema storage helper runtime stays aligned across backends on exe") {
  const std::string srcPath = writeSoaSchemaStorageSource("exe");
  const std::string exePath = (testScratchPath("") / "primec_reflection_soa_schema_storage_exe").string();
  const std::string exeCompileCmd = "./primec --emit=exe " + quoteShellArg(srcPath) + " -o " +
                                    quoteShellArg(exePath) + " --entry /main";
  CHECK(runCommand(exeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 127);
}

TEST_CASE("reflection SoaSchema storage helper runtime stays aligned across backends on native") {
  const std::string srcPath = writeSoaSchemaStorageSource("native");
  const std::string nativePath = (testScratchPath("") / "primec_reflection_soa_schema_storage_native").string();
  const std::string nativeCompileCmd = "./primec --emit=native " + quoteShellArg(srcPath) + " -o " +
                                       quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCompileCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 127);
}

// The size of the SoaSchema storage program, the guard for its exe build time (19 s before, about 3 s
// after). Inlined struct-returning calls lowered each `return` twice (an unreachable copy, doubling at each level), a
// body ending in `return` ran its destructors twice in the code, the stdlib re-checked shapes it had checked, `panic`
// was inlined at every site on exe, and the exe emitter wrote nine to thirty lines per instruction. Before:
// exe IR 172397 instructions, VM 101461, 44.9 MB of C++.
static size_t loweredInstructionCount(const std::string &emitKind, const std::string &srcPath) {
  const std::string dumpPath =
      (testScratchPath("") / ("primec_reflection_soa_schema_storage_ir_" + emitKind + ".txt"))
          .string();
  const std::string dumpCmd = "./primec --emit=" + emitKind + " --dump-stage ir-lowered " +
                              quoteShellArg(srcPath) + " --entry /main > " +
                              quoteShellArg(dumpPath);
  if (runCommand(dumpCmd) != 0) {
    return 0;
  }
  std::istringstream lines(readFile(dumpPath));
  std::string line;
  size_t total = 0;
  const std::string marker = " instructions=";
  while (std::getline(lines, line)) {
    if (line.rfind("function ", 0) != 0) {
      continue;
    }
    const size_t at = line.find(marker);
    if (at != std::string::npos) {
      total += static_cast<size_t>(std::stoull(line.substr(at + marker.size())));
    }
  }
  return total;
}

TEST_CASE("reflection SoaSchema storage program lowers and emits within a size budget") {
  const std::string srcPath = writeSoaSchemaStorageSource("size");
  const size_t exeInstructions = loweredInstructionCount("exe", srcPath);
  CHECK(exeInstructions > 0u);
  CHECK(exeInstructions < 60000u);
  const size_t vmInstructions = loweredInstructionCount("vm", srcPath);
  CHECK(vmInstructions > 0u);
  CHECK(vmInstructions < 50000u);

  const std::string cppPath =
      (testScratchPath("") / "primec_reflection_soa_schema_storage_size.cpp").string();
  const std::string cppCmd = "./primec --emit=cpp " + quoteShellArg(srcPath) + " -o " +
                             quoteShellArg(cppPath) + " --entry /main";
  CHECK(runCommand(cppCmd) == 0);
  const size_t cppBytes = readFile(cppPath).size();
  CHECK(cppBytes > 0u);
  CHECK(cppBytes < 8000000u);
}

// A one-field storage (a single `SoaColumn<T>` chunk) failed to lower on every backend.
TEST_CASE("reflection SoaSchema storage with one field runs on vm, native and exe") {
  const std::string source = R"(
import /std/collections/soa_storage/*

[struct reflect generate(SoaSchema)]
One() {
  [i32] f0{0i32}
}

[return<int> effects(heap_alloc)]
main() {
  [/One/SoaSchemaStorage mut] storage{/One/SoaSchemaStorageNew()}
  [i32 mut] score{0i32}
  if(equal(/One/SoaSchemaStorageCount(storage), 0i32), then() { assign(score, plus(score, 1i32)) }, else() { })
  /One/SoaSchemaStorageReserve(storage, 5i32)
  if(equal(/One/SoaSchemaStorageCapacity(storage), 5i32), then() { assign(score, plus(score, 2i32)) }, else() { })
  if(equal(/std/collections/soa_storage/soaColumnCapacity<i32>(storage.chunk0), 5i32), then() { assign(score, plus(score, 4i32)) }, else() { })
  /One/SoaSchemaStorageClear(storage)
  if(equal(/One/SoaSchemaStorageCount(storage), 0i32), then() { assign(score, plus(score, 8i32)) }, else() { })
  return(score)
}
)";
  const std::string srcPath =
      writeTemp("compile_reflection_soa_schema_storage_one_field.prime", source);
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main") == 15);

  const std::string nativePath =
      (testScratchPath("") / "primec_reflection_soa_schema_storage_one_native").string();
  CHECK(runCommand("./primec --emit=native " + quoteShellArg(srcPath) + " -o " +
                   quoteShellArg(nativePath) + " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == 15);

  const std::string exePath =
      (testScratchPath("") / "primec_reflection_soa_schema_storage_one_exe").string();
  CHECK(runCommand("./primec --emit=exe " + quoteShellArg(srcPath) + " -o " +
                   quoteShellArg(exePath) + " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(exePath)) == 15);
}

TEST_CASE("exe and optexe print a string literal byte for byte") {
  // NUL, a trigraph start, a tab, a quote and every byte from 0x80 to 0xFF: the two C++ emitters
  // share one literal escaper, so both write all of them (the exe emitter used to copy NUL and the
  // high bytes raw, which cut the literal at the NUL).
  std::string highBytes;
  for (int byte = 0x80; byte <= 0xFF; ++byte) {
    highBytes.push_back(static_cast<char>(byte));
  }
  const std::string source = std::string("[effects(io_out), return<int>]\nmain() {\n") +
                             "  print_line(\"a\\0b ?\?= \\t \\\" " + highBytes + " z\"utf8)\n" +
                             "  return(0i32)\n}\n";
  const std::string srcPath = writeTemp("compile_c_string_literal_bytes.prime", source);
  const std::string expected =
      std::string("a") + std::string(1, '\0') + "b ?\?= \t \" " + highBytes + " z\n";
  for (const char *kind : {"exe", "optexe"}) {
    const std::string exePath =
        (testScratchPath("") / (std::string("primec_c_string_literal_") + kind)).string();
    CHECK(runCommand(std::string("./primec --emit=") + kind + " " + quoteShellArg(srcPath) +
                     " -o " + quoteShellArg(exePath) + " --entry /main") == 0);
    const std::string outPath = exePath + ".out.txt";
    CHECK(runCommand(quoteShellArg(exePath) + " > " + quoteShellArg(outPath)) == 0);
    CHECK(readFile(outPath) == expected);
  }
}

TEST_SUITE_END();
