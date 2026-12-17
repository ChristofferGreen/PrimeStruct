#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/ir/IrCfg.h"
#include "primec/ir/IrModulePrinter.h"
#include "primec/ir/IrSerializer.h"
#include "primec/ir/IrValidation.h"
#include "primec/support/ProcessRunner.h"
#include "tests/support/TestScratch.h"

#include "test_ir_optimizer_helpers.h"

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.width_memory");

// LoadWidth and StoreWidth (PSIR v46, v47 added AddressOfLocalBytes) read and write memory at the real width of an IrForeignValueKind. No lowering
// produces them yet, so these tests build the IR by hand.

using optimizer_test::assemble;
using optimizer_test::moduleOf;
using primec::IrForeignValueKind;
using primec::IrOpcode;

namespace {

uint64_t kindImm(IrForeignValueKind kind) {
  return static_cast<uint64_t>(kind);
}

// A write of `value` at `offset` bytes into the buffer in local 0 (not when `loadOnly`), then a read of it compared
// with `expected`. A float is compared as a float.
struct Check {
  IrForeignValueKind kind;
  uint64_t offset;
  uint64_t value;    // the slot pushed for the store
  uint64_t expected; // the slot the load must give
  bool isFloat32 = false;
  bool isFloat64 = false;
  bool loadOnly = false;
};

uint64_t float32Bits(float value) {
  return std::bit_cast<uint32_t>(value);
}

// malloc(64) into local 0, every check, free, return 0; check k fails with the exit code k + 1.
primec::IrModule widthModule(const std::vector<Check> &checks) {
  std::vector<primec::IrInstruction> code;
  std::vector<size_t> jumps;
  auto push = [&](IrOpcode op, uint64_t imm = 0) { code.push_back({op, imm}); };
  push(IrOpcode::PushI64, 64);
  push(IrOpcode::CallForeign, 0);
  push(IrOpcode::StoreLocal, 0);
  for (const Check &check : checks) {
    if (!check.loadOnly) {
      push(IrOpcode::LoadLocal, 0);
      push(IrOpcode::PushI64, check.offset);
      push(IrOpcode::AddI64);
      push(check.isFloat64   ? IrOpcode::PushF64
           : check.isFloat32 ? IrOpcode::PushF32
                             : IrOpcode::PushI64,
           check.value);
      push(IrOpcode::StoreWidth, kindImm(check.kind));
      push(IrOpcode::Pop);
    }
    push(IrOpcode::LoadLocal, 0);
    push(IrOpcode::PushI64, check.offset);
    push(IrOpcode::AddI64);
    push(IrOpcode::LoadWidth, kindImm(check.kind));
    push(check.isFloat64   ? IrOpcode::PushF64
         : check.isFloat32 ? IrOpcode::PushF32
                           : IrOpcode::PushI64,
         check.expected);
    push(check.isFloat64   ? IrOpcode::CmpEqF64
         : check.isFloat32 ? IrOpcode::CmpEqF32
                           : IrOpcode::CmpEqI64);
    jumps.push_back(code.size());
    push(IrOpcode::JumpIfZero);
  }
  push(IrOpcode::LoadLocal, 0);
  push(IrOpcode::CallForeign, 1);
  push(IrOpcode::PushI32, 0);
  push(IrOpcode::ReturnI32);
  for (size_t i = 0; i < jumps.size(); ++i) {
    code[jumps[i]].imm = code.size();
    push(IrOpcode::PushI32, i + 1);
    push(IrOpcode::ReturnI32);
  }
  primec::IrModule module = moduleOf(std::move(code));
  primec::IrForeignImport allocate;
  allocate.abi = "c";
  allocate.symbol = "malloc";
  allocate.header = "stdlib.h";
  allocate.parameters = {IrForeignValueKind::U64};
  allocate.returnKind = IrForeignValueKind::Pointer;
  module.foreignImports.push_back(allocate);
  primec::IrForeignImport release;
  release.abi = "c";
  release.symbol = "free";
  release.header = "stdlib.h";
  release.parameters = {IrForeignValueKind::Pointer};
  release.parameterPointees = {""};
  release.returnKind = IrForeignValueKind::Void;
  module.foreignImports.push_back(release);
  return module;
}

// The exit code of `module` run as an optimized C++ executable (-1 when it did not exit).
int runOptexe(const primec::IrModule &module, const char *name) {
  std::string error;
  REQUIRE_MESSAGE(primec::validateIrModule(module, primec::IrValidationTarget::OptCpp, error),
                  error);
  std::string source;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSource(module, source, error), error);
  const std::filesystem::path dir = primec::testing::testScratchPath(name);
  std::filesystem::create_directories(dir);
  const std::filesystem::path cppPath = dir / "main.cpp";
  const std::filesystem::path binary = dir / "main.bin";
  std::ofstream(cppPath) << source;
  REQUIRE(primec::compileCppExecutableOptimized(primec::systemProcessRunner(), cppPath, binary, 1));
  const int status = std::system(("'" + binary.string() + "'").c_str());
#if defined(__unix__) || defined(__APPLE__)
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  return status;
#endif
}

} // namespace

