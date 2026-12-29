#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaPhiCoalesce.h"
#include "primec/ir/ssa/SsaPrinter.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "primec/runtime/Vm.h"

#include "third_party/doctest.h"

#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.from_psir");

namespace {

using primec::IrFunction;
using primec::IrInstruction;
using primec::IrModule;
using primec::IrOpcode;

IrFunction makeFunction(const std::string &name,
                        std::vector<IrInstruction> instructions,
                        uint32_t parameterCount = 0) {
  IrFunction function;
  function.name = name;
  function.parameterCount = parameterCount;
  function.instructions = std::move(instructions);
  return function;
}

IrModule makeModule(std::vector<IrFunction> functions, int32_t entry = 0) {
  IrModule module;
  module.functions = std::move(functions);
  module.entryIndex = entry;
  return module;
}

// Converts, checks the result with the verifier and returns the printed text.
std::string convert(const IrModule &module, primec::SsaConversionStats *stats = nullptr) {
  primec::SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(module, ssa, error, stats), error);
  std::string verifyError;
  CHECK_MESSAGE(primec::verifySsaModule(ssa, verifyError), verifyError);
  return primec::formatSsaModule(ssa);
}

std::string conversionError(const IrModule &module) {
  primec::SsaModule ssa;
  std::string error;
  CHECK_FALSE(primec::convertPsirToSsa(module, ssa, error));
  return error;
}

// The function converted back with the operand stack empty between blocks, and how many local loads and stores it has.
struct EmptyStackCopies {
  size_t loads = 0;
  size_t stores = 0;
};

EmptyStackCopies emptyStackCopies(const IrModule &module) {
  primec::SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(module, ssa, error), error);
  primec::SsaToPsirOptions options;
  options.emptyStackBetweenBlocks = true;
  IrFunction converted;
  REQUIRE_MESSAGE(
      primec::convertSsaFunctionToPsir(ssa.functions[0], converted, error, options, nullptr),
      error);
  EmptyStackCopies result;
  for (const IrInstruction &instruction : converted.instructions) {
    result.loads += instruction.op == IrOpcode::LoadLocal ? 1 : 0;
    result.stores += instruction.op == IrOpcode::StoreLocal ? 1 : 0;
  }
  return result;
}

} // namespace

TEST_CASE("an if that yields a value makes each arm's value in the join's local") {
  // Each arm makes its value and the join reads it: one store per arm and one load at the join, no copy between.
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 1},
                                                    {IrOpcode::JumpIfZero, 4},
                                                    {IrOpcode::PushI32, 7},
                                                    {IrOpcode::Jump, 5},
                                                    {IrOpcode::PushI32, 9},
                                                    {IrOpcode::ReturnI32, 0}})});
  const EmptyStackCopies copies = emptyStackCopies(module);
  CHECK(copies.stores == 2);
  CHECK(copies.loads == 1);
}

TEST_CASE("a block with one incoming edge takes a trivial constant without a slot") {
  // The 5 is on the stack across the branch; the block after the branch has the branch as its only predecessor, so its
  // parameter forwards to the constant itself, which rematerializes inline at the return with no store or load.
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 5},
                                                    {IrOpcode::PushI32, 1},
                                                    {IrOpcode::JumpIfZero, 4},
                                                    {IrOpcode::Trap, 3},
                                                    {IrOpcode::ReturnI32, 0}})});
  const EmptyStackCopies copies = emptyStackCopies(module);
  CHECK(copies.stores == 0);
  CHECK(copies.loads == 0);
}

TEST_CASE("a join whose edges all pass the same trivial constant rematerializes it") {
  // Both arms of the branch fall to the join with the 5 still on the stack, so the join's parameter forwards to the
  // constant itself, which rematerializes inline at the return with no store or load.
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 5},
                                                    {IrOpcode::PushI32, 1},
                                                    {IrOpcode::JumpIfZero, 4},
                                                    {IrOpcode::Jump, 4},
                                                    {IrOpcode::ReturnI32, 0}})});
  const EmptyStackCopies copies = emptyStackCopies(module);
  CHECK(copies.stores == 0);
  CHECK(copies.loads == 0);
}

TEST_CASE("straight-line code becomes one block of values") {
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 5},
                                                    {IrOpcode::PushI32, 7},
                                                    {IrOpcode::AddI32, 0},
                                                    {IrOpcode::ReturnI32, 0}})});
  CHECK(convert(module) == "ssa.module entry=@/main functions=1\n"
                           "func @/main() -> i32 {\n"
                           "b0():\n"
                           "  %0: i32 = PushI32 #5\n"
                           "  %1: i32 = PushI32 #7\n"
                           "  %2: i32 = AddI32 %0, %1\n"
                           "  ret %2\n"
                           "}\n");
}

TEST_CASE("an if with a value on the stack at the join gets a block parameter") {
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 1},
                                                    {IrOpcode::JumpIfZero, 4},
                                                    {IrOpcode::PushI32, 10},
                                                    {IrOpcode::Jump, 5},
                                                    {IrOpcode::PushI32, 20},
                                                    {IrOpcode::ReturnI32, 0}})});
  CHECK(convert(module) == "ssa.module entry=@/main functions=1\n"
                           "func @/main() -> i32 {\n"
                           "b0():\n"
                           "  %0: i32 = PushI32 #1\n"
                           "  cond_br %0, b1(), b2()\n"
                           "b1():\n"
                           "  %1: i32 = PushI32 #10\n"
                           "  br b3(%1)\n"
                           "b2():\n"
                           "  %2: i32 = PushI32 #20\n"
                           "  br b3(%2)\n"
                           "b3(%3: i32):\n"
                           "  ret %3\n"
                           "}\n");
}

