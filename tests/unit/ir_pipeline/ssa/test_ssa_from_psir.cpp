#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaPrinter.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"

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

TEST_CASE("a block with one incoming edge takes the value it is passed without a copy") {
  // The 5 is on the stack across the branch; the block after the branch has the branch as its only predecessor, so its
  // parameter is the value itself: one store where it is made and one load where it is read.
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 5},
                                                    {IrOpcode::PushI32, 1},
                                                    {IrOpcode::JumpIfZero, 4},
                                                    {IrOpcode::Trap, 3},
                                                    {IrOpcode::ReturnI32, 0}})});
  const EmptyStackCopies copies = emptyStackCopies(module);
  CHECK(copies.stores == 1);
  CHECK(copies.loads == 1);
}

TEST_CASE("a join whose edges all pass the same value takes it without a copy") {
  // Both arms of the branch fall to the join with the 5 still on the stack, so the join's parameter is the 5: one
  // store where it is made and one load where it is read, none on the edges.
  const IrModule module = makeModule({makeFunction("/main",
                                                   {{IrOpcode::PushI32, 5},
                                                    {IrOpcode::PushI32, 1},
                                                    {IrOpcode::JumpIfZero, 4},
                                                    {IrOpcode::Jump, 4},
                                                    {IrOpcode::ReturnI32, 0}})});
  const EmptyStackCopies copies = emptyStackCopies(module);
  CHECK(copies.stores == 1);
  CHECK(copies.loads == 1);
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