TEST_CASE("the new opcodes round trip through the serializer and v45 modules still load") {
  primec::IrModule module = moduleOf(assemble({"PushI64 0", "LoadWidth 3", "ReturnI32"}));
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
  primec::IrModule back;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
  CHECK(back.schemaVersion == primec::IrSchemaVersion);
  CHECK(primec::IrSchemaVersion >= 47u);
  REQUIRE(back.functions[0].instructions.size() == 3);
  CHECK(back.functions[0].instructions[1].op == IrOpcode::LoadWidth);
  CHECK(back.functions[0].instructions[1].imm == 3);

  // A module without them is the same bytes in every schema from v45 on: it loads as v45.
  const primec::IrModule plain = moduleOf(assemble({"PushI32 7", "ReturnI32"}));
  REQUIRE_MESSAGE(primec::serializeIr(plain, bytes, error), error);
  bytes[4] = 45;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
  CHECK(back.schemaVersion == 45u);

  // The same bytes of a module that uses them are refused as v45: the opcodes did not exist.
  REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
  bytes[4] = 45;
  CHECK_FALSE(primec::deserializeIr(bytes, back, error));
  CHECK(error.find("unsupported IR opcode") != std::string::npos);
}

TEST_CASE("the printer names the opcodes and the stack effect follows the instruction") {
  const primec::IrModule module = moduleOf(assemble({"PushI64 0", "LoadWidth 3", "ReturnI32"}));
  CHECK(primec::formatIrModule(module).find("LoadWidth i32") != std::string::npos);
  primec::IrStackEffect effect;
  REQUIRE(primec::computeIrStackEffect({IrOpcode::LoadWidth, 3}, module, effect));
  CHECK(effect.pops == 1);
  CHECK(effect.pushes == 1);
  REQUIRE(primec::computeIrStackEffect({IrOpcode::StoreWidth, 3}, module, effect));
  CHECK(effect.pops == 2);
  CHECK(effect.pushes == 1);
}

TEST_CASE(
    "validation accepts the opcodes for any, serialized and optcpp targets and names the others") {
  const primec::IrModule module = moduleOf(assemble(
      {"PushI64 0", "PushI64 5", "StoreWidth 3", "Pop", "PushI64 0", "LoadWidth 3", "ReturnI32"}));
  for (const primec::IrValidationTarget target : {primec::IrValidationTarget::Any,
                                                  primec::IrValidationTarget::Serialized,
                                                  primec::IrValidationTarget::OptCpp}) {
    std::string error;
    CHECK_MESSAGE(primec::validateIrModule(module, target, error), error);
  }
  struct Case {
    primec::IrValidationTarget target;
    const char *message;
  };
  for (const Case &item :
       {Case{primec::IrValidationTarget::Vm, "StoreWidth is not supported on the vm yet"},
        Case{primec::IrValidationTarget::Native,
             "StoreWidth is not supported on the native backend yet"},
        Case{primec::IrValidationTarget::Cpp,
             "StoreWidth is not supported on the simple C++ emitters yet"},
        Case{primec::IrValidationTarget::Wasm, "StoreWidth"},
        Case{primec::IrValidationTarget::WasmBrowser, "StoreWidth"},
        Case{primec::IrValidationTarget::Glsl, "unsupported opcode for glsl target"}}) {
    std::string error;
    CHECK_FALSE(primec::validateIrModule(module, item.target, error));
    CHECK_MESSAGE(error.find(item.message) != std::string::npos, error);
  }
}