TEST_CASE("a loop over a local keeps the local as memory and needs no cast") {
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 0},
                                                    {IrOpcode::StoreLocal, 0},
                                                    {IrOpcode::LoadLocal, 0},
                                                    {IrOpcode::PushI32, 10},
                                                    {IrOpcode::CmpLtI32, 0},
                                                    {IrOpcode::JumpIfZero, 11},
                                                    {IrOpcode::LoadLocal, 0},
                                                    {IrOpcode::PushI32, 1},
                                                    {IrOpcode::AddI32, 0},
                                                    {IrOpcode::StoreLocal, 0},
                                                    {IrOpcode::Jump, 2},
                                                    {IrOpcode::LoadLocal, 0},
                                                    {IrOpcode::ReturnI32, 0}})});
  primec::SsaConversionStats stats;
  CHECK(convert(module, &stats) == "ssa.module entry=@/main functions=1\n"
                                   "func @/main() -> i32 {\n"
                                   "b0():\n"
                                   "  %0: i32 = PushI32 #0\n"
                                   "  StoreLocal #0, %0\n"
                                   "  br b1()\n"
                                   "b1():\n"
                                   "  %1: i32 = LoadLocal #0\n"
                                   "  %2: i32 = PushI32 #10\n"
                                   "  %3: bool = CmpLtI32 %1, %2\n"
                                   "  cond_br %3, b2(), b3()\n"
                                   "b2():\n"
                                   "  %4: i32 = LoadLocal #0\n"
                                   "  %5: i32 = PushI32 #1\n"
                                   "  %6: i32 = AddI32 %4, %5\n"
                                   "  StoreLocal #0, %6\n"
                                   "  br b1()\n"
                                   "b3():\n"
                                   "  %7: i32 = LoadLocal #0\n"
                                   "  ret %7\n"
                                   "}\n");
  CHECK(stats.casts == 0);
  CHECK(stats.blocks == 4);
}

TEST_CASE("a value of another type than the operand wants is read through a cast") {
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI64, 5},
                                                    {IrOpcode::StoreLocal, 0},
                                                    {IrOpcode::LoadLocal, 0},
                                                    {IrOpcode::PushI32, 1},
                                                    {IrOpcode::AddI32, 0},
                                                    {IrOpcode::ReturnI32, 0}})});
  primec::SsaConversionStats stats;
  CHECK(convert(module, &stats) == "ssa.module entry=@/main functions=1\n"
                                   "func @/main() -> i32 {\n"
                                   "b0():\n"
                                   "  %0: i64 = PushI64 #5\n"
                                   "  StoreLocal #0, %0\n"
                                   "  %1: i64 = LoadLocal #0\n"
                                   "  %2: i32 = PushI32 #1\n"
                                   "  %3: i32 = cast %1\n"
                                   "  %4: i32 = AddI32 %3, %2\n"
                                   "  ret %4\n"
                                   "}\n");
  CHECK(stats.casts == 1);
}

TEST_CASE("parameter and slot types are inferred from the callers and the stores") {
  const IrModule module = makeModule(
      {makeFunction("/main",
                    {{IrOpcode::PushI32, 4}, {IrOpcode::Call, 1}, {IrOpcode::ReturnI32, 0}}),
       makeFunction("/twice",
                    {{IrOpcode::StoreLocal, 0},
                     {IrOpcode::LoadLocal, 0},
                     {IrOpcode::LoadLocal, 0},
                     {IrOpcode::AddI32, 0},
                     {IrOpcode::ReturnI32, 0}},
                    1)});
  primec::SsaConversionStats stats;
  CHECK(convert(module, &stats) == "ssa.module entry=@/main functions=2\n"
                                   "func @/main() -> i32 {\n"
                                   "b0():\n"
                                   "  %0: i32 = PushI32 #4\n"
                                   "  %1: i32 = Call @/twice, %0\n"
                                   "  ret %1\n"
                                   "}\n"
                                   "func @/twice(i32) -> i32 {\n"
                                   "b0(%0: i32):\n"
                                   "  StoreLocal #0, %0\n"
                                   "  %1: i32 = LoadLocal #0\n"
                                   "  %2: i32 = LoadLocal #0\n"
                                   "  %3: i32 = AddI32 %1, %2\n"
                                   "  ret %3\n"
                                   "}\n");
  CHECK(stats.casts == 0);
  CHECK(stats.rounds == 3);

  SUBCASE("pre-typed signatures and local slots skip multi-round inference") {
    IrModule typed = module;
    typed.functions[0].hasTypedSignature = true;
    typed.functions[0].returnType = primec::IrValueType::I32;

    typed.functions[1].hasTypedSignature = true;
    typed.functions[1].returnType = primec::IrValueType::I32;
    typed.functions[1].parameterTypes = {primec::IrValueType::I32};
    typed.functions[1].localTypes = {primec::IrValueType::I32};

    primec::SsaConversionStats typedStats;
    CHECK(convert(typed, &typedStats) == "ssa.module entry=@/main functions=2\n"
                                         "func @/main() -> i32 {\n"
                                         "b0():\n"
                                         "  %0: i32 = PushI32 #4\n"
                                         "  %1: i32 = Call @/twice, %0\n"
                                         "  ret %1\n"
                                         "}\n"
                                         "func @/twice(i32) -> i32 {\n"
                                         "b0(%0: i32):\n"
                                         "  StoreLocal #0, %0\n"
                                         "  %1: i32 = LoadLocal #0\n"
                                         "  %2: i32 = LoadLocal #0\n"
                                         "  %3: i32 = AddI32 %1, %2\n"
                                         "  ret %3\n"
                                         "}\n");
    CHECK(typedStats.casts == 0);
    CHECK(typedStats.rounds == 1);
  }
}

TEST_CASE("a loop back to the first instruction gets an entry block of its own") {
  const IrModule module = makeModule({makeFunction("/countdown",
                                                   {{IrOpcode::Dup, 0},
                                                    {IrOpcode::JumpIfZero, 5},
                                                    {IrOpcode::PushI32, 1},
                                                    {IrOpcode::SubI32, 0},
                                                    {IrOpcode::Jump, 0},
                                                    {IrOpcode::ReturnI32, 0}},
                                                   1)});
  CHECK(convert(module) == "ssa.module entry=@/countdown functions=1\n"
                           "func @/countdown(i64) -> i32 {\n"
                           "b0(%0: i64):\n"
                           "  br b1(%0)\n"
                           "b1(%1: i64):\n"
                           "  cond_br %1, b2(%1), b3(%1)\n"
                           "b2(%2: i64):\n"
                           "  %3: i32 = PushI32 #1\n"
                           "  %4: i32 = cast %2\n"
                           "  %5: i32 = SubI32 %4, %3\n"
                           "  %8: i64 = cast %5\n"
                           "  br b1(%8)\n"
                           "b3(%6: i64):\n"
                           "  %7: i32 = cast %6\n"
                           "  ret %7\n"
                           "}\n");
}

TEST_CASE("traps and returns end blocks") {
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 1},
                                                    {IrOpcode::JumpIfZero, 3},
                                                    {IrOpcode::Trap, 7},
                                                    {IrOpcode::ReturnVoid, 0}})});
  CHECK(convert(module) == "ssa.module entry=@/main functions=1\n"
                           "func @/main() -> void {\n"
                           "b0():\n"
                           "  %0: i32 = PushI32 #1\n"
                           "  cond_br %0, b1(), b2()\n"
                           "b1():\n"
                           "  trap #7\n"
                           "b2():\n"
                           "  ret_void\n"
                           "}\n");
}

TEST_CASE("code that runs off the end, a jump to the end and an empty function end the function") {
  const IrModule module =
      makeModule({makeFunction("/fall", {{IrOpcode::PushI32, 1}, {IrOpcode::Pop, 0}}),
                  makeFunction("/jump", {{IrOpcode::Jump, 1}}),
                  makeFunction("/empty", {})});
  CHECK(convert(module) == "ssa.module entry=@/fall functions=3\n"
                           "func @/fall() -> void {\n"
                           "b0():\n"
                           "  %0: i32 = PushI32 #1\n"
                           "  end\n"
                           "}\n"
                           "func @/jump() -> void {\n"
                           "b0():\n"
                           "  br b1()\n"
                           "b1():\n"
                           "  end\n"
                           "}\n"
                           "func @/empty() -> void {\n"
                           "b0():\n"
                           "  end\n"
                           "}\n");
}

TEST_CASE("unreachable blocks are dropped") {
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 3},
                                                    {IrOpcode::ReturnI32, 0},
                                                    {IrOpcode::PushI32, 4},
                                                    {IrOpcode::ReturnI32, 0}})});
  primec::SsaConversionStats stats;
  const std::string text = convert(module, &stats);
  CHECK(stats.blocks == 1);
  CHECK(text.find("#4") == std::string::npos);
}

TEST_CASE("conversion refuses a function that returns two kinds of value") {
  const IrModule mixed = makeModule({makeFunction("/main",
                                                  {{IrOpcode::PushI32, 1},
                                                   {IrOpcode::JumpIfZero, 4},
                                                   {IrOpcode::PushI32, 2},
                                                   {IrOpcode::ReturnI32, 0},
                                                   {IrOpcode::ReturnVoid, 0}})});
  CHECK(conversionError(mixed).find("returns a value on one path") != std::string::npos);

  const IrModule inconsistent = makeModule({makeFunction("/main",
                                                         {{IrOpcode::PushI32, 1},
                                                          {IrOpcode::JumpIfZero, 3},
                                                          {IrOpcode::PushI32, 2},
                                                          {IrOpcode::AddI32, 0},
                                                          {IrOpcode::ReturnVoid, 0}})});
  CHECK(conversionError(inconsistent).find("control-flow graph") != std::string::npos);
}

TEST_CASE("module data is carried over") {
  IrModule module =
      makeModule({makeFunction("/main", {{IrOpcode::PushI32, 0}, {IrOpcode::ReturnI32, 0}})});
  module.stringTable = {"a", "b"};
  primec::IrHostImport host;
  host.name = "h";
  module.hostImports.push_back(host);
  module.functions[0].metadata.effectMask = primec::EffectIoOut;
  primec::SsaModule ssa;
  std::string error;
  REQUIRE(primec::convertPsirToSsa(module, ssa, error));
  CHECK(ssa.stringTable == module.stringTable);
  CHECK(ssa.hostImports.size() == 1);
  CHECK(ssa.entryIndex == 0);
  CHECK(ssa.functions[0].metadata.effectMask == primec::EffectIoOut);
}

TEST_CASE("trivial constant rematerializes across blocks and multiple uses without spilling") {
  // Build SSA directly: %c = PushI32 123 in block 0, used in block 0, block 1, and block 2.
  primec::SsaFunction fn;
  fn.name = "/main";
  fn.parameterTypes = {primec::SsaType::I32};
  fn.returnType = primec::SsaType::I32;
  fn.blocks.resize(3);

  const primec::SsaValueId cond = fn.addValue(primec::SsaType::I32, true, 0, 0);
  fn.blocks[0].params = {cond};
  const primec::SsaValueId c = fn.addValue(primec::SsaType::I32, false, 0, 0);
  primec::SsaInstruction push;
  push.op = IrOpcode::PushI32;
  push.imm = 123;
  push.result = c;
  fn.blocks[0].instructions.push_back(push);
  const primec::SsaValueId cmp = fn.addValue(primec::SsaType::Bool, false, 0, 1);
  primec::SsaInstruction eq;
  eq.op = IrOpcode::CmpEqI32;
  eq.operands = {cond, c};
  eq.result = cmp;
  fn.blocks[0].instructions.push_back(eq);
  fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::CondBr;
  fn.blocks[0].terminator.value = cmp;
  fn.blocks[0].terminator.onTrue.block = 1;
  fn.blocks[0].terminator.onFalse.block = 2;

  const primec::SsaValueId ret1 = fn.addValue(primec::SsaType::I32, false, 1, 0);
  primec::SsaInstruction add1;
  add1.op = IrOpcode::AddI32;
  add1.operands = {c, c};
  add1.result = ret1;
  fn.blocks[1].instructions.push_back(add1);
  fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::Ret;
  fn.blocks[1].terminator.value = ret1;

  fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
  fn.blocks[2].terminator.value = c;

  IrFunction out;
  std::string error;
  REQUIRE_MESSAGE(primec::convertSsaFunctionToPsir(fn, out, error), error);

  size_t push123Count = 0;
  size_t storeCount = 0;
  size_t loadCount = 0;
  for (const IrInstruction &inst : out.instructions) {
    if (inst.op == IrOpcode::PushI32 && inst.imm == 123) {
      ++push123Count;
    } else if (inst.op == IrOpcode::StoreLocal) {
      ++storeCount;
    } else if (inst.op == IrOpcode::LoadLocal) {
      ++loadCount;
    }
  }
  // `cond` is stored/loaded once, but `c` (123) never spills and is emitted at all 4 use sites.
  CHECK(push123Count == 4);
  CHECK(storeCount <= 1);
  CHECK(loadCount <= 1);
}