TEST_CASE("validation rejects a memory kind that is void or out of range") {
  for (const char *text : {"LoadWidth 0", "LoadWidth 13"}) {
    const primec::IrModule module = moduleOf(assemble({"PushI64 0", text, "ReturnI32"}));
    std::string error;
    CHECK_FALSE(primec::validateIrModule(module, primec::IrValidationTarget::OptCpp, error));
    CHECK_MESSAGE(error.find("LoadWidth has an invalid memory kind") != std::string::npos, error);
  }
}

TEST_CASE("optexe reads and writes every width in place and leaves the neighbours alone") {
  const std::vector<Check> checks = {
      {IrForeignValueKind::I8, 1, static_cast<uint64_t>(-128), static_cast<uint64_t>(-128)},
      {IrForeignValueKind::U8, 0, 300, 44},
      {IrForeignValueKind::I16, 2, static_cast<uint64_t>(-32768), static_cast<uint64_t>(-32768)},
      {IrForeignValueKind::U16, 4, 65535, 65535},
      {IrForeignValueKind::U32, 8, 4294967295ull, 4294967295ull},
      {IrForeignValueKind::I32,
       12,
       static_cast<uint64_t>(-2147483648ll),
       static_cast<uint64_t>(-2147483648ll)},
      {IrForeignValueKind::I64, 16, static_cast<uint64_t>(-1), static_cast<uint64_t>(-1)},
      {IrForeignValueKind::Bool, 24, 7, 1},
      {IrForeignValueKind::U64, 32, 18446744073709551615ull, 18446744073709551615ull},
      {IrForeignValueKind::F32, 40, float32Bits(1.5f), float32Bits(1.5f), true, false},
      {IrForeignValueKind::F64,
       48,
       std::bit_cast<uint64_t>(-2.5),
       std::bit_cast<uint64_t>(-2.5),
       false,
       true},
      // The bytes at 0 and 1 are still what the first two checks left: 0x2C, 0x80.
      {IrForeignValueKind::U16, 0, 0, 0x802C, false, false, true}};
  const primec::IrModule module = widthModule(checks);
  std::string error;
  REQUIRE_MESSAGE(primec::validateIrModule(module, primec::IrValidationTarget::OptCpp, error),
                  error);
  std::string source;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSource(module, source, error), error);
  CHECK(source.find("std::memcpy") != std::string::npos);
  const std::filesystem::path dir = primec::testing::testScratchPath("width_memory");
  std::filesystem::create_directories(dir);
  const std::filesystem::path cppPath = dir / "width.cpp";
  const std::filesystem::path binary = dir / "width.bin";
  std::ofstream(cppPath) << source;
  REQUIRE(primec::compileCppExecutableOptimized(primec::systemProcessRunner(), cppPath, binary, 1));
  const int status = std::system(("'" + binary.string() + "'").c_str());
#if defined(__unix__) || defined(__APPLE__)
  CHECK((WIFEXITED(status) ? WEXITSTATUS(status) : -1) == 0);
#else
  CHECK(status == 0);
#endif
}