TEST_CASE("trivial constant rematerializes cleanly for Cast operands") {
  primec::SsaFunction fn;
  fn.name = "/main";
  fn.returnType = primec::SsaType::I64;
  fn.blocks.resize(2);

  const primec::SsaValueId c = fn.addValue(primec::SsaType::I32, false, 0, 0);
  primec::SsaInstruction push;
  push.op = IrOpcode::PushI32;
  push.imm = 42;
  push.result = c;
  fn.blocks[0].instructions.push_back(push);
  fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
  fn.blocks[0].terminator.onTrue.block = 1;

  const primec::SsaValueId castVal = fn.addValue(primec::SsaType::I64, false, 1, 0);
  primec::SsaInstruction cast;
  cast.kind = primec::SsaInstructionKind::Cast;
  cast.operands = {c};
  cast.result = castVal;
  fn.blocks[1].instructions.push_back(cast);
  fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::Ret;
  fn.blocks[1].terminator.value = castVal;

  IrFunction out;
  std::string error;
  primec::SsaToPsirOptions options;
  options.emptyStackBetweenBlocks = true;
  primec::SsaPsirLayout layout;
  REQUIRE_MESSAGE(primec::convertSsaFunctionToPsir(fn, out, error, options, &layout), error);
  CHECK(layout.valueSlot[c] == -1);
  size_t stores = 0;
  size_t loads = 0;
  size_t pushes = 0;
  for (const IrInstruction &inst : out.instructions) {
    stores += inst.op == IrOpcode::StoreLocal ? 1 : 0;
    loads += inst.op == IrOpcode::LoadLocal ? 1 : 0;
    pushes += (inst.op == IrOpcode::PushI32 && inst.imm == 42) ? 1 : 0;
  }
  CHECK(stores == 0);
  CHECK(loads == 0);
  CHECK(pushes == 1);
}

TEST_CASE("SsaToPsir inverts single-use integer branches for fallthrough") {
  const auto buildBranchFn =
      [](IrOpcode cmpOp, primec::SsaType operandType, IrOpcode pushOp, bool extraUse) {
        primec::SsaFunction fn;
        fn.name = "/main";
        fn.returnType = primec::SsaType::I32;
        fn.blocks.resize(3);

        const primec::SsaValueId a = fn.addValue(operandType, false, 0, 0);
        primec::SsaInstruction pushA;
        pushA.op = pushOp;
        pushA.imm = 1;
        pushA.result = a;
        fn.blocks[0].instructions.push_back(pushA);

        const primec::SsaValueId b = fn.addValue(operandType, false, 0, 1);
        primec::SsaInstruction pushB;
        pushB.op = pushOp;
        pushB.imm = 2;
        pushB.result = b;
        fn.blocks[0].instructions.push_back(pushB);

        const primec::SsaValueId cmp = fn.addValue(primec::SsaType::Bool, false, 0, 2);
        primec::SsaInstruction cmpInst;
        cmpInst.op = cmpOp;
        cmpInst.operands = {a, b};
        cmpInst.result = cmp;
        fn.blocks[0].instructions.push_back(cmpInst);

        if (extraUse) {
          primec::SsaInstruction store;
          store.op = IrOpcode::StoreLocal;
          store.imm = 0;
          store.operands = {cmp};
          fn.blocks[0].instructions.push_back(store);
        }

        // False edge is block 1 (fallthrough), true edge is block 2 (non-fallthrough).
        fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::CondBr;
        fn.blocks[0].terminator.value = cmp;
        fn.blocks[0].terminator.onTrue.block = 2;
        fn.blocks[0].terminator.onFalse.block = 1;

        const primec::SsaValueId r1 = fn.addValue(primec::SsaType::I32, false, 1, 0);
        primec::SsaInstruction pushR1;
        pushR1.op = IrOpcode::PushI32;
        pushR1.imm = 10;
        pushR1.result = r1;
        fn.blocks[1].instructions.push_back(pushR1);
        fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::Ret;
        fn.blocks[1].terminator.value = r1;

        const primec::SsaValueId r2 = fn.addValue(primec::SsaType::I32, false, 2, 0);
        primec::SsaInstruction pushR2;
        pushR2.op = IrOpcode::PushI32;
        pushR2.imm = 20;
        pushR2.result = r2;
        fn.blocks[2].instructions.push_back(pushR2);
        fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
        fn.blocks[2].terminator.value = r2;

        return fn;
      };

  const auto hasTrampoline = [](const IrFunction &out) {
    for (size_t i = 0; i + 1 < out.instructions.size(); ++i) {
      if (out.instructions[i].op == IrOpcode::JumpIfZero && out.instructions[i].imm == i + 2 &&
          out.instructions[i + 1].op == IrOpcode::Jump) {
        return true;
      }
    }
    return false;
  };

  SUBCASE("signed and unsigned integer comparisons are inverted") {
    for (const auto &[op, inverted, type, pushOp] :
         std::vector<std::tuple<IrOpcode, IrOpcode, primec::SsaType, IrOpcode>>{
             {IrOpcode::CmpGtI32, IrOpcode::CmpLeI32, primec::SsaType::I32, IrOpcode::PushI32},
             {IrOpcode::CmpEqI64, IrOpcode::CmpNeI64, primec::SsaType::I64, IrOpcode::PushI64},
             {IrOpcode::CmpLtU64, IrOpcode::CmpGeU64, primec::SsaType::U64, IrOpcode::PushI64},
         }) {
      IrFunction out;
      std::string error;
      REQUIRE_MESSAGE(
          primec::convertSsaFunctionToPsir(buildBranchFn(op, type, pushOp, false), out, error),
          error);
      CHECK_FALSE(hasTrampoline(out));
      bool sawInverted = false;
      for (const IrInstruction &inst : out.instructions) {
        sawInverted |= inst.op == inverted;
      }
      CHECK(sawInverted);
    }
  }

  SUBCASE("float comparisons are never inverted") {
    IrFunction out;
    std::string error;
    REQUIRE_MESSAGE(
        primec::convertSsaFunctionToPsir(
            buildBranchFn(IrOpcode::CmpLtF64, primec::SsaType::F64, IrOpcode::PushF64, false),
            out,
            error),
        error);
    CHECK(hasTrampoline(out));
    bool sawOriginal = false;
    for (const IrInstruction &inst : out.instructions) {
      sawOriginal |= inst.op == IrOpcode::CmpLtF64;
    }
    CHECK(sawOriginal);
  }

  SUBCASE("multi-use integer comparisons are not inverted") {
    IrFunction out;
    std::string error;
    REQUIRE_MESSAGE(
        primec::convertSsaFunctionToPsir(
            buildBranchFn(IrOpcode::CmpGtI32, primec::SsaType::I32, IrOpcode::PushI32, true),
            out,
            error),
        error);
    CHECK(hasTrampoline(out));
    bool sawOriginal = false;
    for (const IrInstruction &inst : out.instructions) {
      sawOriginal |= inst.op == IrOpcode::CmpGtI32;
    }
    CHECK(sawOriginal);
  }

  SUBCASE("asymmetric false-edge args are inverted to drop Jump trampoline") {
    primec::SsaFunction fn;
    fn.name = "/main";
    fn.returnType = primec::SsaType::I32;
    fn.blocks.resize(3);

    const primec::SsaValueId a = fn.addValue(primec::SsaType::I32, false, 0, 0);
    primec::SsaInstruction pushA;
    pushA.op = IrOpcode::PushI32;
    pushA.imm = 1;
    pushA.result = a;
    fn.blocks[0].instructions.push_back(pushA);

    const primec::SsaValueId b = fn.addValue(primec::SsaType::I32, false, 0, 1);
    primec::SsaInstruction pushB;
    pushB.op = IrOpcode::PushI32;
    pushB.imm = 2;
    pushB.result = b;
    fn.blocks[0].instructions.push_back(pushB);

    const primec::SsaValueId cmp = fn.addValue(primec::SsaType::Bool, false, 0, 2);
    primec::SsaInstruction cmpInst;
    cmpInst.op = IrOpcode::CmpLtI32;
    cmpInst.operands = {a, b};
    cmpInst.result = cmp;
    fn.blocks[0].instructions.push_back(cmpInst);

    const primec::SsaValueId val = fn.addValue(primec::SsaType::I32, false, 0, 3);
    primec::SsaInstruction pushVal;
    pushVal.op = IrOpcode::PushI32;
    pushVal.imm = 99;
    pushVal.result = val;
    fn.blocks[0].instructions.push_back(pushVal);

    fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::CondBr;
    fn.blocks[0].terminator.value = cmp;
    fn.blocks[0].terminator.onTrue.block = 1; // panic/no args
    fn.blocks[0].terminator.onFalse.block = 2;
    fn.blocks[0].terminator.onFalse.args = {val};

    fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::Trap;
    fn.blocks[1].terminator.imm = 3;

    const primec::SsaValueId param = fn.addValue(primec::SsaType::I32, true, 2, 0);
    fn.blocks[2].params.push_back(param);
    fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
    fn.blocks[2].terminator.value = param;

    IrFunction out;
    std::string error;
    REQUIRE_MESSAGE(primec::convertSsaFunctionToPsir(fn, out, error), error);
    CHECK_FALSE(hasTrampoline(out));
    bool sawInverted = false;
    for (const IrInstruction &inst : out.instructions) {
      sawInverted |= inst.op == IrOpcode::CmpGeI32;
    }
    CHECK(sawInverted);
  }
}

TEST_CASE("SsaToPsir coalesces unmodified local aliases and compacts dead slots") {
  const auto countOp = [](const IrFunction &out, IrOpcode op) {
    size_t count = 0;
    for (const IrInstruction &inst : out.instructions) {
      count += inst.op == op ? 1 : 0;
    }
    return count;
  };
  const auto maxLocal = [](const IrFunction &out) {
    uint64_t maxSlot = 0;
    bool any = false;
    for (const IrInstruction &inst : out.instructions) {
      if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
          inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
        maxSlot = any ? std::max(maxSlot, inst.imm) : inst.imm;
        any = true;
      }
    }
    return std::pair<bool, uint64_t>{any, maxSlot};
  };

  SUBCASE("unmodified LoadLocal alias coalesces into its source slot") {
    primec::SsaFunction fn;
    fn.name = "/main";
    fn.returnType = primec::SsaType::I32;
    fn.blocks.resize(2);

    const primec::SsaValueId init = fn.addValue(primec::SsaType::I32, false, 0, 0);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 7, 0, false, {}, init});
    fn.blocks[0].instructions.push_back({primec::SsaInstructionKind::Op,
                                         IrOpcode::StoreLocal,
                                         0,
                                         0,
                                         false,
                                         {init},
                                         primec::SsaNoValue});
    const primec::SsaValueId alias = fn.addValue(primec::SsaType::I32, false, 0, 2);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::LoadLocal, 0, 0, false, {}, alias});
    fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
    fn.blocks[0].terminator.onTrue.block = 1;

    const primec::SsaValueId sum = fn.addValue(primec::SsaType::I32, false, 1, 0);
    fn.blocks[1].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {alias, alias}, sum});
    fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::Ret;
    fn.blocks[1].terminator.value = sum;

    IrFunction out;
    std::string error;
    REQUIRE_MESSAGE(primec::convertSsaFunctionToPsir(fn, out, error), error);
    // Only the initial StoreLocal 0 remains; no spill StoreLocal for `alias`.
    CHECK(countOp(out, IrOpcode::StoreLocal) == 1);
  }

  SUBCASE("clobbered local is not coalesced") {
    primec::SsaFunction fn;
    fn.name = "/main";
    fn.returnType = primec::SsaType::I32;
    fn.blocks.resize(2);

    const primec::SsaValueId init = fn.addValue(primec::SsaType::I32, false, 0, 0);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 7, 0, false, {}, init});
    fn.blocks[0].instructions.push_back({primec::SsaInstructionKind::Op,
                                         IrOpcode::StoreLocal,
                                         0,
                                         0,
                                         false,
                                         {init},
                                         primec::SsaNoValue});
    const primec::SsaValueId alias = fn.addValue(primec::SsaType::I32, false, 0, 2);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::LoadLocal, 0, 0, false, {}, alias});
    const primec::SsaValueId overwrite = fn.addValue(primec::SsaType::I32, false, 0, 3);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 99, 0, false, {}, overwrite});
    fn.blocks[0].instructions.push_back({primec::SsaInstructionKind::Op,
                                         IrOpcode::StoreLocal,
                                         0,
                                         0,
                                         false,
                                         {overwrite},
                                         primec::SsaNoValue});
    fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
    fn.blocks[0].terminator.onTrue.block = 1;

    fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::Ret;
    fn.blocks[1].terminator.value = alias;

    IrFunction out;
    std::string error;
    REQUIRE_MESSAGE(primec::convertSsaFunctionToPsir(fn, out, error), error);
    // Must spill `alias` to its own slot because slot 0 is overwritten before Ret.
    CHECK(countOp(out, IrOpcode::StoreLocal) == 3);
  }

  SUBCASE("dead local slots are compacted densely") {
    primec::SsaFunction fn;
    fn.name = "/main";
    fn.returnType = primec::SsaType::I32;
    fn.blocks.resize(1);

    const primec::SsaValueId v = fn.addValue(primec::SsaType::I32, false, 0, 0);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 5, 0, false, {}, v});
    fn.blocks[0].instructions.push_back({primec::SsaInstructionKind::Op,
                                         IrOpcode::StoreLocal,
                                         12,
                                         0,
                                         false,
                                         {v},
                                         primec::SsaNoValue});
    const primec::SsaValueId r = fn.addValue(primec::SsaType::I32, false, 0, 2);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::LoadLocal, 12, 0, false, {}, r});
    fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Ret;
    fn.blocks[0].terminator.value = r;

    IrFunction out;
    std::string error;
    REQUIRE_MESSAGE(primec::convertSsaFunctionToPsir(fn, out, error), error);
    const auto [any, slot] = maxLocal(out);
    REQUIRE(any);
    CHECK(slot == 0);
  }

  SUBCASE("AddressOfLocal disables dead-slot compaction") {
    primec::SsaFunction fn;
    fn.name = "/main";
    fn.returnType = primec::SsaType::I32;
    fn.blocks.resize(1);

    const primec::SsaValueId addr = fn.addValue(primec::SsaType::Ptr, false, 0, 0);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::AddressOfLocal, 7, 0, false, {}, addr});
    const primec::SsaValueId r = fn.addValue(primec::SsaType::I32, false, 0, 1);
    fn.blocks[0].instructions.push_back(
        {primec::SsaInstructionKind::Op, IrOpcode::LoadIndirect, 0, 0, false, {addr}, r});
    fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Ret;
    fn.blocks[0].terminator.value = r;

    IrFunction out;
    std::string error;
    REQUIRE_MESSAGE(primec::convertSsaFunctionToPsir(fn, out, error), error);
    const auto [any, slot] = maxLocal(out);
    REQUIRE(any);
    CHECK(slot == 7);
  }

  SUBCASE("backedge edge arguments keep live block-param slots and handle 2/3-cycles") {
    const auto runPsir = [](const primec::SsaFunction &fn) {
      primec::SsaModule ssa;
      ssa.entryIndex = 0;
      ssa.functions.push_back(fn);
      IrModule psir;
      std::string error;
      REQUIRE_MESSAGE(primec::convertSsaToPsir(ssa, psir, error), error);
      primec::Vm vm;
      uint64_t result = 0;
      REQUIRE_MESSAGE(vm.execute(psir, result, error), error);
      return result;
    };

    // fib(10) = 55: backedge passes (pB, sum, nextI) while exit passes pA.
    {
      primec::SsaFunction fn;
      fn.name = "/main";
      fn.returnType = primec::SsaType::I32;
      fn.blocks.resize(3);
      const primec::SsaValueId c0 = fn.addValue(primec::SsaType::I32, false, 0, 0);
      const primec::SsaValueId c1 = fn.addValue(primec::SsaType::I32, false, 0, 1);
      const primec::SsaValueId c0b = fn.addValue(primec::SsaType::I32, false, 0, 2);
      fn.blocks[0].instructions = {
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 0, 0, false, {}, c0},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, c1},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 0, 0, false, {}, c0b},
      };
      fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
      fn.blocks[0].terminator.onTrue = {1, {c0, c1, c0b}};

      const primec::SsaValueId pA = fn.addValue(primec::SsaType::I32, true, 1, 0);
      const primec::SsaValueId pB = fn.addValue(primec::SsaType::I32, true, 1, 1);
      const primec::SsaValueId pI = fn.addValue(primec::SsaType::I32, true, 1, 2);
      fn.blocks[1].params = {pA, pB, pI};
      const primec::SsaValueId ten = fn.addValue(primec::SsaType::I32, false, 1, 0);
      const primec::SsaValueId one = fn.addValue(primec::SsaType::I32, false, 1, 1);
      const primec::SsaValueId sum = fn.addValue(primec::SsaType::I32, false, 1, 2);
      const primec::SsaValueId nextI = fn.addValue(primec::SsaType::I32, false, 1, 3);
      const primec::SsaValueId cond = fn.addValue(primec::SsaType::Bool, false, 1, 4);
      fn.blocks[1].instructions = {
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 10, 0, false, {}, ten},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, one},
          {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {pA, pB}, sum},
          {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {pI, one}, nextI},
          {primec::SsaInstructionKind::Op, IrOpcode::CmpLtI32, 0, 0, false, {pI, ten}, cond},
      };
      fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::CondBr;
      fn.blocks[1].terminator.value = cond;
      fn.blocks[1].terminator.onTrue = {1, {pB, sum, nextI}};
      fn.blocks[1].terminator.onFalse = {2, {pA}};

      const primec::SsaValueId pRes = fn.addValue(primec::SsaType::I32, true, 2, 0);
      fn.blocks[2].params = {pRes};
      fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
      fn.blocks[2].terminator.value = pRes;

      CHECK(runPsir(fn) == 55);
    }

    // 2-cycle (a, b) -> (b, a) starting from (3, 7) for 3 steps yields a = 7.
    {
      primec::SsaFunction fn;
      fn.name = "/main";
      fn.returnType = primec::SsaType::I32;
      fn.blocks.resize(3);
      const primec::SsaValueId a0 = fn.addValue(primec::SsaType::I32, false, 0, 0);
      const primec::SsaValueId b0 = fn.addValue(primec::SsaType::I32, false, 0, 1);
      const primec::SsaValueId n0 = fn.addValue(primec::SsaType::I32, false, 0, 2);
      fn.blocks[0].instructions = {
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 3, 0, false, {}, a0},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 7, 0, false, {}, b0},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 3, 0, false, {}, n0},
      };
      fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
      fn.blocks[0].terminator.onTrue = {1, {a0, b0, n0}};

      const primec::SsaValueId pA = fn.addValue(primec::SsaType::I32, true, 1, 0);
      const primec::SsaValueId pB = fn.addValue(primec::SsaType::I32, true, 1, 1);
      const primec::SsaValueId pN = fn.addValue(primec::SsaType::I32, true, 1, 2);
      fn.blocks[1].params = {pA, pB, pN};
      const primec::SsaValueId one = fn.addValue(primec::SsaType::I32, false, 1, 0);
      const primec::SsaValueId nextN = fn.addValue(primec::SsaType::I32, false, 1, 1);
      const primec::SsaValueId zero = fn.addValue(primec::SsaType::I32, false, 1, 2);
      const primec::SsaValueId cond = fn.addValue(primec::SsaType::Bool, false, 1, 3);
      fn.blocks[1].instructions = {
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, one},
          {primec::SsaInstructionKind::Op, IrOpcode::SubI32, 0, 0, false, {pN, one}, nextN},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 0, 0, false, {}, zero},
          {primec::SsaInstructionKind::Op, IrOpcode::CmpGtI32, 0, 0, false, {pN, zero}, cond},
      };
      fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::CondBr;
      fn.blocks[1].terminator.value = cond;
      fn.blocks[1].terminator.onTrue = {1, {pB, pA, nextN}};
      fn.blocks[1].terminator.onFalse = {2, {pA}};

      const primec::SsaValueId pRes = fn.addValue(primec::SsaType::I32, true, 2, 0);
      fn.blocks[2].params = {pRes};
      fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
      fn.blocks[2].terminator.value = pRes;

      CHECK(runPsir(fn) == 7);
    }

    // 3-cycle (a, b, c) -> (b, c, a) starting from (1, 2, 4) for 2 steps yields a = 4.
    {
      primec::SsaFunction fn;
      fn.name = "/main";
      fn.returnType = primec::SsaType::I32;
      fn.blocks.resize(3);
      const primec::SsaValueId a0 = fn.addValue(primec::SsaType::I32, false, 0, 0);
      const primec::SsaValueId b0 = fn.addValue(primec::SsaType::I32, false, 0, 1);
      const primec::SsaValueId c0 = fn.addValue(primec::SsaType::I32, false, 0, 2);
      const primec::SsaValueId n0 = fn.addValue(primec::SsaType::I32, false, 0, 3);
      fn.blocks[0].instructions = {
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, a0},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 2, 0, false, {}, b0},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 4, 0, false, {}, c0},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 2, 0, false, {}, n0},
      };
      fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
      fn.blocks[0].terminator.onTrue = {1, {a0, b0, c0, n0}};

      const primec::SsaValueId pA = fn.addValue(primec::SsaType::I32, true, 1, 0);
      const primec::SsaValueId pB = fn.addValue(primec::SsaType::I32, true, 1, 1);
      const primec::SsaValueId pC = fn.addValue(primec::SsaType::I32, true, 1, 2);
      const primec::SsaValueId pN = fn.addValue(primec::SsaType::I32, true, 1, 3);
      fn.blocks[1].params = {pA, pB, pC, pN};
      const primec::SsaValueId one = fn.addValue(primec::SsaType::I32, false, 1, 0);
      const primec::SsaValueId nextN = fn.addValue(primec::SsaType::I32, false, 1, 1);
      const primec::SsaValueId zero = fn.addValue(primec::SsaType::I32, false, 1, 2);
      const primec::SsaValueId cond = fn.addValue(primec::SsaType::Bool, false, 1, 3);
      fn.blocks[1].instructions = {
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, one},
          {primec::SsaInstructionKind::Op, IrOpcode::SubI32, 0, 0, false, {pN, one}, nextN},
          {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 0, 0, false, {}, zero},
          {primec::SsaInstructionKind::Op, IrOpcode::CmpGtI32, 0, 0, false, {pN, zero}, cond},
      };
      fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::CondBr;
      fn.blocks[1].terminator.value = cond;
      fn.blocks[1].terminator.onTrue = {1, {pB, pC, pA, nextN}};
      fn.blocks[1].terminator.onFalse = {2, {pA}};

      const primec::SsaValueId pRes = fn.addValue(primec::SsaType::I32, true, 2, 0);
      fn.blocks[2].params = {pRes};
      fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
      fn.blocks[2].terminator.value = pRes;

      CHECK(runPsir(fn) == 4);
    }
  }
}