// The bytes of a struct kept in locals: local 0 and 1 are zeroed so the frame covers 16 bytes, a u8 and a u32 are
// stored through the machine address of local 0, and the words of the locals show the little-endian layout.
TEST_CASE("optexe gives the machine address of a local's bytes") {
  // local 0 = 0, local 1 = 0; u8 7 at byte 1; u32 0x01020304 at byte 8 (local 1).
  // exit code = (local0 >> 8) + (local1 >> 24) + LoadWidth u8 at byte 9 (= 3): 7 + 1 + 3 = 11.
  const primec::IrModule module = moduleOf(assemble({"PushI64 0",
                                                     "StoreLocal 0",
                                                     "PushI64 0",
                                                     "StoreLocal 1",
                                                     "AddressOfLocalBytes 0",
                                                     "PushI64 1",
                                                     "AddI64",
                                                     "PushI64 7",
                                                     "StoreWidth 5",
                                                     "Pop",
                                                     "AddressOfLocalBytes 0",
                                                     "PushI64 8",
                                                     "AddI64",
                                                     "PushI64 16909060",
                                                     "StoreWidth 7",
                                                     "Pop",
                                                     "LoadLocal 0",
                                                     "PushI64 8",
                                                     "ShrU64",
                                                     "LoadLocal 1",
                                                     "PushI64 24",
                                                     "ShrU64",
                                                     "AddI64",
                                                     "AddressOfLocalBytes 0",
                                                     "PushI64 9",
                                                     "AddI64",
                                                     "LoadWidth 5",
                                                     "AddI64",
                                                     "ReturnI32"}));
  CHECK(runOptexe(module, "local_bytes") == 11);
}

TEST_CASE("AddressOfLocalBytes is named unsupported off the optimized C++ emitters") {
  const primec::IrModule module =
      moduleOf(assemble({"PushI64 0", "StoreLocal 0", "AddressOfLocalBytes 0", "ReturnI64"}));
  struct Case {
    primec::IrValidationTarget target;
    const char *message;
  };
  for (const Case &testCase :
       {Case{primec::IrValidationTarget::Vm, "AddressOfLocalBytes is not supported on the vm yet"},
        Case{primec::IrValidationTarget::Native,
             "AddressOfLocalBytes is not supported on the native backend yet"},
        Case{primec::IrValidationTarget::Cpp,
             "AddressOfLocalBytes is not supported on the simple C++ emitters yet"},
        Case{primec::IrValidationTarget::Wasm, "AddressOfLocalBytes"},
        Case{primec::IrValidationTarget::Glsl, "unsupported opcode"}}) {
    std::string error;
    CHECK_FALSE(primec::validateIrModule(module, testCase.target, error));
    CHECK_MESSAGE(error.find(testCase.message) != std::string::npos, error);
  }
  std::string error;
  CHECK_MESSAGE(primec::validateIrModule(module, primec::IrValidationTarget::OptCpp, error), error);
}

TEST_CASE("AddressOfLocalBytes keeps its local, prints and serializes") {
  const primec::IrModule module =
      moduleOf(assemble({"PushI64 0", "StoreLocal 3", "AddressOfLocalBytes 3", "ReturnI64"}));
  CHECK(primec::formatIrModule(module).find("AddressOfLocalBytes") != std::string::npos);
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
  primec::IrModule back;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
  CHECK(back.functions[0].instructions[2].op == IrOpcode::AddressOfLocalBytes);
  CHECK(back.functions[0].instructions[2].imm == 3);
  primec::IrStackEffect effect;
  REQUIRE(primec::computeIrStackEffect({IrOpcode::AddressOfLocalBytes, 3}, module, effect));
  CHECK(effect.pops == 0);
  CHECK(effect.pushes == 1);

  // The same bytes read as v46 are refused (the opcode did not exist), and a v46 module without it loads unchanged.
  REQUIRE_MESSAGE(primec::serializeIr(module, bytes, error), error);
  bytes[4] = 46;
  CHECK_FALSE(primec::deserializeIr(bytes, back, error));
  CHECK(error.find("unsupported IR opcode") != std::string::npos);
  const primec::IrModule plain = moduleOf(assemble({"PushI32 7", "ReturnI32"}));
  REQUIRE_MESSAGE(primec::serializeIr(plain, bytes, error), error);
  bytes[4] = 46;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, back, error), error);
  CHECK(back.schemaVersion == 46u);
}

TEST_SUITE_END();