TEST_CASE("SsaPhiCoalesce merges disjoint phi webs and shares slots in SsaToPsir") {
  primec::SsaFunction fn;
  fn.name = "/diamond";
  fn.returnType = primec::SsaType::I32;
  fn.blocks.resize(4);

  // entry: cond = 1; cond_br cond, then, else
  const primec::SsaValueId cond = fn.addValue(primec::SsaType::Bool, false, 0, 0);
  const primec::SsaValueId base = fn.addValue(primec::SsaType::I32, false, 0, 1);
  fn.blocks[0].instructions = {
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, cond},
      {primec::SsaInstructionKind::Op, IrOpcode::LoadLocal, 0, 0, false, {}, base},
  };
  fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::CondBr;
  fn.blocks[0].terminator.value = cond;
  fn.blocks[0].terminator.onTrue = {1, {}};
  fn.blocks[0].terminator.onFalse = {2, {}};

  // then: v1 = base + 10; br join(v1)
  const primec::SsaValueId c10 = fn.addValue(primec::SsaType::I32, false, 1, 0);
  const primec::SsaValueId v1 = fn.addValue(primec::SsaType::I32, false, 1, 1);
  fn.blocks[1].instructions = {
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 10, 0, false, {}, c10},
      {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {base, c10}, v1},
  };
  fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::Br;
  fn.blocks[1].terminator.onTrue = {3, {v1}};

  // else: v2 = base + 20; br join(v2)
  const primec::SsaValueId c20 = fn.addValue(primec::SsaType::I32, false, 2, 0);
  const primec::SsaValueId v2 = fn.addValue(primec::SsaType::I32, false, 2, 1);
  fn.blocks[2].instructions = {
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 20, 0, false, {}, c20},
      {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {base, c20}, v2},
  };
  fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Br;
  fn.blocks[2].terminator.onTrue = {3, {v2}};

  // join(p): ret p
  const primec::SsaValueId p = fn.addValue(primec::SsaType::I32, true, 3, 0);
  fn.blocks[3].params = {p};
  fn.blocks[3].terminator.kind = primec::SsaTerminatorKind::Ret;
  fn.blocks[3].terminator.value = p;

  const primec::SsaPhiCoalesceResult webs = primec::coalesceSsaPhiWebs(fn, true);
  REQUIRE(webs.computed);
  CHECK(webs.mergedPairs == 2);
  CHECK(webs.webOf(v1) == webs.webOf(p));
  CHECK(webs.webOf(v2) == webs.webOf(p));

  for (const bool emptyBetween : {false, true}) {
    primec::IrFunction psir;
    primec::SsaToPsirOptions opts;
    opts.emptyStackBetweenBlocks = emptyBetween;
    primec::SsaPsirLayout layout;
    std::string error;
    REQUIRE(primec::convertSsaFunctionToPsir(fn, psir, error, opts, &layout));
    if (emptyBetween) {
      REQUIRE(layout.valueSlot[v1] >= 0);
      REQUIRE(layout.valueSlot[v2] >= 0);
      REQUIRE(layout.valueSlot[p] >= 0);
      CHECK(layout.valueSlot[v1] == layout.valueSlot[p]);
      CHECK(layout.valueSlot[v2] == layout.valueSlot[p]);
    }
  }
}

TEST_CASE("SsaPhiCoalesce keeps interfering backedge and cycle values distinct") {
  // 2-cycle: (a, b) <- (b, a)
  primec::SsaFunction cycle2;
  cycle2.name = "/cycle2";
  cycle2.returnType = primec::SsaType::I32;
  cycle2.blocks.resize(3);
  const primec::SsaValueId a0 = cycle2.addValue(primec::SsaType::I32, false, 0, 0);
  const primec::SsaValueId b0 = cycle2.addValue(primec::SsaType::I32, false, 0, 1);
  const primec::SsaValueId n0 = cycle2.addValue(primec::SsaType::I32, false, 0, 2);
  cycle2.blocks[0].instructions = {
      {primec::SsaInstructionKind::Op, IrOpcode::LoadLocal, 0, 0, false, {}, a0},
      {primec::SsaInstructionKind::Op, IrOpcode::LoadLocal, 1, 0, false, {}, b0},
      {primec::SsaInstructionKind::Op, IrOpcode::LoadLocal, 2, 0, false, {}, n0},
  };
  cycle2.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
  cycle2.blocks[0].terminator.onTrue = {1, {a0, b0, n0}};

  const primec::SsaValueId pA = cycle2.addValue(primec::SsaType::I32, true, 1, 0);
  const primec::SsaValueId pB = cycle2.addValue(primec::SsaType::I32, true, 1, 1);
  const primec::SsaValueId pN = cycle2.addValue(primec::SsaType::I32, true, 1, 2);
  cycle2.blocks[1].params = {pA, pB, pN};
  const primec::SsaValueId one = cycle2.addValue(primec::SsaType::I32, false, 1, 0);
  const primec::SsaValueId nextN = cycle2.addValue(primec::SsaType::I32, false, 1, 1);
  const primec::SsaValueId zero = cycle2.addValue(primec::SsaType::I32, false, 1, 2);
  const primec::SsaValueId cond = cycle2.addValue(primec::SsaType::Bool, false, 1, 3);
  cycle2.blocks[1].instructions = {
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, one},
      {primec::SsaInstructionKind::Op, IrOpcode::SubI32, 0, 0, false, {pN, one}, nextN},
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 0, 0, false, {}, zero},
      {primec::SsaInstructionKind::Op, IrOpcode::CmpGtI32, 0, 0, false, {pN, zero}, cond},
  };
  cycle2.blocks[1].terminator.kind = primec::SsaTerminatorKind::CondBr;
  cycle2.blocks[1].terminator.value = cond;
  cycle2.blocks[1].terminator.onTrue = {1, {pB, pA, nextN}};
  cycle2.blocks[1].terminator.onFalse = {2, {pA}};

  const primec::SsaValueId pRes = cycle2.addValue(primec::SsaType::I32, true, 2, 0);
  cycle2.blocks[2].params = {pRes};
  cycle2.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
  cycle2.blocks[2].terminator.value = pRes;

  const primec::SsaPhiCoalesceResult webs = primec::coalesceSsaPhiWebs(cycle2, true);
  REQUIRE(webs.computed);
  // Swap pair (pA, pB) must NEVER coalesce.
  CHECK(webs.webOf(pA) != webs.webOf(pB));
  // Induction variable nextN does not interfere with pN (pN's last use is SubI32 + CmpGtI32).
  // Here CmpGtI32 uses pN after SubI32, so nextN IS live at CmpGtI32 -> they interfere.
  CHECK(webs.webOf(nextN) != webs.webOf(pN));
}

TEST_CASE("SsaPhiCoalesce respects allowEntryParams and matches fib(10) == 55") {
  primec::SsaFunction fn;
  fn.name = "/fib";
  fn.parameterTypes = {primec::SsaType::I32};
  fn.returnType = primec::SsaType::I32;
  fn.blocks.resize(3);

  const primec::SsaValueId n = fn.addValue(primec::SsaType::I32, true, 0, 0);
  fn.blocks[0].params = {n};
  const primec::SsaValueId z0 = fn.addValue(primec::SsaType::I32, false, 0, 0);
  const primec::SsaValueId o0 = fn.addValue(primec::SsaType::I32, false, 0, 1);
  fn.blocks[0].instructions = {
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 0, 0, false, {}, z0},
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, o0},
  };
  fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
  fn.blocks[0].terminator.onTrue = {1, {z0, z0, o0}};

  const primec::SsaValueId pI = fn.addValue(primec::SsaType::I32, true, 1, 0);
  const primec::SsaValueId pA = fn.addValue(primec::SsaType::I32, true, 1, 1);
  const primec::SsaValueId pB = fn.addValue(primec::SsaType::I32, true, 1, 2);
  fn.blocks[1].params = {pI, pA, pB};
  const primec::SsaValueId sum = fn.addValue(primec::SsaType::I32, false, 1, 0);
  const primec::SsaValueId one = fn.addValue(primec::SsaType::I32, false, 1, 1);
  const primec::SsaValueId nextI = fn.addValue(primec::SsaType::I32, false, 1, 2);
  const primec::SsaValueId cond = fn.addValue(primec::SsaType::Bool, false, 1, 3);
  fn.blocks[1].instructions = {
      {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {pA, pB}, sum},
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, one},
      {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {pI, one}, nextI},
      {primec::SsaInstructionKind::Op, IrOpcode::CmpLtI32, 0, 0, false, {nextI, n}, cond},
  };
  fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::CondBr;
  fn.blocks[1].terminator.value = cond;
  fn.blocks[1].terminator.onTrue = {1, {nextI, pB, sum}};
  fn.blocks[1].terminator.onFalse = {2, {pB}};

  const primec::SsaValueId pRes = fn.addValue(primec::SsaType::I32, true, 2, 0);
  fn.blocks[2].params = {pRes};
  fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
  fn.blocks[2].terminator.value = pRes;

  const primec::SsaPhiCoalesceResult webs = primec::coalesceSsaPhiWebs(fn, true);
  REQUIRE(webs.computed);
  // pA, pB, and sum all interfere on the backedge `(nextI, pB, sum)`.
  CHECK(webs.webOf(pA) != webs.webOf(pB));
  CHECK(webs.webOf(pB) != webs.webOf(sum));
  // pI is dead after `nextI = pI + 1`, so `nextI` coalesces into `pI`.
  CHECK(webs.webOf(pI) == webs.webOf(nextI));
}
