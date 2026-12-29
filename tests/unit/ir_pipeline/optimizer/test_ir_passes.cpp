#include "primec/ir/optimizer/IrSsaSession.h"
#include "primec/ir/optimizer/SsaFunctionOptCache.h"
#include "primec/ir/IrFmaExpansion.h"
#include "primec/ir/IrOptimizer.h"
#include "primec/ir/IrPreparation.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaPrinter.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include "test_ir_optimizer_helpers.h"
#include "test_ir_vm_run.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <thread>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.passes");

using optimizer_test::assemble;
using optimizer_test::listing;
using optimizer_test::moduleOf;

namespace {

struct Golden {
  const char *name;
  std::vector<primec::IrInstruction> before;
  std::vector<primec::IrInstruction> after;
  uint32_t parameterCount = 0;
};

// Runs exactly one pass (level 0 plus --opt-pass=<name>) with per-pass
// verification and checks the resulting instruction list.
void expectGolden(const char *passName,
                  const Golden &golden,
                  primec::IrValidationTarget target = primec::IrValidationTarget::Any) {
  CAPTURE(golden.name);
  primec::IrModule module = moduleOf(golden.before, golden.parameterCount);
  const primec::IrModule expected = moduleOf(golden.after, golden.parameterCount);

  primec::OptimizationOptions options;
  options.enabledPasses = {passName};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(primec::optimizeIrModule(module, options, target, report, error), error);
  CHECK_MESSAGE(listing(module) == listing(expected),
                "\nactual:\n",
                listing(module),
                "expected:\n",
                listing(expected));
  CHECK_MESSAGE(primec::verifyIrModuleForOptimization(module, target, error), error);
}

} // namespace

TEST_CASE("cfg-simplify folds constant branches") {
  expectGolden(
      "cfg-simplify",
      {"constant true falls through and drops the dead arm",
       assemble({"PushI32 1", "JumpIfZero 4", "PushI32 7", "ReturnI32", "PushI32 9", "ReturnI32"}),
       assemble({"PushI32 7", "ReturnI32"})});
  expectGolden(
      "cfg-simplify",
      {"constant false always jumps",
       assemble({"PushI32 0", "JumpIfZero 4", "PushI32 7", "ReturnI32", "PushI32 9", "ReturnI32"}),
       assemble({"PushI32 9", "ReturnI32"})});
  expectGolden("cfg-simplify",
               {"64-bit constants too",
                assemble({"PushI64 0", "JumpIfZero 3", "PushI32 1", "PushI32 2", "ReturnI32"}),
                assemble({"PushI32 2", "ReturnI32"})});
  expectGolden(
      "cfg-simplify",
      {"a non-constant condition is left alone",
       assemble(
           {"LoadLocal 0", "JumpIfZero 4", "PushI32 7", "ReturnI32", "PushI32 9", "ReturnI32"}),
       assemble(
           {"LoadLocal 0", "JumpIfZero 4", "PushI32 7", "ReturnI32", "PushI32 9", "ReturnI32"})});
  // `a && b` lowered with a shared test: the arm that pushed a constant already
  // knows the outcome and jumps straight to it; the test stays for the arm that
  // pushed a real value.
  expectGolden("cfg-simplify",
               {"a constant pushed into a join-point branch jumps to the outcome",
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "LoadLocal 1",
                          "Jump 5",
                          "PushI32 0",
                          "JumpIfZero 8",
                          "PushI32 3",
                          "ReturnI32",
                          "PushI32 4",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 6",
                          "LoadLocal 1",
                          "JumpIfZero 6",
                          "PushI32 3",
                          "ReturnI32",
                          "PushI32 4",
                          "ReturnI32"})});
  expectGolden("cfg-simplify",
               {"a nonzero constant pushed into a join-point branch skips the test",
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "LoadLocal 1",
                          "Jump 5",
                          "PushI32 1",
                          "JumpIfZero 8",
                          "PushI32 3",
                          "ReturnI32",
                          "PushI32 4",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "LoadLocal 1",
                          "JumpIfZero 6",
                          "PushI32 3",
                          "ReturnI32",
                          "PushI32 4",
                          "ReturnI32"})});
}

TEST_CASE("cfg-simplify threads jumps and drops no-op jumps") {
  expectGolden("cfg-simplify",
               {"jump to a jump goes straight to the final target",
                assemble({"Jump 2", "PushI32 1", "Jump 4", "PushI32 2", "PushI32 5", "ReturnI32"}),
                assemble({"PushI32 5", "ReturnI32"})});
  expectGolden("cfg-simplify",
               {"a conditional jump to the next instruction still pops its condition",
                assemble({"LoadLocal 0", "JumpIfZero 2", "PushI32 1", "ReturnI32"}),
                assemble({"LoadLocal 0", "Pop", "PushI32 1", "ReturnI32"})});
  expectGolden("cfg-simplify",
               {"a jump to the next instruction disappears",
                assemble({"PushI32 1", "Jump 2", "ReturnI32"}),
                assemble({"PushI32 1", "ReturnI32"})});
  expectGolden("cfg-simplify",
               {"a self-loop is not threaded forever",
                assemble({"Jump 1", "Jump 1"}),
                assemble({"Jump 0"})});
}

TEST_CASE("cfg-simplify removes unreachable code and keeps targets right") {
  expectGolden("cfg-simplify",
               {"code after a return",
                assemble({"PushI32 1", "ReturnI32", "PushI32 2", "ReturnI32"}),
                assemble({"PushI32 1", "ReturnI32"})});
  expectGolden("cfg-simplify",
               {"a loop with a dead tail keeps its back edge",
                assemble({"LoadLocal 0",
                          "JumpIfZero 5",
                          "PushI32 1",
                          "StoreLocal 0",
                          "Jump 0",
                          "PushI32 0",
                          "ReturnI32",
                          "PushI32 8",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 5",
                          "PushI32 1",
                          "StoreLocal 0",
                          "Jump 0",
                          "PushI32 0",
                          "ReturnI32"})});
}

TEST_CASE("const-fold evaluates integer arithmetic and comparisons") {
  expectGolden("const-fold",
               {"add",
                assemble({"PushI32 2", "PushI32 3", "AddI32", "ReturnI32"}),
                assemble({"PushI32 5", "ReturnI32"})});
  expectGolden("const-fold",
               {"chain folds bottom-up",
                assemble({"PushI32 2", "PushI32 3", "AddI32", "PushI32 4", "MulI32", "ReturnI32"}),
                assemble({"PushI32 20", "ReturnI32"})});
  expectGolden("const-fold",
               {"sub and neg",
                assemble({"PushI32 10", "PushI32 3", "SubI32", "NegI32", "ReturnI32"}),
                assemble({"PushI32 -7", "ReturnI32"})});
  expectGolden("const-fold",
               {"i64 wraps like the VM",
                assemble({"PushI64 9223372036854775807", "PushI64 1", "AddI64", "ReturnI64"}),
                assemble({"PushI64 -9223372036854775808", "ReturnI64"})});
  expectGolden("const-fold",
               {"signed and unsigned compare",
                assemble({"PushI32 -1",
                          "PushI32 1",
                          "CmpLtI32",
                          "PushI64 -1",
                          "PushI64 1",
                          "CmpLtU64",
                          "AddI32",
                          "ReturnI32"}),
                assemble({"PushI32 1", "ReturnI32"})});
  expectGolden("const-fold",
               {"division by a nonzero constant folds",
                assemble({"PushI32 7", "PushI32 2", "DivI32", "ReturnI32"}),
                assemble({"PushI32 3", "ReturnI32"})});
}

TEST_CASE("const-fold leaves unsafe or unprofitable cases alone") {
  expectGolden("const-fold",
               {"division by zero must still fault at run time",
                assemble({"PushI32 7", "PushI32 0", "DivI32", "ReturnI32"}),
                assemble({"PushI32 7", "PushI32 0", "DivI32", "ReturnI32"})});
  expectGolden("const-fold",
               {"an i32 result outside 32 bits is not baked in",
                assemble({"PushI32 2147483647", "PushI32 1", "AddI32", "ReturnI32"}),
                assemble({"PushI32 2147483647", "PushI32 1", "AddI32", "ReturnI32"})});
  expectGolden("const-fold",
               {"a join point stops folding across it",
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 1",
                          "Jump 5",
                          "PushI32 1",
                          "PushI32 2",
                          "AddI32",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 1",
                          "Jump 5",
                          "PushI32 1",
                          "PushI32 2",
                          "AddI32",
                          "ReturnI32"})});
  expectGolden(
      "const-fold",
      {"a trivial constant feeding a dup folds while preserving the other use",
       assemble({"PushI32 1", "Dup", "StoreLocal 0", "PushI32 0", "CmpNeI32", "ReturnI32"}),
       assemble({"PushI32 1", "StoreLocal 0", "PushI32 1", "ReturnI32"})});
  expectGolden("const-fold",
               {"an unknown operand blocks the fold",
                assemble({"LoadLocal 0", "PushI32 2", "AddI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 2", "AddI32", "ReturnI32"})});
  expectGolden("const-fold",
               {"operands separated by a balanced no-op still fold",
                assemble({"PushI32 2", "LoadLocal 0", "Pop", "PushI32 3", "AddI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "Pop", "PushI32 5", "ReturnI32"})});
}

// (1 + 2^-30) * (1 - 2^-30) is 1 - 2^-60, which does not fit a double: a multiply followed by an add rounds it to 1 and
// gives 0, the fused opcode gives -2^-60. The folded value must be the fused one, as the VM computes it.
TEST_CASE("const-fold folds fused multiply-adds with one rounding") {
  expectGolden("const-fold",
               {"f64 fma",
                assemble({"PushF64 0x3ff0000000400000",
                          "PushF64 0x3fefffffff800000",
                          "PushF64 0xbff0000000000000",
                          "FmaF64",
                          "ReturnF64"}),
                assemble({"PushF64 0xbc30000000000000", "ReturnF64"})});
  expectGolden("const-fold",
               {"f32 fma",
                assemble({"PushF32 0x3f800400",
                          "PushF32 0x3f7ff800",
                          "PushF32 0xbf800000",
                          "FmaF32",
                          "ReturnF32"}),
                assemble({"PushF32 0xb2800000", "ReturnF32"})});
  expectGolden("const-fold",
               {"an operand that is not a constant stays",
                assemble({"LoadLocal 0",
                          "PushF64 0x3fefffffff800000",
                          "PushF64 0xbff0000000000000",
                          "FmaF64",
                          "ReturnF64"}),
                assemble({"LoadLocal 0",
                          "PushF64 0x3fefffffff800000",
                          "PushF64 0xbff0000000000000",
                          "FmaF64",
                          "ReturnF64"})});
  expectGolden("const-fold",
               {"an infinity times zero is a NaN and stays",
                assemble({"PushF64 0x7ff0000000000000",
                          "PushF64 0x0",
                          "PushF64 0x3ff0000000000000",
                          "FmaF64",
                          "ReturnF64"}),
                assemble({"PushF64 0x7ff0000000000000",
                          "PushF64 0x0",
                          "PushF64 0x3ff0000000000000",
                          "FmaF64",
                          "ReturnF64"})});
}

TEST_CASE("const-fold evaluates floats and conversions but never bakes in a NaN") {
  expectGolden("const-fold",
               {"f32 add",
                assemble({"PushF32 0x3fc00000", "PushF32 0x40200000", "AddF32", "ReturnF32"}),
                assemble({"PushF32 0x40800000", "ReturnF32"})});
  expectGolden(
      "const-fold",
      {"f64 compare",
       assemble(
           {"PushF64 0x3ff0000000000000", "PushF64 0x4000000000000000", "CmpLtF64", "ReturnI32"}),
       assemble({"PushI32 1", "ReturnI32"})});
  expectGolden("const-fold",
               {"int to float",
                assemble({"PushI32 5", "ConvertI32ToF64", "ReturnF64"}),
                assemble({"PushF64 0x4014000000000000", "ReturnF64"})});
  expectGolden("const-fold",
               {"in-range float to int",
                assemble({"PushF64 0x4004000000000000", "ConvertF64ToI32", "ReturnI32"}),
                assemble({"PushI32 2", "ReturnI32"})});
  expectGolden("const-fold",
               {"0/0 would be a host-dependent NaN",
                assemble({"PushF32 0x0", "PushF32 0x0", "DivF32", "ReturnF32"}),
                assemble({"PushF32 0x0", "PushF32 0x0", "DivF32", "ReturnF32"})});
  expectGolden("const-fold",
               {"out-of-range float to int saturates",
                assemble({"PushF64 0x4202a05f20000000", "ConvertF64ToI32", "ReturnI32"}),
                assemble({"PushI32 2147483647", "ReturnI32"})});
  expectGolden("const-fold",
               {"a NaN converted to an int is 0",
                assemble({"PushF64 0x7ff8000000000000", "ConvertF64ToI32", "ReturnI32"}),
                assemble({"PushI32 0", "ReturnI32"})});
}

TEST_CASE("peephole removes dead pushes and identities") {
  expectGolden("peephole",
               {"push then pop",
                assemble({"PushI32 1", "Pop", "PushI32 2", "ReturnI32"}),
                assemble({"PushI32 2", "ReturnI32"})});
  expectGolden("peephole",
               {"dup then pop",
                assemble({"LoadLocal 0", "Dup", "Pop", "ReturnI32"}),
                assemble({"LoadLocal 0", "ReturnI32"})});
  expectGolden("peephole",
               {"unused unary result",
                assemble({"LoadLocal 0", "NegI32", "Pop", "ReturnVoid"}),
                assemble({"ReturnVoid"})});
  expectGolden("peephole",
               {"unused binary result",
                assemble({"LoadLocal 0", "LoadLocal 1", "AddI32", "Pop", "ReturnVoid"}),
                assemble({"ReturnVoid"})});
  expectGolden("peephole",
               {"a division may fault so it stays",
                assemble({"LoadLocal 0", "LoadLocal 1", "DivI32", "Pop", "ReturnVoid"}),
                assemble({"LoadLocal 0", "LoadLocal 1", "DivI32", "Pop", "ReturnVoid"})});
  expectGolden("peephole",
               {"calls and stores are never dropped",
                assemble({"AddressOfLocal 0", "PushI32 1", "StoreIndirect", "Pop", "ReturnVoid"}),
                assemble({"AddressOfLocal 0", "PushI32 1", "StoreIndirect", "Pop", "ReturnVoid"})});
}

TEST_CASE("peephole collapses the assignment-statement idiom") {
  expectGolden(
      "peephole",
      {"dup, store, pop is a store",
       assemble(
           {"LoadLocal 0", "LoadLocal 1", "AddI64", "Dup", "StoreLocal 2", "Pop", "ReturnVoid"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "AddI64", "StoreLocal 2", "ReturnVoid"})});
  expectGolden(
      "peephole",
      {"several in a row",
       assemble({"PushI64 1",
                 "Dup",
                 "StoreLocal 0",
                 "Pop",
                 "PushI64 2",
                 "Dup",
                 "StoreLocal 1",
                 "Pop",
                 "ReturnVoid"}),
       assemble({"PushI64 1", "StoreLocal 0", "PushI64 2", "StoreLocal 1", "ReturnVoid"})});
  expectGolden("peephole",
               {"the result is still used, so the dup stays",
                assemble({"PushI64 1", "Dup", "StoreLocal 0", "ReturnI64"}),
                assemble({"PushI64 1", "Dup", "StoreLocal 0", "ReturnI64"})});
  // The pop is entered from two paths, one of which skips the dup and store,
  // so the pop cannot be removed together with them.
  expectGolden("peephole",
               {"a join point at the pop blocks the rewrite",
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 1",
                          "Jump 7",
                          "PushI32 5",
                          "Dup",
                          "StoreLocal 1",
                          "Pop",
                          "ReturnVoid"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 1",
                          "Jump 7",
                          "PushI32 5",
                          "Dup",
                          "StoreLocal 1",
                          "Pop",
                          "ReturnVoid"})});
}

TEST_CASE("peephole simplifies arithmetic identities and double negation") {
  expectGolden("peephole",
               {"x + 0",
                assemble({"LoadLocal 0", "PushI32 0", "AddI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "ReturnI32"})});
  expectGolden("peephole",
               {"x - 0",
                assemble({"LoadLocal 0", "PushI64 0", "SubI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "ReturnI64"})});
  expectGolden("peephole",
               {"x * 1",
                assemble({"LoadLocal 0", "PushI32 1", "MulI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "ReturnI32"})});
  expectGolden("peephole",
               {"x / 1",
                assemble({"LoadLocal 0", "PushI32 1", "DivI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "ReturnI32"})});
  expectGolden("peephole",
               {"0 - x is not an identity",
                assemble({"PushI32 0", "LoadLocal 0", "SubI32", "ReturnI32"}),
                assemble({"PushI32 0", "LoadLocal 0", "SubI32", "ReturnI32"})});
  expectGolden("peephole",
               {"x * 0 is zero",
                assemble({"LoadLocal 0", "PushI32 0", "MulI32", "ReturnI32"}),
                assemble({"PushI32 0", "ReturnI32"})});
  expectGolden("peephole",
               {"double negation",
                assemble({"LoadLocal 0", "NegI64", "NegI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "ReturnI64"})});
  expectGolden("peephole",
               {"mixed-width negations stay",
                assemble({"LoadLocal 0", "NegI32", "NegI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "NegI32", "NegI64", "ReturnI64"})});
  expectGolden("peephole",
               {"float x + 0.0 is not x (negative zero)",
                assemble({"LoadLocal 0", "PushF64 0x0", "AddF64", "ReturnF64"}),
                assemble({"LoadLocal 0", "PushF64 0x0", "AddF64", "ReturnF64"})});
}

TEST_CASE("peephole never pairs instructions across a join point") {
  // The Pop at index 5 is entered from two paths, so the push before it is not
  // necessarily the value it pops.
  expectGolden("peephole",
               {"join point at the pop",
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 9",
                          "Jump 5",
                          "PushI32 8",
                          "Pop",
                          "ReturnVoid"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 9",
                          "Jump 5",
                          "PushI32 8",
                          "Pop",
                          "ReturnVoid"})});
  // A jump into the removed pair lands on whatever follows.
  expectGolden(
      "peephole",
      {"jump into an erased pair",
       assemble({"LoadLocal 0", "JumpIfZero 3", "ReturnVoid", "PushI32 1", "Pop", "ReturnVoid"}),
       assemble({"LoadLocal 0", "JumpIfZero 3", "ReturnVoid", "ReturnVoid"})});
  // Erasing a unary pure op before Pop propagates its jump target to Pop so
  // a preceding push on the fallthrough path cannot be dropped across the join.
  expectGolden("peephole",
               {"unary_pure; pop preserves jump target on Pop",
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 9",
                          "Jump 5",
                          "PushI32 8",
                          "NegI32",
                          "Pop",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 4",
                          "PushI32 9",
                          "Jump 5",
                          "PushI32 8",
                          "Pop",
                          "PushI32 0",
                          "ReturnI32"})});
}

TEST_CASE("dead-store turns unread stores into pops") {
  expectGolden("dead-store",
               {"never read",
                assemble({"PushI32 1", "StoreLocal 0", "PushI32 2", "ReturnI32"}),
                assemble({"PushI32 1", "Pop", "PushI32 2", "ReturnI32"})});
  expectGolden("dead-store",
               {"read keeps the store",
                assemble({"PushI32 1", "StoreLocal 0", "LoadLocal 0", "ReturnI32"}),
                assemble({"PushI32 1", "StoreLocal 0", "LoadLocal 0", "ReturnI32"})});
  expectGolden(
      "dead-store",
      {"overwritten before any read",
       assemble(
           {"PushI32 1", "StoreLocal 0", "PushI32 2", "StoreLocal 0", "LoadLocal 0", "ReturnI32"}),
       assemble({"PushI32 1", "Pop", "PushI32 2", "StoreLocal 0", "LoadLocal 0", "ReturnI32"})});
  expectGolden("dead-store",
               {"live on one branch only",
                assemble({"PushI32 1",
                          "StoreLocal 0",
                          "LoadLocal 1",
                          "JumpIfZero 6",
                          "LoadLocal 0",
                          "ReturnI32",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 1",
                          "StoreLocal 0",
                          "LoadLocal 1",
                          "JumpIfZero 6",
                          "LoadLocal 0",
                          "ReturnI32",
                          "PushI32 0",
                          "ReturnI32"})});
  expectGolden("dead-store",
               {"a store read by the next loop iteration is live",
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "JumpIfZero 9",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "StoreLocal 0",
                          "Jump 2",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "JumpIfZero 9",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "StoreLocal 0",
                          "Jump 2",
                          "PushI32 0",
                          "ReturnI32"})});
  expectGolden(
      "dead-store",
      {"locals whose address is taken are never touched",
       assemble(
           {"PushI32 1", "StoreLocal 0", "AddressOfLocal 0", "LoadIndirect", "Pop", "ReturnVoid"}),
       assemble({"PushI32 1",
                 "StoreLocal 0",
                 "AddressOfLocal 0",
                 "LoadIndirect",
                 "Pop",
                 "ReturnVoid"})});
  expectGolden("dead-store",
               {"an unused parameter is still popped",
                assemble({"StoreLocal 0", "ReturnVoid"}),
                assemble({"Pop", "ReturnVoid"}),
                1});
}

TEST_CASE("the -O1 pipeline cleans up a typical lowered shape end to end") {
  // A temporary that is stored, loaded once into another temporary, and never
  // used again, plus a constant expression.
  primec::IrModule module = moduleOf(assemble({
      "PushI32 4",
      "PushI32 6",
      "AddI32",
      "StoreLocal 0",
      "LoadLocal 0",
      "StoreLocal 1",
      "LoadLocal 0",
      "ReturnI32",
  }));
  primec::OptimizationOptions options;
  options.level = 1;
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  // `StoreLocal 1` became a pop of the loaded value, which the next round removed.
  const primec::IrModule simplified = moduleOf(assemble({
      "PushI32 10",
      "StoreLocal 0",
      "LoadLocal 0",
      "ReturnI32",
  }));
  CHECK_MESSAGE(listing(module) == listing(simplified),
                "\nactual:\n",
                listing(module),
                "expected:\n",
                listing(simplified));
  CHECK(report.instructionsBefore == 8);
  CHECK(report.instructionsAfter == 4);
}

namespace {
const primec::IrPreparationPhaseManifestEntry *findPhase(std::string_view name) {
  for (const auto &entry : primec::irPreparationPhaseManifest()) {
    if (entry.name == name) {
      return &entry;
    }
  }
  return nullptr;
}
} // namespace

TEST_CASE("ir preparation manifest places optimization between inlining and AST release") {
  const auto *validateInlined = findPhase("validate-inlined-ir");
  const auto *optimize = findPhase("optimize-ir");
  const auto *validateOptimized = findPhase("validate-optimized-ir");
  const auto *release = findPhase("release-lowered-ast-bodies");
  REQUIRE(validateInlined != nullptr);
  REQUIRE(optimize != nullptr);
  REQUIRE(validateOptimized != nullptr);
  REQUIRE(release != nullptr);
  CHECK(validateInlined < optimize);
  CHECK(optimize < validateOptimized);
  CHECK(validateOptimized < release);

  CHECK(optimize->optional);
  CHECK(optimize->inputOwnership == primec::IrPreparationPhaseOwnership::IrPreparationValidatedIr);
  CHECK(optimize->outputOwnership == primec::IrPreparationPhaseOwnership::IrPreparationOptimizedIr);
  CHECK(optimize->action == primec::IrPreparationPhaseAction::MutatesOutput);
  CHECK(std::string_view(optimize->invalidationNotes)
            .find("invalidates the prior validation result") != std::string_view::npos);
  CHECK(validateOptimized->optional);
  CHECK(validateOptimized->inputOwnership ==
        primec::IrPreparationPhaseOwnership::IrPreparationOptimizedIr);
  CHECK(validateOptimized->outputOwnership ==
        primec::IrPreparationPhaseOwnership::IrPreparationValidatedIr);
  CHECK(validateOptimized->action == primec::IrPreparationPhaseAction::ValidatesOnly);
}

TEST_CASE("pass selection follows level, explicit enables, and disables that win") {
  const auto &registry = primec::irOptimizationPasses();
  const auto select = [&](primec::OptimizationOptions options, primec::IrValidationTarget target) {
    std::vector<size_t> selected;
    std::string error;
    REQUIRE_MESSAGE(primec::selectIrOptimizationPasses(registry, options, target, selected, error),
                    error);
    std::vector<std::string> names;
    for (const size_t index : selected) {
      names.emplace_back(registry[index].info.name);
    }
    return names;
  };
  using Names = std::vector<std::string>;
  primec::OptimizationOptions options;
  CHECK(select(options, primec::IrValidationTarget::Vm).empty());
  options.level = 1;
  CHECK(select(options, primec::IrValidationTarget::Vm) ==
        Names{"cfg-simplify", "const-fold", "peephole", "dead-store"});
  // Structured non-GPU targets (wasm) run cfg-simplify as well...
  CHECK(select(options, primec::IrValidationTarget::Wasm) ==
        Names{"cfg-simplify", "const-fold", "peephole", "dead-store"});
  // ...and GPU targets run nothing.
  CHECK(select(options, primec::IrValidationTarget::Glsl).empty());

  options = {};
  options.enabledPasses = {"dead-store", "peephole"};
  CHECK(select(options, primec::IrValidationTarget::Native) ==
        Names{"peephole", "dead-store"}); // registry order
  options.level = 1;
  options.disabledPasses = {"peephole"};
  CHECK(select(options, primec::IrValidationTarget::Native) ==
        Names{"cfg-simplify", "const-fold", "dead-store"});
  options.enabledPasses = {"peephole"}; // a disable wins over an enable
  CHECK(select(options, primec::IrValidationTarget::Native) ==
        Names{"cfg-simplify", "const-fold", "dead-store"});
}

namespace {
bool markNothingChanged(primec::IrModule &,
                        const primec::IrPassContext &,
                        bool &changed,
                        std::string &) {
  changed = false;
  return true;
}
// Appends a Pop/Push pair, breaking nothing but changing the module; used to
// prove verification and ordering behave as documented.
bool appendNoOpPair(primec::IrModule &module,
                    const primec::IrPassContext &,
                    bool &changed,
                    std::string &) {
  auto &code = module.functions[0].instructions;
  code.insert(code.begin(), {primec::IrOpcode::PushI32, 1, 0});
  code.insert(code.begin() + 1, {primec::IrOpcode::Pop, 0, 0});
  changed = true;
  return true;
}
// Leaves a value on the stack at a return: valid opcodes, inconsistent depth at the join.
bool breakStackBalance(primec::IrModule &module,
                       const primec::IrPassContext &,
                       bool &changed,
                       std::string &) {
  module.functions[0].instructions.insert(module.functions[0].instructions.begin(),
                                          {primec::IrOpcode::Pop, 0, 0});
  changed = true;
  return true;
}
bool failWithError(primec::IrModule &, const primec::IrPassContext &, bool &, std::string &error) {
  error = "boom";
  return false;
}
} // namespace

TEST_CASE("the manager runs fake passes in registry order, repeats while something changes, and "
          "verifies each change") {
  const std::vector<primec::IrOptimizationPass> registry = {
      {{"first", "test", 1, primec::IrTargetsAll}, &markNothingChanged},
      {{"second", "test", 1, primec::IrTargetsAll}, &appendNoOpPair},
  };
  primec::OptimizationOptions options;
  options.level = 1;
  options.verifyEachPass = true;
  primec::IrModule module = moduleOf(assemble({"ReturnVoid"}));
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(primec::optimizeIrModuleWithPasses(
                      module, registry, options, primec::IrValidationTarget::Any, report, error),
                  error);
  // `second` changes the module every round, so the manager stops at its round bound.
  REQUIRE(report.runs.size() == 8);
  CHECK(report.runs[0].name == "first");
  CHECK(report.runs[1].name == "second");
  CHECK(report.runs[0].round == 1);
  CHECK(report.runs[2].round == 2);
  CHECK(report.runs[3].changed);
  CHECK(report.instructionsBefore == 1);
  CHECK(report.instructionsAfter == 9);
  CHECK(report.selectedPasses == std::vector<std::string>{"first", "second"});
  const std::string text = report.format(false);
  CHECK(text.find("time_us") == std::string::npos);
  CHECK(report.format(true).find("time_us=") != std::string::npos);
}

TEST_CASE("verify-each catches a pass that breaks the operand stack, and failures are reported") {
  primec::OptimizationOptions options;
  options.level = 1;
  options.verifyEachPass = true;
  std::string error;
  primec::IrOptimizationReport report;

  primec::IrModule module = moduleOf(assemble({"ReturnVoid"}));
  const std::vector<primec::IrOptimizationPass> breaking = {
      {{"breaker", "test", 1, primec::IrTargetsAll}, &breakStackBalance}};
  CHECK_FALSE(primec::optimizeIrModuleWithPasses(
      module, breaking, options, primec::IrValidationTarget::Any, report, error));
  CHECK(error.find("optimization pass breaker produced invalid IR") != std::string::npos);
  CHECK(error.find("operand stack") != std::string::npos);

  // Without verify-each the manager does not look; prepareIrModule's final validation does.
  options.verifyEachPass = false;
  module = moduleOf(assemble({"ReturnVoid"}));
  CHECK(primec::optimizeIrModuleWithPasses(
      module, breaking, options, primec::IrValidationTarget::Any, report, error));

  const std::vector<primec::IrOptimizationPass> failing = {
      {{"failer", "test", 1, primec::IrTargetsAll}, &failWithError}};
  module = moduleOf(assemble({"ReturnVoid"}));
  CHECK_FALSE(primec::optimizeIrModuleWithPasses(
      module, failing, options, primec::IrValidationTarget::Any, report, error));
  CHECK(error == "optimization pass failer failed: boom");
}

TEST_CASE("copy-prop reads the original local instead of its copy") {
  expectGolden("copy-prop",
               {"a load of the copy reads the source",
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 0",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"})});
  expectGolden("copy-prop",
               {"chains collapse to the root",
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 1",
                          "StoreLocal 2",
                          "LoadLocal 2",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 0",
                          "StoreLocal 2",
                          "LoadLocal 0",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"})});
}

TEST_CASE("copy-prop stops at writes to either side of the copy") {
  const Golden unchanged[] = {
      {"source overwritten after the copy",
       assemble({"PushI32 7",
                 "StoreLocal 0",
                 "LoadLocal 0",
                 "StoreLocal 1",
                 "PushI32 9",
                 "StoreLocal 0",
                 "LoadLocal 1",
                 "PrintI32 1",
                 "PushI32 0",
                 "ReturnI32"}),
       assemble({"PushI32 7",
                 "StoreLocal 0",
                 "LoadLocal 0",
                 "StoreLocal 1",
                 "PushI32 9",
                 "StoreLocal 0",
                 "LoadLocal 1",
                 "PrintI32 1",
                 "PushI32 0",
                 "ReturnI32"})},
      {"copy overwritten after the copy",
       assemble({"PushI32 7",
                 "StoreLocal 0",
                 "LoadLocal 0",
                 "StoreLocal 1",
                 "PushI32 9",
                 "StoreLocal 1",
                 "LoadLocal 1",
                 "PrintI32 1",
                 "PushI32 0",
                 "ReturnI32"}),
       assemble({"PushI32 7",
                 "StoreLocal 0",
                 "LoadLocal 0",
                 "StoreLocal 1",
                 "PushI32 9",
                 "StoreLocal 1",
                 "LoadLocal 1",
                 "PrintI32 1",
                 "PushI32 0",
                 "ReturnI32"})},
  };
  for (const Golden &golden : unchanged) {
    expectGolden("copy-prop", golden);
  }
}

TEST_CASE("copy-prop respects joins and loops") {
  // Both arms make the same copy, so it holds after the join.
  expectGolden("copy-prop",
               {"the same copy on both paths survives the join",
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 2",
                          "JumpIfZero 7",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "Jump 9",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 2",
                          "JumpIfZero 7",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "Jump 9",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 0",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"})});
  // Only one arm copies, so the join knows nothing.
  expectGolden("copy-prop",
               {"a copy made on one path only does not survive the join",
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 2",
                          "JumpIfZero 7",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "Jump 9",
                          "PushI32 3",
                          "StoreLocal 1",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 2",
                          "JumpIfZero 7",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "Jump 9",
                          "PushI32 3",
                          "StoreLocal 1",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"})});
  // The source changes inside the loop body, so the copy made before the loop
  // is not valid at the loop head on later iterations.
  expectGolden("copy-prop",
               {"a copy invalidated on the back edge is not propagated into the loop",
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "JumpIfZero 13",
                          "Jump 4",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "JumpIfZero 13",
                          "Jump 4",
                          "PushI32 0",
                          "ReturnI32"})});
}

TEST_CASE("copy-prop leaves functions that take local addresses alone") {
  expectGolden("copy-prop",
               {"address taken",
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "AddressOfLocal 0",
                          "PushI32 9",
                          "StoreIndirect",
                          "Pop",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 7",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "StoreLocal 1",
                          "AddressOfLocal 0",
                          "PushI32 9",
                          "StoreIndirect",
                          "Pop",
                          "LoadLocal 1",
                          "PrintI32 1",
                          "PushI32 0",
                          "ReturnI32"})});
}

TEST_CASE("peephole drops the not-equal-zero test of a comparison result") {
  expectGolden("peephole",
               {"a comparison is already a boolean",
                assemble({"LoadLocal 0",
                          "LoadLocal 1",
                          "CmpLtI32",
                          "PushI32 0",
                          "CmpNeI32",
                          "JumpIfZero 8",
                          "PushI32 1",
                          "ReturnI32",
                          "PushI32 2",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "LoadLocal 1",
                          "CmpLtI32",
                          "JumpIfZero 6",
                          "PushI32 1",
                          "ReturnI32",
                          "PushI32 2",
                          "ReturnI32"})});
  expectGolden("peephole",
               {"a value that is not a comparison keeps its test",
                assemble({"LoadLocal 0",
                          "PushI32 0",
                          "CmpNeI32",
                          "JumpIfZero 6",
                          "PushI32 1",
                          "ReturnI32",
                          "PushI32 2",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "PushI32 0",
                          "CmpNeI32",
                          "JumpIfZero 6",
                          "PushI32 1",
                          "ReturnI32",
                          "PushI32 2",
                          "ReturnI32"})});
  // A path that jumps to the pushed zero skips the comparison, so the test stays.
  expectGolden("peephole",
               {"a join point at the pushed zero keeps the test",
                assemble({"LoadLocal 0",
                          "JumpIfZero 6",
                          "LoadLocal 1",
                          "LoadLocal 2",
                          "CmpLtI32",
                          "Jump 7",
                          "PushI32 5",
                          "PushI32 0",
                          "CmpNeI32",
                          "JumpIfZero 12",
                          "PushI32 1",
                          "ReturnI32",
                          "PushI32 2",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "JumpIfZero 6",
                          "LoadLocal 1",
                          "LoadLocal 2",
                          "CmpLtI32",
                          "Jump 7",
                          "PushI32 5",
                          "PushI32 0",
                          "CmpNeI32",
                          "JumpIfZero 12",
                          "PushI32 1",
                          "ReturnI32",
                          "PushI32 2",
                          "ReturnI32"})});
}

TEST_CASE("validateIrModule rejects unbalanced operand stacks for every target") {
  struct Bad {
    const char *name;
    std::vector<primec::IrInstruction> body;
    const char *message;
  };
  const std::vector<Bad> cases = {
      {"pop on an empty stack", assemble({"Pop", "ReturnVoid"}), "operand stack underflow"},
      {"binary operator missing an operand",
       assemble({"PushI32 1", "AddI32", "ReturnI32"}),
       "operand stack underflow"},
      {"dup on an empty stack", assemble({"Dup", "ReturnI32"}), "dup with an empty operand stack"},
      {"join with different depths",
       assemble({"LoadLocal 0", "JumpIfZero 4", "PushI32 1", "PushI32 2", "ReturnI32"}),
       "different operand stack depths"},
  };
  const primec::IrValidationTarget targets[] = {primec::IrValidationTarget::Any,
                                                primec::IrValidationTarget::Vm,
                                                primec::IrValidationTarget::Native,
                                                primec::IrValidationTarget::Glsl};
  for (const Bad &bad : cases) {
    for (const primec::IrValidationTarget target : targets) {
      CAPTURE(bad.name);
      const primec::IrModule module = moduleOf(bad.body);
      std::string error;
      CHECK_FALSE(primec::validateIrModule(module, target, error));
      CHECK_MESSAGE(error.find(bad.message) != std::string::npos, error);
    }
  }

  // A balanced module with a join of equal depths still passes.
  const primec::IrModule fine = moduleOf(
      assemble({"LoadLocal 0", "JumpIfZero 4", "PushI32 1", "Jump 5", "PushI32 2", "ReturnI32"}));
  std::string error;
  CHECK_MESSAGE(primec::validateIrModule(fine, primec::IrValidationTarget::Vm, error), error);
}

TEST_CASE("validateIrModule rejects a called function that returns an address of its own frame") {
  // The callee's frame is gone once it returns (docs/spec/vm-design.md, Real calls).
  const auto moduleWithCallee = [](std::vector<primec::IrInstruction> calleeBody, bool called) {
    primec::IrModule module;
    module.entryIndex = 0;
    primec::IrFunction mainFunction;
    mainFunction.name = "/main";
    mainFunction.instructions =
        called ? assemble({"PushI64 0", "Call 1", "Pop", "PushI32 0", "ReturnI32"})
               : assemble({"PushI32 0", "ReturnI32"});
    primec::IrFunction callee;
    callee.name = "/callee";
    callee.parameterCount = 1;
    callee.instructions = std::move(calleeBody);
    module.functions = {mainFunction, callee};
    return module;
  };
  struct Case {
    const char *name;
    std::vector<primec::IrInstruction> body;
    bool called;
    bool valid;
  };
  const std::vector<Case> cases = {
      {"own address", assemble({"StoreLocal 0", "AddressOfLocal 1", "ReturnI64"}), true, false},
      {"own address through a local and an offset",
       assemble({"StoreLocal 0",
                 "AddressOfLocal 1",
                 "StoreLocal 2",
                 "LoadLocal 2",
                 "PushI64 16",
                 "AddI64",
                 "ReturnI64"}),
       true,
       false},
      {"own address on one path only",
       assemble({"StoreLocal 0",
                 "LoadLocal 0",
                 "JumpIfZero 5",
                 "AddressOfLocal 1",
                 "ReturnI64",
                 "LoadLocal 0",
                 "ReturnI64"}),
       true,
       false},
      {"the caller's block that came in as a parameter",
       assemble({"StoreLocal 0", "AddressOfLocal 1", "Pop", "LoadLocal 0", "ReturnI64"}),
       true,
       true},
      {"own address in a function no Call reaches",
       assemble({"StoreLocal 0", "AddressOfLocal 1", "ReturnI64"}),
       false,
       true},
  };
  for (const Case &c : cases) {
    CAPTURE(c.name);
    std::string error;
    const bool valid = primec::validateIrModule(
        moduleWithCallee(c.body, c.called), primec::IrValidationTarget::Vm, error);
    CHECK_MESSAGE(valid == c.valid, error);
    if (!c.valid) {
      CHECK_MESSAGE(error.find("returns an address of its own frame") != std::string::npos, error);
      CHECK_MESSAGE(error.find("/callee") != std::string::npos, error);
    }
  }
}

TEST_CASE("validateIrModule rejects huge LoadLocal slot indices without OOM") {
  const uint64_t hugeSlot = std::numeric_limits<uint32_t>::max();
  {
    primec::IrModule module =
        moduleOf(assemble({"PushI64 0", "Call 1", "Pop", "PushI32 0", "ReturnI32"}));
    primec::IrFunction callee;
    callee.name = "/callee";
    callee.parameterCount = 1;
    callee.instructions = {{primec::IrOpcode::AddressOfLocal, 0},
                           {primec::IrOpcode::Pop, 0},
                           {primec::IrOpcode::LoadLocal, hugeSlot},
                           {primec::IrOpcode::ReturnI64, 0}};
    module.functions.push_back(std::move(callee));
    std::string error;
    CHECK_FALSE(primec::validateIrModule(module, primec::IrValidationTarget::Vm, error));
    CHECK_MESSAGE(error.find("local-slot analysis exceeds supported limit") != std::string::npos,
                  error);
  }
  {
    primec::IrModule taskModule = moduleOf({{primec::IrOpcode::PushI64, 0},
                                            {primec::IrOpcode::TaskSpawn, 1},
                                            {primec::IrOpcode::TaskWait, 0},
                                            {primec::IrOpcode::Pop, 0},
                                            {primec::IrOpcode::LoadLocal, hugeSlot},
                                            {primec::IrOpcode::Pop, 0},
                                            {primec::IrOpcode::PushI32, 0},
                                            {primec::IrOpcode::ReturnI32, 0}});
    primec::IrFunction worker;
    worker.name = "/worker";
    worker.parameterCount = 1;
    worker.instructions = assemble({"ReturnI64"});
    taskModule.functions.push_back(std::move(worker));
    std::string error;
    CHECK_FALSE(primec::validateIrModule(taskModule, primec::IrValidationTarget::Vm, error));
    CHECK_MESSAGE(error.find("local-slot analysis exceeds supported limit") != std::string::npos,
                  error);
  }
  {
    const uint64_t overSlotCap = uint64_t{1} << 20;
    primec::IrModule module =
        moduleOf(assemble({"PushI64 0", "Call 1", "Pop", "PushI32 0", "ReturnI32"}));
    primec::IrFunction callee;
    callee.name = "/callee";
    callee.parameterCount = 1;
    callee.instructions = {{primec::IrOpcode::AddressOfLocal, 0},
                           {primec::IrOpcode::Pop, 0},
                           {primec::IrOpcode::LoadLocal, overSlotCap},
                           {primec::IrOpcode::ReturnI64, 0}};
    module.functions.push_back(std::move(callee));
    std::string error;
    CHECK_FALSE(primec::validateIrModule(module, primec::IrValidationTarget::Vm, error));
    CHECK_MESSAGE(error.find("local-slot analysis exceeds supported limit") != std::string::npos,
                  error);
  }
}

TEST_CASE("validateIrModule allows large local frames within byte budget") {
  primec::IrModule module =
      moduleOf(assemble({"PushI64 0", "Call 1", "Pop", "PushI32 0", "ReturnI32"}));
  primec::IrFunction callee;
  callee.name = "/callee";
  callee.parameterCount = 1;
  callee.instructions.push_back({primec::IrOpcode::AddressOfLocal, 0});
  callee.instructions.push_back({primec::IrOpcode::Pop, 0});
  for (uint64_t i = 0; i < 3000; ++i) {
    callee.instructions.push_back({primec::IrOpcode::Jump, callee.instructions.size() + 1});
  }
  callee.instructions.push_back({primec::IrOpcode::LoadLocal, 25000});
  callee.instructions.push_back({primec::IrOpcode::ReturnI64, 0});
  module.functions.push_back(std::move(callee));

  std::string error;
  CHECK_MESSAGE(primec::validateIrModule(module, primec::IrValidationTarget::Vm, error), error);
}

// TODO-6931: a function of many inlined calls has thousands of local slots and blocks. The frame-address analysis
// tracks only the slots that receive an address, so a frame of 900000 slots over 70000 blocks validates, and the
// one slot holding an address is still followed to the return.
namespace {

primec::IrModule wideFrameModule(uint64_t returnedSlot) {
  primec::IrModule module =
      moduleOf(assemble({"PushI64 0", "Call 1", "Pop", "PushI32 0", "ReturnI32"}));
  primec::IrFunction callee;
  callee.name = "/callee";
  callee.parameterCount = 1;
  callee.instructions.push_back({primec::IrOpcode::AddressOfLocal, 5});
  callee.instructions.push_back({primec::IrOpcode::StoreLocal, 900000});
  for (uint64_t i = 0; i < 70000; ++i) {
    callee.instructions.push_back({primec::IrOpcode::Jump, callee.instructions.size() + 1});
  }
  callee.instructions.push_back({primec::IrOpcode::LoadLocal, returnedSlot});
  callee.instructions.push_back({primec::IrOpcode::ReturnI64, 0});
  module.functions.push_back(std::move(callee));
  return module;
}

} // namespace

TEST_CASE(
    "validateIrModule analyzes a wide frame over many blocks by the slots that hold addresses") {
  std::string error;
  CHECK_MESSAGE(
      primec::validateIrModule(wideFrameModule(899999), primec::IrValidationTarget::Vm, error),
      error);
}

TEST_CASE("validateIrModule still finds an own-frame address returned from a wide frame") {
  std::string error;
  CHECK_FALSE(
      primec::validateIrModule(wideFrameModule(900000), primec::IrValidationTarget::Vm, error));
  CHECK_MESSAGE(error.find("returns an address of its own frame") != std::string::npos, error);
}

TEST_CASE("SextI32 is folded on constants and dropped after canonical values") {
  expectGolden("const-fold",
               {"a constant is wrapped at fold time",
                assemble({"PushI64 4294967297", "SextI32", "ReturnI32"}),
                assemble({"PushI32 1", "ReturnI32"})});
  expectGolden("const-fold",
               {"an overflowing i32 add stays for run time and its sext is kept",
                assemble({"PushI32 2147483647", "PushI32 1", "AddI32", "SextI32", "ReturnI32"}),
                assemble({"PushI32 2147483647", "PushI32 1", "AddI32", "SextI32", "ReturnI32"})});
  expectGolden("peephole",
               {"a comparison result needs no sext",
                assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "SextI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "ReturnI32"})});
  expectGolden("peephole",
               {"a second sext is redundant",
                assemble({"LoadLocal 0", "SextI32", "SextI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "SextI32", "ReturnI32"})});
  expectGolden("peephole",
               {"a sext of an add is needed",
                assemble({"LoadLocal 0", "LoadLocal 1", "AddI32", "SextI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "LoadLocal 1", "AddI32", "SextI32", "ReturnI32"})});
  expectGolden("peephole",
               {"a discarded sext is dropped with its value",
                assemble({"LoadLocal 0", "SextI32", "Pop", "PushI32 0", "ReturnI32"}),
                assemble({"PushI32 0", "ReturnI32"})});
}

TEST_CASE("peephole applies bit-exact algebraic and strength-reduction rules") {
  // Multiply by zero (both operand orders, i32 and i64).
  expectGolden("peephole",
               {"0 * x i32",
                assemble({"PushI32 0", "LoadLocal 0", "MulI32", "ReturnI32"}),
                assemble({"PushI32 0", "ReturnI32"})});
  expectGolden("peephole",
               {"x * 0 i64",
                assemble({"LoadLocal 0", "PushI64 0", "MulI64", "ReturnI64"}),
                assemble({"PushI64 0", "ReturnI64"})});
  expectGolden("peephole",
               {"0 * x i64",
                assemble({"PushI64 0", "LoadLocal 0", "MulI64", "ReturnI64"}),
                assemble({"PushI64 0", "ReturnI64"})});

  // Self subtraction.
  expectGolden("peephole",
               {"x - x i32",
                assemble({"LoadLocal 0", "Dup", "SubI32", "ReturnI32"}),
                assemble({"PushI32 0", "ReturnI32"})});
  expectGolden("peephole",
               {"x - x i64",
                assemble({"LoadLocal 0", "Dup", "SubI64", "ReturnI64"}),
                assemble({"PushI64 0", "ReturnI64"})});

  // Bitwise identities and zero collapses.
  expectGolden("peephole",
               {"x & x i32",
                assemble({"LoadLocal 0", "Dup", "AndI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "ReturnI32"})});
  expectGolden("peephole",
               {"x & 0 i32",
                assemble({"LoadLocal 0", "PushI32 0", "AndI32", "ReturnI32"}),
                assemble({"PushI32 0", "ReturnI32"})});
  expectGolden("peephole",
               {"0 & x i64",
                assemble({"PushI64 0", "LoadLocal 0", "AndI64", "ReturnI64"}),
                assemble({"PushI64 0", "ReturnI64"})});
  expectGolden("peephole",
               {"x | x i64",
                assemble({"LoadLocal 0", "Dup", "OrI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "ReturnI64"})});
  expectGolden("peephole",
               {"x | 0 i32",
                assemble({"LoadLocal 0", "PushI32 0", "OrI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "ReturnI32"})});
  expectGolden("peephole",
               {"0 | x i64",
                assemble({"PushI64 0", "LoadLocal 0", "OrI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "ReturnI64"})});
  expectGolden("peephole",
               {"x ^ x i32",
                assemble({"LoadLocal 0", "Dup", "XorI32", "ReturnI32"}),
                assemble({"PushI32 0", "ReturnI32"})});
  expectGolden("peephole",
               {"x ^ x i64",
                assemble({"LoadLocal 0", "Dup", "XorI64", "ReturnI64"}),
                assemble({"PushI64 0", "ReturnI64"})});
  expectGolden("peephole",
               {"x ^ 0 i32",
                assemble({"LoadLocal 0", "PushI32 0", "XorI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "ReturnI32"})});
  expectGolden("peephole",
               {"0 ^ x i64",
                assemble({"PushI64 0", "LoadLocal 0", "XorI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "ReturnI64"})});

  // Power-of-two strength reductions.
  expectGolden("peephole",
               {"bare MulI32 x * 16 becomes ShlI64 to preserve 64-bit product",
                assemble({"LoadLocal 0", "PushI32 16", "MulI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 4", "ShlI64", "ReturnI32"})});
  expectGolden("peephole",
               {"bare MulI32 16 * x becomes ShlI64",
                assemble({"PushI32 16", "LoadLocal 0", "MulI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 4", "ShlI64", "ReturnI32"})});
  expectGolden("peephole",
               {"SextI32(MulI32(x, 16)) becomes ShlI32",
                assemble({"LoadLocal 0", "PushI32 16", "MulI32", "SextI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 4", "ShlI32", "ReturnI32"})});
  expectGolden("peephole",
               {"SextI32(MulI32(8, x)) becomes ShlI32",
                assemble({"PushI32 8", "LoadLocal 0", "MulI32", "SextI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 3", "ShlI32", "ReturnI32"})});
  expectGolden("peephole",
               {"MulI32 by non-power-of-two stays",
                assemble({"LoadLocal 0", "PushI32 12", "MulI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 12", "MulI32", "ReturnI32"})});
  expectGolden("peephole",
               {"MulI32 by INT32_MIN stays",
                assemble({"LoadLocal 0", "PushI32 -2147483648", "MulI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 -2147483648", "MulI32", "ReturnI32"})});
  expectGolden("peephole",
               {"MulI64 x * 2^62 becomes ShlI64",
                assemble({"LoadLocal 0", "PushI64 4611686018427387904", "MulI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI32 62", "ShlI64", "ReturnI64"})});
  expectGolden("peephole",
               {"MulI64 2^3 * x becomes ShlI64",
                assemble({"PushI64 8", "LoadLocal 0", "MulI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI32 3", "ShlI64", "ReturnI64"})});
  expectGolden("peephole",
               {"MulI64 by 2^63 stays (outside 1..62)",
                assemble({"LoadLocal 0", "PushI64 -9223372036854775808", "MulI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI64 -9223372036854775808", "MulI64", "ReturnI64"})});
  expectGolden("peephole",
               {"DivU64 x / 2^4 becomes ShrU64",
                assemble({"LoadLocal 0", "PushI64 16", "DivU64", "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI32 4", "ShrU64", "ReturnI64"})});
  expectGolden("peephole",
               {"DivU64 x / 2^63 becomes ShrU64",
                assemble({"LoadLocal 0", "PushI64 -9223372036854775808", "DivU64", "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI32 63", "ShrU64", "ReturnI64"})});
  expectGolden("peephole",
               {"DivU64 16 / x stays (divisor not constant)",
                assemble({"PushI64 16", "LoadLocal 0", "DivU64", "ReturnI64"}),
                assemble({"PushI64 16", "LoadLocal 0", "DivU64", "ReturnI64"})});
  expectGolden("peephole",
               {"signed DivI32 by power of two stays",
                assemble({"LoadLocal 0", "PushI32 4", "DivI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 4", "DivI32", "ReturnI32"})});
  expectGolden("peephole",
               {"signed DivI64 by power of two stays",
                assemble({"LoadLocal 0", "PushI64 8", "DivI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI64 8", "DivI64", "ReturnI64"})});

  // Redundant ZextU8.
  expectGolden("peephole",
               {"ZextU8 of ZextU8 is dropped",
                assemble({"LoadLocal 0", "ZextU8", "ZextU8", "ReturnI32"}),
                assemble({"LoadLocal 0", "ZextU8", "ReturnI32"})});
  expectGolden("peephole",
               {"ZextU8 of constant 255 is dropped",
                assemble({"PushI32 255", "ZextU8", "ReturnI32"}),
                assemble({"PushI32 255", "ReturnI32"})});
  expectGolden("peephole",
               {"ZextU8 of constant 256 stays",
                assemble({"PushI32 256", "ZextU8", "ReturnI32"}),
                assemble({"PushI32 256", "ZextU8", "ReturnI32"})});
  expectGolden("peephole",
               {"ZextU8 of negative constant stays",
                assemble({"PushI32 -1", "ZextU8", "ReturnI32"}),
                assemble({"PushI32 -1", "ZextU8", "ReturnI32"})});

  // Canonical i32 from ShlI32 needs no SextI32.
  expectGolden("peephole",
               {"SextI32 of ShlI32 is dropped",
                assemble({"LoadLocal 0", "PushI32 2", "ShlI32", "SextI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 2", "ShlI32", "ReturnI32"})});

  // Floating-point ops are never folded by integer identities.
  expectGolden("peephole",
               {"float x * 0.0 stays (NaN / -0.0)",
                assemble({"LoadLocal 0", "PushF64 0x0", "MulF64", "ReturnF64"}),
                assemble({"LoadLocal 0", "PushF64 0x0", "MulF64", "ReturnF64"})});
  expectGolden("peephole",
               {"float x - x stays (NaN / Inf)",
                assemble({"LoadLocal 0", "Dup", "SubF64", "ReturnF64"}),
                assemble({"LoadLocal 0", "Dup", "SubF64", "ReturnF64"})});
  expectGolden("peephole",
               {"f32 x * 0.0 stays",
                assemble({"LoadLocal 0", "PushF32 0x0", "MulF32", "ReturnF32"}),
                assemble({"LoadLocal 0", "PushF32 0x0", "MulF32", "ReturnF32"})});
  expectGolden("peephole",
               {"f32 x - x stays",
                assemble({"LoadLocal 0", "Dup", "SubF32", "ReturnF32"}),
                assemble({"LoadLocal 0", "Dup", "SubF32", "ReturnF32"})});
}

TEST_CASE("peephole reassociates wrapping integer and bitwise constant chains") {
  // I64 add/sub reassociation (including commutativity and wrapping overflow).
  expectGolden(
      "peephole",
      {"AddI64(AddI64(x, 3), 4) -> AddI64(x, 7)",
       assemble({"LoadLocal 0", "PushI64 3", "AddI64", "PushI64 4", "AddI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 7", "AddI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"AddI64(AddI64(3, x), 4) -> AddI64(x, 7)",
       assemble({"PushI64 3", "LoadLocal 0", "AddI64", "PushI64 4", "AddI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 7", "AddI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"AddI64(4, AddI64(x, 3)) -> AddI64(x, 7)",
       assemble({"PushI64 4", "LoadLocal 0", "PushI64 3", "AddI64", "AddI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 7", "AddI64", "ReturnI64"})});
  expectGolden("peephole",
               {"AddI64 wrapping INT64_MAX + 1 -> INT64_MIN",
                assemble({"LoadLocal 0",
                          "PushI64 9223372036854775807",
                          "AddI64",
                          "PushI64 1",
                          "AddI64",
                          "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI64 -9223372036854775808", "AddI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"AddI64(AddI64(x, 5), -5) -> x",
       assemble({"LoadLocal 0", "PushI64 5", "AddI64", "PushI64 -5", "AddI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"SubI64(AddI64(x, 10), 3) -> AddI64(x, 7)",
       assemble({"LoadLocal 0", "PushI64 10", "AddI64", "PushI64 3", "SubI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 7", "AddI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"AddI64(SubI64(x, 3), 10) -> AddI64(x, 7)",
       assemble({"LoadLocal 0", "PushI64 3", "SubI64", "PushI64 10", "AddI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 7", "AddI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"SubI64(SubI64(x, 3), 4) -> SubI64(x, 7)",
       assemble({"LoadLocal 0", "PushI64 3", "SubI64", "PushI64 4", "SubI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 7", "SubI64", "ReturnI64"})});
  expectGolden("peephole",
               {"SubI64 wrapping INT64_MAX + 1 -> INT64_MIN",
                assemble({"LoadLocal 0",
                          "PushI64 9223372036854775807",
                          "SubI64",
                          "PushI64 1",
                          "SubI64",
                          "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI64 -9223372036854775808", "SubI64", "ReturnI64"})});

  // I64 multiply reassociation (wrapping and chained into strength reduction).
  expectGolden(
      "peephole",
      {"MulI64(MulI64(x, 3), 5) -> MulI64(x, 15)",
       assemble({"LoadLocal 0", "PushI64 3", "MulI64", "PushI64 5", "MulI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 15", "MulI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"MulI64(MulI64(3, x), 5) -> MulI64(x, 15)",
       assemble({"PushI64 3", "LoadLocal 0", "MulI64", "PushI64 5", "MulI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI64 15", "MulI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"MulI64(MulI64(x, 2), 4) -> ShlI64(x, 3)",
       assemble({"LoadLocal 0", "PushI64 2", "MulI64", "PushI64 4", "MulI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "PushI32 3", "ShlI64", "ReturnI64"})});
  expectGolden("peephole",
               {"MulI64(MulI64(x, INT64_MIN), 2) wraps to 0",
                assemble({"LoadLocal 0",
                          "PushI64 -9223372036854775808",
                          "MulI64",
                          "PushI64 2",
                          "MulI64",
                          "ReturnI64"}),
                assemble({"PushI64 0", "ReturnI64"})});

  // Bare I32 reassociation (only when the combined constant fits signed 32-bit).
  expectGolden(
      "peephole",
      {"AddI32(AddI32(x, 3), 4) -> AddI32(x, 7)",
       assemble({"LoadLocal 0", "PushI32 3", "AddI32", "PushI32 4", "AddI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "PushI32 7", "AddI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"SubI32(AddI32(x, 5), 2) -> AddI32(x, 3)",
       assemble({"LoadLocal 0", "PushI32 5", "AddI32", "PushI32 2", "SubI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "PushI32 3", "AddI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"MulI32(MulI32(x, 3), 5) -> MulI32(x, 15)",
       assemble({"LoadLocal 0", "PushI32 3", "MulI32", "PushI32 5", "MulI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "PushI32 15", "MulI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"bare AddI32(AddI32(x, INT32_MAX), 1) stays because result exceeds i32",
       assemble(
           {"LoadLocal 0", "PushI32 2147483647", "AddI32", "PushI32 1", "AddI32", "ReturnI32"}),
       assemble(
           {"LoadLocal 0", "PushI32 2147483647", "AddI32", "PushI32 1", "AddI32", "ReturnI32"})});

  // Bitwise constant chains (32-bit and 64-bit).
  expectGolden(
      "peephole",
      {"(x & 255) & 15 i32 -> x & 15",
       assemble({"LoadLocal 0", "PushI32 255", "AndI32", "PushI32 15", "AndI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "PushI32 15", "AndI32", "ReturnI32"})});
  expectGolden("peephole",
               {"(x | 1) | 4 i64 -> x | 5",
                assemble({"LoadLocal 0", "PushI64 1", "OrI64", "PushI64 4", "OrI64", "ReturnI64"}),
                assemble({"LoadLocal 0", "PushI64 5", "OrI64", "ReturnI64"})});
  expectGolden(
      "peephole",
      {"(x ^ 3) ^ 5 i32 -> x ^ 6",
       assemble({"LoadLocal 0", "PushI32 3", "XorI32", "PushI32 5", "XorI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "PushI32 6", "XorI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"(x ^ 42) ^ 42 i64 -> x",
       assemble({"LoadLocal 0", "PushI64 42", "XorI64", "PushI64 42", "XorI64", "ReturnI64"}),
       assemble({"LoadLocal 0", "ReturnI64"})});

  // Float chains are never reassociated.
  expectGolden("peephole",
               {"AddF64 chain stays",
                assemble({"LoadLocal 0",
                          "PushF64 0x3ff0000000000000",
                          "AddF64",
                          "PushF64 0x4000000000000000",
                          "AddF64",
                          "ReturnF64"}),
                assemble({"LoadLocal 0",
                          "PushF64 0x3ff0000000000000",
                          "AddF64",
                          "PushF64 0x4000000000000000",
                          "AddF64",
                          "ReturnF64"})});
}

TEST_CASE("peephole folds integer comparison idioms without touching floats") {
  expectGolden(
      "peephole",
      {"CmpEqI32(CmpLtI32(a, b), 0) -> CmpGeI32(a, b)",
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "PushI32 0", "CmpEqI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpGeI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpEqI32(0, CmpLtI32(a, b)) -> CmpGeI32(a, b)",
       assemble({"PushI32 0", "LoadLocal 0", "LoadLocal 1", "CmpLtI32", "CmpEqI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpGeI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpNeI32(0, CmpLtI32(a, b)) -> CmpLtI32(a, b)",
       assemble({"PushI32 0", "LoadLocal 0", "LoadLocal 1", "CmpLtI32", "CmpNeI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpEqI32(CmpLtI32(a, b), 1) -> CmpLtI32(a, b)",
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "PushI32 1", "CmpEqI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpEqI32(1, CmpLtI32(a, b)) -> CmpLtI32(a, b)",
       assemble({"PushI32 1", "LoadLocal 0", "LoadLocal 1", "CmpLtI32", "CmpEqI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpNeI32(CmpLtI32(a, b), 1) -> CmpGeI32(a, b)",
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtI32", "PushI32 1", "CmpNeI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpGeI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpNeI32(1, CmpLtI32(a, b)) -> CmpGeI32(a, b)",
       assemble({"PushI32 1", "LoadLocal 0", "LoadLocal 1", "CmpLtI32", "CmpNeI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpGeI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpEqI32(CmpLtU64(a, b), 0) -> CmpGeU64(a, b)",
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtU64", "PushI32 0", "CmpEqI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpGeU64", "ReturnI32"})});

  // Sub-compare-zero idioms.
  expectGolden(
      "peephole",
      {"CmpEqI64(SubI64(a, b), 0) -> CmpEqI64(a, b)",
       assemble({"LoadLocal 0", "LoadLocal 1", "SubI64", "PushI64 0", "CmpEqI64", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpEqI64", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpNeI64(SubI64(a, b), 0) -> CmpNeI64(a, b)",
       assemble({"LoadLocal 0", "LoadLocal 1", "SubI64", "PushI64 0", "CmpNeI64", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpNeI64", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpEqI64(0, SubI64(a, b)) -> CmpEqI64(a, b)",
       assemble({"PushI64 0", "LoadLocal 0", "LoadLocal 1", "SubI64", "CmpEqI64", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpEqI64", "ReturnI32"})});
  expectGolden("peephole",
               {"CmpEqI64(SextI32(SubI32(a, b)), 0) stays",
                assemble({"LoadLocal 0",
                          "LoadLocal 1",
                          "SubI32",
                          "SextI32",
                          "PushI64 0",
                          "CmpEqI64",
                          "ReturnI32"}),
                assemble({"LoadLocal 0",
                          "LoadLocal 1",
                          "SubI32",
                          "SextI32",
                          "PushI64 0",
                          "CmpEqI64",
                          "ReturnI32"})});

  // Constant-on-LHS normalization.
  expectGolden("peephole",
               {"CmpLtI32(5, x) -> CmpGtI32(x, 5)",
                assemble({"PushI32 5", "LoadLocal 0", "CmpLtI32", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI32 5", "CmpGtI32", "ReturnI32"})});
  expectGolden("peephole",
               {"CmpLeU64(5, x) -> CmpGeU64(x, 5)",
                assemble({"PushI64 5", "LoadLocal 0", "CmpLeU64", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI64 5", "CmpGeU64", "ReturnI32"})});
  expectGolden("peephole",
               {"CmpEqI64(5, x) -> CmpEqI64(x, 5)",
                assemble({"PushI64 5", "LoadLocal 0", "CmpEqI64", "ReturnI32"}),
                assemble({"LoadLocal 0", "PushI64 5", "CmpEqI64", "ReturnI32"})});

  // Float comparisons are never inverted, folded, or swapped.
  expectGolden(
      "peephole",
      {"CmpEqI32(CmpLtF64(a, b), 0) stays",
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtF64", "PushI32 0", "CmpEqI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtF64", "PushI32 0", "CmpEqI32", "ReturnI32"})});
  expectGolden(
      "peephole",
      {"CmpEqI32(CmpLtF32(a, b), 1) stays",
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtF32", "PushI32 1", "CmpEqI32", "ReturnI32"}),
       assemble({"LoadLocal 0", "LoadLocal 1", "CmpLtF32", "PushI32 1", "CmpEqI32", "ReturnI32"})});
  expectGolden("peephole",
               {"CmpLtF64(1.0, x) stays",
                assemble({"PushF64 0x3ff0000000000000", "LoadLocal 0", "CmpLtF64", "ReturnI32"}),
                assemble({"PushF64 0x3ff0000000000000", "LoadLocal 0", "CmpLtF64", "ReturnI32"})});
}

TEST_CASE("loop-rotate moves a counting loop's test to its back edge") {
  expectGolden("loop-rotate",
               {"the header test is copied, inverted, in place of the back jump",
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "PushI32 0",
                          "CmpGtI32",
                          "JumpIfZero 12",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "SextI32",
                          "StoreLocal 0",
                          "Jump 2",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "PushI32 0",
                          "CmpGtI32",
                          "JumpIfZero 15",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "SextI32",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "PushI32 0",
                          "CmpLeI32",
                          "JumpIfZero 6",
                          "PushI32 0",
                          "ReturnI32"})},
               primec::IrValidationTarget::Vm);
}

TEST_CASE("loop-rotate leaves other loop shapes alone") {
  // The exit is not the instruction after the back jump.
  expectGolden("loop-rotate",
               {"an early exit elsewhere",
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "PushI32 0",
                          "CmpGtI32",
                          "JumpIfZero 14",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "SextI32",
                          "StoreLocal 0",
                          "Jump 2",
                          "PushI32 5",
                          "Pop",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "PushI32 0",
                          "CmpGtI32",
                          "JumpIfZero 14",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "SextI32",
                          "StoreLocal 0",
                          "Jump 2",
                          "PushI32 5",
                          "Pop",
                          "PushI32 0",
                          "ReturnI32"})},
               primec::IrValidationTarget::Vm);
  // A floating-point test cannot be inverted (NaN), and a header that computes more than
  // two pure pushes and a compare is not copied.
  expectGolden("loop-rotate",
               {"a header with arithmetic",
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "PushI32 1",
                          "AddI32",
                          "PushI32 0",
                          "CmpGtI32",
                          "JumpIfZero 14",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "SextI32",
                          "StoreLocal 0",
                          "Jump 2",
                          "PushI32 0",
                          "ReturnI32"}),
                assemble({"PushI32 3",
                          "StoreLocal 0",
                          "LoadLocal 0",
                          "PushI32 1",
                          "AddI32",
                          "PushI32 0",
                          "CmpGtI32",
                          "JumpIfZero 14",
                          "LoadLocal 0",
                          "PushI32 1",
                          "SubI32",
                          "SextI32",
                          "StoreLocal 0",
                          "Jump 2",
                          "PushI32 0",
                          "ReturnI32"})},
               primec::IrValidationTarget::Vm);
}

TEST_CASE("local-sroa turns accesses through a local address into local accesses") {
  // A record at slots 0..2 whose address is copied into local 3; reads and
  // writes of its fields become plain local accesses.
  expectGolden(
      "local-sroa",
      {"fields through a copied address",
       assemble({"PushI64 3",    "StoreLocal 1", "PushI64 4",  "StoreLocal 2", "AddressOfLocal 0",
                 "StoreLocal 3", "LoadLocal 3",  "PushI64 16", "AddI64",       "LoadIndirect",
                 "LoadLocal 3",  "PushI64 32",   "AddI64",     "PushI64 9",    "StoreIndirect",
                 "Pop",          "LoadLocal 3",  "PushI64 32", "AddI64",       "LoadIndirect",
                 "AddI64",       "ReturnI64"}),
       assemble({"PushI64 3",
                 "StoreLocal 0",
                 "PushI64 4",
                 "StoreLocal 1",
                 "LoadLocal 0",
                 "PushI64 9",
                 "StoreLocal 1",
                 "LoadLocal 1",
                 "AddI64",
                 "ReturnI64"})});
  expectGolden("local-sroa",
               {"a store whose result is used keeps its value",
                assemble({"AddressOfLocal 1",
                          "PushI64 5",
                          "StoreIndirect",
                          "PushI64 1",
                          "AddI64",
                          "AddressOfLocal 0",
                          "PushI64 16",
                          "AddI64",
                          "LoadIndirect",
                          "AddI64",
                          "ReturnI64"}),
                assemble({"PushI64 5",
                          "Dup",
                          "StoreLocal 0",
                          "PushI64 1",
                          "AddI64",
                          "LoadLocal 0",
                          "AddI64",
                          "ReturnI64"})});
  // The address is stored before a loop and read in it; a negative step that
  // stays in the frame is fine, and jumps to removed instructions land on the
  // next one that is left.
  expectGolden(
      "local-sroa",
      {"an address used across a loop",
       assemble({"AddressOfLocal 2", "StoreLocal 3", "PushI32 4",     "StoreLocal 0", "LoadLocal 3",
                 "PushI64 -16",      "AddI64",       "LoadIndirect",  "PushI32 10",   "CmpLtI32",
                 "JumpIfZero 20",    "LoadLocal 3",  "PushI64 16",    "SubI64",       "LoadLocal 0",
                 "PushI32 1",        "AddI32",       "StoreIndirect", "Pop",          "Jump 4",
                 "LoadLocal 0",      "ReturnI32"}),
       assemble({"PushI32 4",
                 "StoreLocal 0",
                 "LoadLocal 1",
                 "PushI32 10",
                 "CmpLtI32",
                 "JumpIfZero 11",
                 "LoadLocal 0",
                 "PushI32 1",
                 "AddI32",
                 "StoreLocal 1",
                 "Jump 2",
                 "LoadLocal 0",
                 "ReturnI32"})});
}

TEST_CASE("local-sroa leaves functions whose addresses leave them alone") {
  const std::vector<primec::IrInstruction> unchanged[] = {
      // an address printed
      assemble({"PushI32 1",
                "StoreLocal 0",
                "AddressOfLocal 0",
                "PrintI64 1",
                "PushI32 0",
                "ReturnI32"}),
      // an address returned
      assemble({"PushI32 1", "StoreLocal 0", "AddressOfLocal 0", "ReturnI64"}),
      // an address compared
      assemble({"AddressOfLocal 0", "AddressOfLocal 1", "CmpEqI64", "ReturnI32"}),
      // an address stored as data
      assemble({"AddressOfLocal 1",
                "AddressOfLocal 0",
                "StoreIndirect",
                "Pop",
                "LoadLocal 1",
                "LoadIndirect",
                "ReturnI64"}),
  };
  for (const std::vector<primec::IrInstruction> &body : unchanged) {
    expectGolden("local-sroa", {"left alone", body, body});
  }

  // An address passed to a call can be written through by the callee.
  primec::IrModule module = moduleOf(assemble(
      {"PushI64 2", "StoreLocal 0", "AddressOfLocal 0", "CallVoid 1", "LoadLocal 0", "ReturnI64"}));
  primec::IrFunction callee;
  callee.name = "/bump";
  callee.parameterCount = 1;
  callee.instructions =
      assemble({"StoreLocal 0", "LoadLocal 0", "PushI64 7", "StoreIndirect", "Pop", "ReturnVoid"});
  module.functions.push_back(callee);
  const std::string before = listing(module);
  primec::OptimizationOptions options;
  options.enabledPasses = {"local-sroa"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  CHECK(listing(module) == before);
  CHECK(report.runs.size() == 1);
  CHECK_FALSE(report.runs.front().changed);
}

TEST_CASE("local-sroa leaves addresses it cannot name exactly alone") {
  const std::vector<primec::IrInstruction> unchanged[] = {
      // an offset past the frame
      assemble({"PushI32 1",
                "StoreLocal 1",
                "AddressOfLocal 0",
                "PushI64 160",
                "AddI64",
                "LoadIndirect",
                "ReturnI64"}),
      // an offset before the frame
      assemble({"PushI32 1",
                "StoreLocal 1",
                "AddressOfLocal 0",
                "PushI64 -16",
                "AddI64",
                "LoadIndirect",
                "ReturnI64"}),
      // an unaligned offset
      assemble({"PushI32 1",
                "StoreLocal 1",
                "AddressOfLocal 0",
                "PushI64 8",
                "AddI64",
                "LoadIndirect",
                "ReturnI64"}),
      // an offset that is not a constant
      assemble({"PushI32 1",
                "StoreLocal 1",
                "AddressOfLocal 0",
                "LoadLocal 1",
                "AddI64",
                "LoadIndirect",
                "ReturnI64"}),
      // two addresses meeting in one local
      assemble({"LoadLocal 0",
                "JumpIfZero 5",
                "AddressOfLocal 1",
                "StoreLocal 3",
                "Jump 7",
                "AddressOfLocal 2",
                "StoreLocal 3",
                "LoadLocal 3",
                "LoadIndirect",
                "ReturnI64"}),
      // a local holding an address on one path only
      assemble({"LoadLocal 0",
                "JumpIfZero 4",
                "AddressOfLocal 1",
                "StoreLocal 3",
                "LoadLocal 3",
                "LoadIndirect",
                "ReturnI64"}),
      // a read through an address built from a constant (a null reference plus a field
      // offset), which the VM resolves to a slot of the entry frame
      assemble({"PushI32 0",
                "StoreLocal 2",
                "PushI64 7",
                "StoreLocal 1",
                "AddressOfLocal 0",
                "PushI64 16",
                "AddI64",
                "LoadIndirect",
                "LoadLocal 2",
                "PushI64 16",
                "AddI64",
                "LoadIndirect",
                "AddI64",
                "ReturnI64"}),
      // an address left on the stack on one path of a join
      assemble({"LoadLocal 0",
                "JumpIfZero 4",
                "AddressOfLocal 1",
                "Jump 5",
                "LoadLocal 2",
                "LoadIndirect",
                "ReturnI64"}),
  };
  for (const std::vector<primec::IrInstruction> &body : unchanged) {
    expectGolden("local-sroa", {"left alone", body, body});
  }

  // INT64_MIN arithmetic wraps cleanly without signed overflow/negation UB:
  // a single INT64_MIN subtraction leaves the address out of frame and leaves
  // the function alone; two INT64_MIN subtractions wrap back to slot 0.
  const std::vector<primec::IrInstruction> minOffsetOutOfFrame = {
      {primec::IrOpcode::PushI64, 7},
      {primec::IrOpcode::StoreLocal, 0},
      {primec::IrOpcode::AddressOfLocal, 0},
      {primec::IrOpcode::PushI64, 0x8000000000000000ull},
      {primec::IrOpcode::SubI64, 0},
      {primec::IrOpcode::LoadIndirect, 0},
      {primec::IrOpcode::ReturnI64, 0},
  };
  expectGolden(
      "local-sroa",
      {"INT64_MIN offset left alone without UB", minOffsetOutOfFrame, minOffsetOutOfFrame});
  expectGolden("local-sroa",
               {"double INT64_MIN subtraction wraps back to slot 0",
                {{primec::IrOpcode::PushI64, 42},
                 {primec::IrOpcode::StoreLocal, 0},
                 {primec::IrOpcode::AddressOfLocal, 0},
                 {primec::IrOpcode::PushI64, 0x8000000000000000ull},
                 {primec::IrOpcode::SubI64, 0},
                 {primec::IrOpcode::PushI64, 0x8000000000000000ull},
                 {primec::IrOpcode::SubI64, 0},
                 {primec::IrOpcode::LoadIndirect, 0},
                 {primec::IrOpcode::ReturnI64, 0}},
                assemble({"PushI64 42", "StoreLocal 0", "LoadLocal 0", "ReturnI64"})});

  // Forged constant stored via StoreIndirect remains a forged Constant on top of
  // the stack (rather than being replaced with Unknown), so LoadIndirect stops SROA.
  const std::vector<primec::IrInstruction> storeIndirectForged = {
      {primec::IrOpcode::PushI32, 0},
      {primec::IrOpcode::StoreLocal, 2},
      {primec::IrOpcode::PushI64, 7},
      {primec::IrOpcode::StoreLocal, 1},
      {primec::IrOpcode::AddressOfLocal, 0},
      {primec::IrOpcode::PushI64, 16},
      {primec::IrOpcode::StoreIndirect, 0},
      {primec::IrOpcode::LoadIndirect, 0},
      {primec::IrOpcode::ReturnI64, 0},
  };
  expectGolden("local-sroa",
               {"StoreIndirect propagates stored forged constant",
                storeIndirectForged,
                storeIndirectForged});

  // Forged constant arithmetic wrapping past INT64_MAX uses wrapping arithmetic cleanly.
  const std::vector<primec::IrInstruction> forgedOverflow = {
      {primec::IrOpcode::AddressOfLocal, 0},
      {primec::IrOpcode::PushI64, 0x7FFFFFFFFFFFFFFFull},
      {primec::IrOpcode::PushI64, 0x7FFFFFFFFFFFFFFFull},
      {primec::IrOpcode::AddI64, 0},
      {primec::IrOpcode::StoreIndirect, 0},
      {primec::IrOpcode::LoadIndirect, 0},
      {primec::IrOpcode::ReturnI64, 0},
  };
  expectGolden("local-sroa",
               {"forged constant overflow wraps cleanly", forgedOverflow, forgedOverflow});
}

// A backend without a fused instruction (x86_64 native) runs the opcodes as a multiply and an add: `a b c Fma` becomes
// `a b c; StoreLocal t; Mul; LoadLocal t; Add` with a local t of its own, and jump targets move with the code.
TEST_CASE("expandFusedMultiplyAdd rewrites the opcodes and renumbers jumps") {
  primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                               "JumpIfZero 7",
                                               "PushF64 0x3ff0000000400000",
                                               "PushF64 0x3fefffffff800000",
                                               "PushF64 0xbff0000000000000",
                                               "FmaF64",
                                               "ReturnF64",
                                               "PushF64 0x0",
                                               "ReturnF64"}));
  CHECK(primec::irModuleHasFusedMultiplyAdd(module));
  primec::expandFusedMultiplyAdd(module);
  CHECK_FALSE(primec::irModuleHasFusedMultiplyAdd(module));
  const primec::IrModule expected = moduleOf(assemble({"LoadLocal 0",
                                                       "JumpIfZero 10",
                                                       "PushF64 0x3ff0000000400000",
                                                       "PushF64 0x3fefffffff800000",
                                                       "PushF64 0xbff0000000000000",
                                                       "StoreLocal 1",
                                                       "MulF64",
                                                       "LoadLocal 1",
                                                       "AddF64",
                                                       "ReturnF64",
                                                       "PushF64 0x0",
                                                       "ReturnF64"}));
  CHECK_MESSAGE(listing(module) == listing(expected),
                "\nactual:\n",
                listing(module),
                "expected:\n",
                listing(expected));

  // The sequence rounds twice: 1 - 2^-60 rounds to 1 and the sum is 0, where the fused opcode gives -2^-60.
  primec::IrModule f32Module = moduleOf(assemble(
      {"PushF32 0x3f800400", "PushF32 0x3f7ff800", "PushF32 0xbf800000", "FmaF32", "ReturnF32"}));
  primec::expandFusedMultiplyAdd(f32Module);
  CHECK(listing(f32Module).find("FmaF32") == std::string::npos);
  CHECK(listing(f32Module).find("MulF32") != std::string::npos);
  CHECK(listing(f32Module).find("AddF32") != std::string::npos);
}

namespace {

// The sum 5 + 4 + 3 + 2 + 1 as a counting loop over two locals.
primec::IrModule countingLoopModule() {
  return moduleOf(assemble({"PushI32 0",
                            "StoreLocal 0",
                            "PushI32 5",
                            "StoreLocal 1",
                            "LoadLocal 1",
                            "JumpIfZero 15",
                            "LoadLocal 0",
                            "LoadLocal 1",
                            "AddI32",
                            "StoreLocal 0",
                            "LoadLocal 1",
                            "PushI32 1",
                            "SubI32",
                            "StoreLocal 1",
                            "Jump 4",
                            "LoadLocal 0",
                            "ReturnI32"}));
}

} // namespace

TEST_CASE("the optimizer hands over the SSA form it ran on") {
  primec::IrModule module = countingLoopModule();
  const optimizer_test::Outcome expected = optimizer_test::run(module);
  REQUIRE(expected.ok);
  CHECK(expected.result == 15);

  primec::OptimizationOptions options;
  options.level = 2;
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  std::optional<primec::SsaModule> ssa;
  const bool optimized = primec::optimizeIrModule(
      module, options, primec::IrValidationTarget::Vm, report, error, &ssa);
  REQUIRE_MESSAGE(optimized, error);
  REQUIRE(ssa.has_value());
  CHECK_MESSAGE(primec::verifySsaModule(*ssa, error), error);
  CHECK(ssa->functions.size() == module.functions.size());

  // The bytecode made from the SSA form runs like the module the passes wrote back.
  primec::IrModule bytecode;
  REQUIRE_MESSAGE(primec::convertSsaToPsir(*ssa, bytecode, error), error);
  CHECK(optimizer_test::run(bytecode) == expected);
  CHECK(optimizer_test::run(module) == expected);
}

TEST_CASE("the optimizer hands over no SSA form when no pass ran") {
  primec::IrModule module = countingLoopModule();
  primec::OptimizationOptions options;
  primec::IrOptimizationReport report;
  std::string error;
  std::optional<primec::SsaModule> ssa = primec::SsaModule{};
  const bool optimized = primec::optimizeIrModule(
      module, options, primec::IrValidationTarget::Vm, report, error, &ssa);
  REQUIRE_MESSAGE(optimized, error);
  CHECK_FALSE(ssa.has_value());
}

TEST_CASE("optimizeSsaModule optimizes a pre-built SsaModule identically to optimizeIrModule") {
  primec::IrModule psir = countingLoopModule();
  const optimizer_test::Outcome expected = optimizer_test::run(psir);
  REQUIRE(expected.ok);
  CHECK(expected.result == 15);

  primec::SsaModule prebuilt;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(psir, prebuilt, error, nullptr, {true}), error);

  primec::OptimizationOptions options;
  options.level = 2;
  options.verifyEachPass = true;

  primec::IrOptimizationReport psirReport;
  std::optional<primec::SsaModule> fromPsir;
  REQUIRE_MESSAGE(primec::optimizeIrModule(
                      psir, options, primec::IrValidationTarget::Vm, psirReport, error, &fromPsir),
                  error);
  REQUIRE(fromPsir.has_value());

  primec::IrOptimizationReport ssaReport;
  REQUIRE_MESSAGE(primec::optimizeSsaModule(
                      prebuilt, options, primec::IrValidationTarget::Vm, ssaReport, error),
                  error);
  CHECK_MESSAGE(primec::verifySsaModule(prebuilt, error), error);
  CHECK(primec::formatSsaModule(prebuilt) == primec::formatSsaModule(*fromPsir));

  primec::IrModule lowered;
  REQUIRE_MESSAGE(primec::convertSsaToPsir(prebuilt, lowered, error), error);
  CHECK(optimizer_test::run(lowered) == expected);

  SUBCASE("direct SSA optimization leaves source PSIR untouched until lazy conversion") {
    primec::IrModule originalPsir = countingLoopModule();
    const std::string originalDump = primec::formatIrModule(originalPsir);
    primec::SsaModule directSsa;
    REQUIRE_MESSAGE(primec::convertPsirToSsa(originalPsir, directSsa, error, nullptr, {true}),
                    error);

    primec::IrOptimizationReport directReport;
    REQUIRE_MESSAGE(primec::optimizeSsaModule(
                        directSsa, options, primec::IrValidationTarget::Vm, directReport, error),
                    error);
    CHECK(primec::formatIrModule(originalPsir) == originalDump);
    CHECK(primec::formatSsaModule(directSsa) == primec::formatSsaModule(*fromPsir));

    primec::IrModule lazyPsir;
    REQUIRE_MESSAGE(primec::convertSsaToPsir(directSsa, lazyPsir, error), error);
    CHECK(primec::formatIrModule(lazyPsir) == primec::formatIrModule(psir));
    CHECK(optimizer_test::run(lazyPsir) == expected);
  }
}

TEST_CASE("optimizeSsaModuleWithPasses verify-each catches malformed SSA") {
  primec::IrModule psir = moduleOf(assemble({"ReturnVoid"}));
  primec::SsaModule prebuilt;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(psir, prebuilt, error, nullptr, {true}), error);

  const auto breakSsa = [](primec::SsaFunction &function,
                           const primec::SsaModule &,
                           const primec::IrPassContext &,
                           bool &changed,
                           std::string &) -> bool {
    function.blocks[0].terminator = primec::SsaTerminator{};
    function.blocks[0].terminator.kind = primec::SsaTerminatorKind::Ret;
    function.blocks[0].terminator.value = 9999;
    changed = true;
    return true;
  };

  primec::IrOptimizationPass badPass;
  badPass.info = {"ssa-breaker", "test", 1, primec::IrTargetsAll};
  badPass.runSsa = +breakSsa;

  primec::OptimizationOptions options;
  options.level = 1;
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  CHECK_FALSE(primec::optimizeSsaModuleWithPasses(
      prebuilt, {badPass}, options, primec::IrValidationTarget::Any, report, error));
  CHECK(error.find("ssa-breaker") != std::string::npos);
  CHECK(error.find("SSA form is invalid") != std::string::npos);
}

TEST_CASE("tail-merge deduplicates identical cold fault blocks") {
  primec::IrModule module;
  module.stringTable = {"oob\n"};
  primec::IrFunction fn;
  fn.name = "/main";
  fn.parameterCount = 2;
  // 0..1: store params
  // 2..3: if p0 == 0 -> fault1 (10)
  // 4..5: if p1 == 0 -> fault2 (13)
  // 6..7: PushI32 0; ReturnI32
  // 8..10: fault1: PrintString #0; PushI32 3; ReturnI32
  // 11..13: fault2: PrintString #0; PushI32 3; ReturnI32
  fn.instructions = assemble({
      "StoreLocal 1",
      "StoreLocal 0",
      "LoadLocal 0",
      "JumpIfZero 8",
      "LoadLocal 1",
      "JumpIfZero 11",
      "PushI32 0",
      "ReturnI32",
      "PrintString 0",
      "PushI32 3",
      "ReturnI32",
      "PrintString 0",
      "PushI32 3",
      "ReturnI32",
  });
  // Jump targets are exact instruction indices: fault1 starts at 8, fault2 starts at 11.
  fn.instructions[3].imm = 8;
  fn.instructions[5].imm = 11;
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;

  primec::SsaModule beforeSsa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(module, beforeSsa, error, nullptr, {true}), error);
  const size_t blocksBefore = beforeSsa.functions[0].blocks.size();

  primec::OptimizationOptions options;
  options.enabledPasses = {"tail-merge"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::optional<primec::SsaModule> afterSsa;
  REQUIRE_MESSAGE(primec::optimizeIrModule(
                      module, options, primec::IrValidationTarget::Vm, report, error, &afterSsa),
                  error);
  REQUIRE(afterSsa.has_value());
  CHECK(afterSsa->functions[0].blocks.size() == blocksBefore - 1);
  CHECK_MESSAGE(primec::verifySsaModule(*afterSsa, error), error);
}

TEST_CASE("tail-merge leaves blocks with distinct messages or exit codes alone") {
  primec::IrModule module;
  module.stringTable = {"msg_a\n", "msg_b\n"};
  primec::IrFunction fn;
  fn.name = "/main";
  fn.parameterCount = 2;
  fn.instructions = assemble({
      "StoreLocal 1",
      "StoreLocal 0",
      "LoadLocal 0",
      "JumpIfZero 8",
      "LoadLocal 1",
      "JumpIfZero 11",
      "PushI32 0",
      "ReturnI32",
      "PrintString 0",
      "PushI32 3",
      "ReturnI32",
      "PrintString 1",
      "PushI32 3",
      "ReturnI32",
  });
  fn.instructions[3].imm = 8;
  fn.instructions[5].imm = 11;
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;

  primec::OptimizationOptions options;
  options.enabledPasses = {"tail-merge"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  REQUIRE_FALSE(report.runs.empty());
  CHECK_FALSE(report.runs[0].changed);

  // Distinct exit codes with identical message must also stay separate.
  module.functions[0].instructions[11].imm = 0;
  module.functions[0].instructions[12].imm = 4;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  REQUIRE_FALSE(report.runs.empty());
  CHECK_FALSE(report.runs[0].changed);
}

TEST_CASE("tail-self-loop rewrites deep tail recursion and preserves parallel copies") {
  // fn swap_count(a: i32, b: i32, k: i32) -> i32:
  //   if k == 0: return a
  //   return swap_count(b, a, k - 1)
  primec::IrModule module;
  primec::IrFunction swapFn;
  swapFn.name = "/swap_count";
  swapFn.parameterCount = 3;
  swapFn.instructions = assemble({
      "StoreLocal 2",
      "StoreLocal 1",
      "StoreLocal 0",
      "LoadLocal 2",
      "JumpIfZero 13",
      "LoadLocal 1",
      "LoadLocal 0",
      "LoadLocal 2",
      "PushI32 1",
      "SubI32",
      "Call 0",
      "ReturnI32",
      "Jump 15",
      "LoadLocal 0",
      "ReturnI32",
      "PushI32 0",
      "ReturnI32",
  });
  swapFn.instructions[4].imm = 13;
  swapFn.instructions[10].imm = 0;
  swapFn.instructions[12].imm = 15;

  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.parameterCount = 0;
  mainFn.instructions = assemble({
      "PushI32 10",
      "PushI32 20",
      "PushI32 100001",
      "Call 0",
      "ReturnI32",
  });
  mainFn.instructions[3].imm = 0;

  module.functions.push_back(std::move(swapFn));
  module.functions.push_back(std::move(mainFn));
  module.entryIndex = 1;

  primec::OptimizationOptions options;
  options.enabledPasses = {"tail-self-loop"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  std::optional<primec::SsaModule> ssa;
  REQUIRE_MESSAGE(primec::optimizeIrModule(
                      module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                  error);
  REQUIRE(ssa.has_value());
  CHECK_MESSAGE(primec::verifySsaModule(*ssa, error), error);

  // Self-call inside /swap_count should be eliminated.
  for (const primec::SsaBlock &block : ssa->functions[0].blocks) {
    for (const primec::SsaInstruction &inst : block.instructions) {
      CHECK(inst.op != primec::IrOpcode::Call);
    }
  }

  // 100001 swaps of (10, 20) returns 20 and executes in O(1) stack on the VM.
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE_MESSAGE(outcome.ok, outcome.error);
  CHECK(outcome.result == 20);
}

TEST_CASE("tail-self-loop leaves non-tail recursion and local-address functions alone") {
  // Non-tail: return 1 + f(n - 1)
  primec::IrModule module;
  primec::IrFunction fn;
  fn.name = "/non_tail";
  fn.parameterCount = 1;
  fn.instructions = assemble({
      "StoreLocal 0",
      "LoadLocal 0",
      "JumpIfZero 10",
      "PushI32 1",
      "LoadLocal 0",
      "PushI32 1",
      "SubI32",
      "Call 0",
      "AddI32",
      "ReturnI32",
      "PushI32 0",
      "ReturnI32",
  });
  fn.instructions[2].imm = 10;
  fn.instructions[7].imm = 0;
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;

  primec::OptimizationOptions options;
  options.enabledPasses = {"tail-self-loop"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  REQUIRE_FALSE(report.runs.empty());
  CHECK_FALSE(report.runs[0].changed);

  // Local address escape: AddressOfLocal prevents tail-self-loop.
  primec::IrModule escaped;
  primec::IrFunction efn;
  efn.name = "/escaped";
  efn.parameterCount = 1;
  efn.instructions = assemble({
      "StoreLocal 0",
      "AddressOfLocal 0",
      "Pop",
      "LoadLocal 0",
      "JumpIfZero 10",
      "LoadLocal 0",
      "PushI32 1",
      "SubI32",
      "Call 0",
      "ReturnI32",
      "PushI32 0",
      "ReturnI32",
  });
  efn.instructions[4].imm = 10;
  efn.instructions[8].imm = 0;
  escaped.functions.push_back(std::move(efn));
  escaped.entryIndex = 0;

  REQUIRE_MESSAGE(
      primec::optimizeIrModule(escaped, options, primec::IrValidationTarget::Vm, report, error),
      error);
  REQUIRE_FALSE(report.runs.empty());
  CHECK_FALSE(report.runs[0].changed);
}

TEST_CASE("sccp propagates constants across branches and block parameters") {
  // Always takes the true arm, passes constant 42 into the join, folds the branch and arithmetic away.
  expectGolden("sccp",
               {"constant condition folds CondBr and removes unreachable arm",
                assemble({"PushI32 1",
                          "JumpIfZero 4",
                          "PushI32 42",
                          "Jump 5",
                          "LoadLocal 0",
                          "PushI32 1",
                          "AddI32",
                          "ReturnI32"}),
                assemble({"PushI32 43", "ReturnI32"}),
                0});

  // When a join receives a constant along the only executable edge, it propagates through
  // arithmetic at the join too.
  primec::IrModule module = moduleOf(assemble({"PushI32 0",
                                               "JumpIfZero 4",
                                               "LoadLocal 0",
                                               "Jump 5",
                                               "PushI32 10",
                                               "PushI32 5",
                                               "AddI32",
                                               "ReturnI32"}),
                                     0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"sccp"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CHECK(text.find("AddI32") == std::string::npos);
  CHECK(text.find("JumpIfZero") == std::string::npos);
  CHECK(text.find("LoadLocal") == std::string::npos);
  CHECK(text.find("PushI32 15") != std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 15);
}

TEST_CASE("sccp does not let dead edges poison joins") {
  // Dead edge passes a non-constant (parameter 0); live edge passes constant 7.
  // Because the false edge is never executable, the join parameter stays constant 7.
  primec::IrModule module = moduleOf(assemble({"PushI32 1",
                                               "JumpIfZero 4",
                                               "PushI32 7",
                                               "Jump 5",
                                               "LoadLocal 0",
                                               "PushI32 3",
                                               "AddI32",
                                               "ReturnI32"}),
                                     0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"sccp"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CHECK(text.find("JumpIfZero") == std::string::npos);
  CHECK(text.find("AddI32") == std::string::npos);
  CHECK(text.find("PushI32 10") != std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 10);
}

TEST_CASE("sccp folds constant-initialized locals into entry guards and exit flags") {
  // Pattern matching float_series / aggregate / json_scan / vector_sum:
  //   local 0 = 20000000;
  //   if (local 0 < 0) return 1;
  //   local 1 = 1;
  //   if (local 1 != 0) return 7;
  //   return 9;
  primec::IrModule module = moduleOf(assemble({"PushI32 20000000",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "PushI32 0",
                                               "CmpLtI32",
                                               "JumpIfZero 8",
                                               "PushI32 1",
                                               "ReturnI32",
                                               "PushI32 1",
                                               "StoreLocal 1",
                                               "LoadLocal 1",
                                               "JumpIfZero 14",
                                               "PushI32 7",
                                               "ReturnI32",
                                               "PushI32 9",
                                               "ReturnI32"}),
                                     0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"sccp"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CHECK(text.find("CmpLtI32") == std::string::npos);
  CHECK(text.find("JumpIfZero") == std::string::npos);
  CHECK(text.find("LoadLocal") == std::string::npos);
  CHECK(text.find("PushI32 7") != std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 7);
}

TEST_CASE("sccp keeps loop-invariant constant local and widens loop-modified local") {
  // local 0 = 5 (loop-invariant constant)
  // local 1 = 0 (loop counter, modified each iteration -> must be Overdefined)
  // while (local 1 < local 0) { local 1 = local 1 + 1; }
  // return local 1;
  primec::IrModule module = moduleOf(assemble({"PushI32 5",
                                               "StoreLocal 0",
                                               "PushI32 0",
                                               "StoreLocal 1",
                                               "LoadLocal 1",
                                               "LoadLocal 0",
                                               "CmpLtI32",
                                               "JumpIfZero 12",
                                               "LoadLocal 1",
                                               "PushI32 1",
                                               "AddI32",
                                               "StoreLocal 1",
                                               "Jump 4",
                                               "LoadLocal 1",
                                               "ReturnI32"}),
                                     0);
  // Fix JumpIfZero target: index 13 is LoadLocal 1 (return).
  module.functions[0].instructions[7].imm = 13;

  primec::OptimizationOptions options;
  options.enabledPasses = {"sccp"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CAPTURE(text);
  // Loop-invariant LoadLocal local 0 must be folded to PushI32 5.
  CHECK(text.find("LoadLocal local 0") == std::string::npos);
  // Loop-modified local 1 must remain live (not falsely folded to 0 or 1).
  CHECK(text.find("LoadLocal local 1") != std::string::npos);
  CHECK(text.find("CmpLtI32") != std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 5);
}

TEST_CASE("sccp does not fold division by zero") {
  primec::IrModule module =
      moduleOf(assemble({"PushI32 10", "PushI32 0", "DivI32", "ReturnI32"}), 0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"sccp"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CHECK(text.find("DivI32") != std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  CHECK_FALSE(outcome.ok);
}

TEST_CASE("sccp folds entry guard on float_series and aggregate shaped IR") {
  // Entry guard with i64 count (like float_series 20000000 / aggregate 5000000).
  for (const char *pushCount : {"PushI64 20000000", "PushI64 5000000"}) {
    CAPTURE(pushCount);
    primec::IrModule module = moduleOf(assemble({pushCount,
                                                 "StoreLocal 0",
                                                 "LoadLocal 0",
                                                 "PushI64 0",
                                                 "CmpLtI64",
                                                 "JumpIfZero 8",
                                                 "PushI32 1",
                                                 "ReturnI32",
                                                 "PushI32 0",
                                                 "ReturnI32"}),
                                       0);
    primec::OptimizationOptions options;
    options.enabledPasses = {"sccp"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
        error);
    const std::string text = listing(module);
    CHECK(text.find("CmpLtI64") == std::string::npos);
    CHECK(text.find("JumpIfZero") == std::string::npos);
    const optimizer_test::Outcome outcome = optimizer_test::run(module);
    REQUIRE(outcome.ok);
    CHECK(outcome.result == 0);
  }
}

TEST_CASE("licm hoists pure loop-invariant arithmetic into preheader") {
  // local 0 = a (2), local 1 = b (3), local 2 = c (4), local 3 = n (5)
  // local 4 = 0 (i), local 5 = 0 (sum)
  // while (i < n) {
  //   sum = sum + (a * b + c);
  //   i = i + 1;
  // }
  // return sum;
  primec::IrModule module = moduleOf(assemble({"PushI32 2",
                                               "StoreLocal 0",
                                               "PushI32 3",
                                               "StoreLocal 1",
                                               "PushI32 4",
                                               "StoreLocal 2",
                                               "PushI32 5",
                                               "StoreLocal 3",
                                               "PushI32 0",
                                               "StoreLocal 4",
                                               "PushI32 0",
                                               "StoreLocal 5",
                                               // 12: loop header
                                               "LoadLocal 4",
                                               "LoadLocal 3",
                                               "CmpLtI32",
                                               "JumpIfZero 29",
                                               // 16: loop body
                                               "LoadLocal 5",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "MulI32",
                                               "LoadLocal 2",
                                               "AddI32",
                                               "AddI32",
                                               "StoreLocal 5",
                                               "LoadLocal 4",
                                               "PushI32 1",
                                               "AddI32",
                                               "StoreLocal 4",
                                               "Jump 12",
                                               // 29: exit
                                               "LoadLocal 5",
                                               "ReturnI32"}),
                                     0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"licm"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CAPTURE(text);
  // MulI32 must now appear before the loop header comparison (CmpLtI32).
  const size_t mulPos = text.find("MulI32");
  const size_t cmpPos = text.find("CmpLtI32");
  REQUIRE(mulPos != std::string::npos);
  REQUIRE(cmpPos != std::string::npos);
  CHECK(mulPos < cmpPos);
  // Verify runtime result: a=2, b=3, c=4, n=5 -> 5 * (2*3 + 4) = 50.
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 50);
}

TEST_CASE("licm hoists loop-invariant local load and leaves loop-modified local") {
  // local 0 = x (7, invariant), local 1 = n (4, invariant)
  // local 2 = 0 (i, modified), local 3 = 0 (sum, modified)
  // while (i < n) {
  //   sum = sum + x;
  //   i = i + 1;
  // }
  // return sum;
  primec::IrModule module = moduleOf(assemble({"PushI32 7",
                                               "StoreLocal 0",
                                               "PushI32 4",
                                               "StoreLocal 1",
                                               "PushI32 0",
                                               "StoreLocal 2",
                                               "PushI32 0",
                                               "StoreLocal 3",
                                               // 8: loop header
                                               "LoadLocal 2",
                                               "LoadLocal 1",
                                               "CmpLtI32",
                                               "JumpIfZero 21",
                                               // 12: loop body
                                               "LoadLocal 3",
                                               "LoadLocal 0",
                                               "AddI32",
                                               "StoreLocal 3",
                                               "LoadLocal 2",
                                               "PushI32 1",
                                               "AddI32",
                                               "StoreLocal 2",
                                               "Jump 8",
                                               // 21: exit
                                               "LoadLocal 3",
                                               "ReturnI32"}),
                                     0);

  primec::OptimizationOptions options;
  options.enabledPasses = {"licm"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CAPTURE(text);
  // Local-home coalescing folds the hoisted invariant load alias back into local 0 without a
  // pre-loop spill slot; the loop-modified LoadLocal local 2 still loads inside the loop.
  const size_t cmpPos = text.find("CmpLtI32");
  REQUIRE(cmpPos != std::string::npos);
  CHECK(text.find("locals=4") != std::string::npos);
  CHECK(text.find("LoadLocal local 0") != std::string::npos);
  const size_t load2InLoop = text.find("LoadLocal local 2", cmpPos);
  CHECK(load2InLoop != std::string::npos);
  // Verify runtime result: x=7, n=4 -> 28.
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 28);
}

TEST_CASE("licm does not hoist trapping DivI32 from inside a conditional branch") {
  // local 0 = a (10), local 1 = b (0), local 2 = flag (0), local 3 = n (3)
  // local 4 = 0 (i), local 5 = 0 (acc)
  // while (i < n) {
  //   if (flag != 0) {
  //     acc = acc + (a / b);
  //   }
  //   i = i + 1;
  // }
  // return acc;
  primec::IrModule module = moduleOf(assemble({"PushI32 10",
                                               "StoreLocal 0",
                                               "PushI32 0",
                                               "StoreLocal 1",
                                               "PushI32 0",
                                               "StoreLocal 2",
                                               "PushI32 3",
                                               "StoreLocal 3",
                                               "PushI32 0",
                                               "StoreLocal 4",
                                               "PushI32 0",
                                               "StoreLocal 5",
                                               // 12: loop header
                                               "LoadLocal 4",
                                               "LoadLocal 3",
                                               "CmpLtI32",
                                               "JumpIfZero 29",
                                               // 16: if (flag != 0)
                                               "LoadLocal 2",
                                               "JumpIfZero 24",
                                               // 18: then
                                               "LoadLocal 5",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "DivI32",
                                               "AddI32",
                                               "StoreLocal 5",
                                               // 24: i = i + 1
                                               "LoadLocal 4",
                                               "PushI32 1",
                                               "AddI32",
                                               "StoreLocal 4",
                                               "Jump 12",
                                               // 29: exit
                                               "LoadLocal 5",
                                               "ReturnI32"}),
                                     0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"licm"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CAPTURE(text);
  // DivI32 must NOT be hoisted before CmpLtI32.
  const size_t divPos = text.find("DivI32");
  const size_t cmpPos = text.find("CmpLtI32");
  REQUIRE(divPos != std::string::npos);
  REQUIRE(cmpPos != std::string::npos);
  CHECK(divPos > cmpPos);
  // With flag=0 and b=0, the loop must NOT divide by zero and must return 0.
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 0);
}

TEST_CASE("licm preserves zero-trip loop semantics") {
  const auto runWithN = [](const char *pushN) -> optimizer_test::Outcome {
    primec::IrModule module = moduleOf(assemble({"PushI32 2",
                                                 "StoreLocal 0",
                                                 "PushI32 3",
                                                 "StoreLocal 1",
                                                 "PushI32 4",
                                                 "StoreLocal 2",
                                                 pushN,
                                                 "StoreLocal 3",
                                                 "PushI32 0",
                                                 "StoreLocal 4",
                                                 "PushI32 42",
                                                 "StoreLocal 5",
                                                 // 12: loop header
                                                 "LoadLocal 4",
                                                 "LoadLocal 3",
                                                 "CmpLtI32",
                                                 "JumpIfZero 29",
                                                 // 16: loop body
                                                 "LoadLocal 5",
                                                 "LoadLocal 0",
                                                 "LoadLocal 1",
                                                 "MulI32",
                                                 "LoadLocal 2",
                                                 "AddI32",
                                                 "AddI32",
                                                 "StoreLocal 5",
                                                 "LoadLocal 4",
                                                 "PushI32 1",
                                                 "AddI32",
                                                 "StoreLocal 4",
                                                 "Jump 12",
                                                 // 29: exit
                                                 "LoadLocal 5",
                                                 "ReturnI32"}),
                                       0);
    primec::OptimizationOptions options;
    options.enabledPasses = {"licm"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
        error);
    return optimizer_test::run(module);
  };
  // Zero iterations: must return initial sum (42).
  const optimizer_test::Outcome zeroOutcome = runWithN("PushI32 0");
  REQUIRE(zeroOutcome.ok);
  CHECK(zeroOutcome.result == 42);
  // Non-zero iterations: 42 + 3 * (2*3 + 4) = 72.
  const optimizer_test::Outcome nonzeroOutcome = runWithN("PushI32 3");
  REQUIRE(nonzeroOutcome.ok);
  CHECK(nonzeroOutcome.result == 72);
}

TEST_CASE("mem2reg promotes straight-line local store and load") {
  primec::IrModule module = moduleOf(
      assemble({"PushI32 42", "StoreLocal 0", "LoadLocal 0", "PushI32 1", "AddI32", "ReturnI32"}),
      0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"mem2reg"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  const std::string text = listing(module);
  CAPTURE(text);
  CHECK(text.find("StoreLocal") == std::string::npos);
  CHECK(text.find("LoadLocal") == std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 43);
}

TEST_CASE("mem2reg inserts block parameter at branch join") {
  // Branch on argc (0 args -> false arm = 20, 1 arg -> true arm = 10). Local 0 is stored on both
  // arms and loaded at the join block.
  primec::IrModule module = moduleOf(assemble({"PushArgc",
                                               "JumpIfZero 5",
                                               "PushI32 10",
                                               "StoreLocal 0",
                                               "Jump 7",
                                               "PushI32 20",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "ReturnI32"}),
                                     0);
  primec::SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(module, ssa, error), error);
  primec::OptimizationOptions options;
  options.enabledPasses = {"mem2reg"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  REQUIRE_MESSAGE(
      primec::optimizeSsaModule(ssa, options, primec::IrValidationTarget::Any, report, error),
      error);
  REQUIRE_MESSAGE(primec::verifySsaModule(ssa, error), error);
  const std::string ssaText = primec::formatSsaModule(ssa);
  CAPTURE(ssaText);
  // Join block must gain a block parameter and no StoreLocal/LoadLocal #0 should remain.
  CHECK(ssaText.find("StoreLocal #0") == std::string::npos);
  CHECK(ssaText.find("LoadLocal #0") == std::string::npos);
  bool hasJoinParam = false;
  for (size_t b = 1; b < ssa.functions[0].blocks.size(); ++b) {
    if (!ssa.functions[0].blocks[b].params.empty()) {
      hasJoinParam = true;
      break;
    }
  }
  CHECK(hasJoinParam);

  primec::IrModule lowered;
  REQUIRE_MESSAGE(primec::convertSsaToPsir(ssa, lowered, error), error);
  const optimizer_test::Outcome t = optimizer_test::run(lowered, {"arg"});
  REQUIRE(t.ok);
  CHECK(t.result == 10);
  const optimizer_test::Outcome f = optimizer_test::run(lowered, {});
  REQUIRE(f.ok);
  CHECK(f.result == 20);
}

TEST_CASE("mem2reg leaves loop-carried local untouched") {
  // i = 0; while (i < 5) { i = i + 1; } return i;
  // Loop-carried locals require a phi at the loop header, which mem2reg skips so SsaToPsir does
  // not emit back-edge parallel-copy shuffles or hide loop-carried accumulators from if-convert.
  primec::IrModule module = moduleOf(assemble({"PushI32 0",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "PushI32 5",
                                               "CmpLtI32",
                                               "JumpIfZero 11",
                                               "LoadLocal 0",
                                               "PushI32 1",
                                               "AddI32",
                                               "StoreLocal 0",
                                               "Jump 2",
                                               "LoadLocal 0",
                                               "ReturnI32"}),
                                     0);
  primec::SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(module, ssa, error), error);
  primec::OptimizationOptions options;
  options.enabledPasses = {"mem2reg"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  REQUIRE_MESSAGE(
      primec::optimizeSsaModule(ssa, options, primec::IrValidationTarget::Any, report, error),
      error);
  REQUIRE_MESSAGE(primec::verifySsaModule(ssa, error), error);
  CHECK(report.runs.size() == 1);
  CHECK_FALSE(report.runs[0].changed);
  const std::string ssaText = primec::formatSsaModule(ssa);
  CAPTURE(ssaText);
  CHECK(ssaText.find("StoreLocal #0") != std::string::npos);
  CHECK(ssaText.find("LoadLocal #0") != std::string::npos);

  primec::IrModule lowered;
  REQUIRE_MESSAGE(primec::convertSsaToPsir(ssa, lowered, error), error);
  const optimizer_test::Outcome outcome = optimizer_test::run(lowered);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 5);
}

TEST_CASE("mem2reg leaves pinned and FileReadByte locals untouched") {
  // Pinned via AddressOfLocal.
  {
    primec::IrModule module = moduleOf(assemble({"PushI32 7",
                                                 "StoreLocal 0",
                                                 "AddressOfLocal 0",
                                                 "LoadIndirect",
                                                 "Pop",
                                                 "LoadLocal 0",
                                                 "ReturnI32"}),
                                       0);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem2reg"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
        error);
    CHECK(report.runs.size() == 1);
    CHECK_FALSE(report.runs[0].changed);
    const std::string text = listing(module);
    CHECK(text.find("StoreLocal local 0") != std::string::npos);
    CHECK(text.find("LoadLocal local 0") != std::string::npos);
  }
  // Written by FileReadByte (local 0 is handle/param 0, local 1 is target).
  {
    primec::IrModule module = moduleOf(assemble({"PushI32 99",
                                                 "StoreLocal 1",
                                                 "LoadLocal 0",
                                                 "FileReadByte 1",
                                                 "Pop",
                                                 "LoadLocal 1",
                                                 "ReturnI32"}),
                                       1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem2reg"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
        error);
    CHECK(report.runs.size() == 1);
    CHECK_FALSE(report.runs[0].changed);
    const std::string text = listing(module);
    CHECK(text.find("StoreLocal local 1") != std::string::npos);
    CHECK(text.find("LoadLocal local 1") != std::string::npos);
  }
}

TEST_CASE("erase-proved-checks runs cleanly after mem2reg") {
  primec::IrModule module = moduleOf(assemble({"PushI32 5",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "PushI32 0",
                                               "CmpLtI32",
                                               "JumpIfZero 7",
                                               "Trap 1",
                                               "LoadLocal 0",
                                               "ReturnI32"}),
                                     0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"mem2reg", "erase-proved-checks"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::optional<primec::SsaModule> ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::optimizeIrModule(
                      module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                  error);
  REQUIRE(ssa.has_value());
  const std::string ssaText = primec::formatSsaModule(*ssa);
  CAPTURE(ssaText);
  CHECK(ssaText.find("StoreLocal") == std::string::npos);
  CHECK(ssaText.find("LoadLocal") == std::string::npos);
  const std::string text = listing(module);
  CAPTURE(text);
  CHECK(text.find("Trap") == std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 5);
}

namespace {

size_t countOccurrences(const std::string &text, const std::string &needle) {
  size_t count = 0;
  for (size_t pos = text.find(needle); pos != std::string::npos;
       pos = text.find(needle, pos + needle.size())) {
    ++count;
  }
  return count;
}

void runGvnOnly(primec::IrModule &module) {
  primec::OptimizationOptions options;
  options.enabledPasses = {"gvn"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
      error);
  CHECK_MESSAGE(
      primec::verifyIrModuleForOptimization(module, primec::IrValidationTarget::Any, error), error);
}

} // namespace

TEST_CASE("gvn eliminates identical pure ops in dominated blocks") {
  primec::IrModule module = moduleOf(assemble({"PushI32 6",
                                               "StoreLocal 0",
                                               "PushI32 7",
                                               "StoreLocal 1",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "MulI32",
                                               "StoreLocal 2",
                                               "LoadLocal 0",
                                               "JumpIfZero 16",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "MulI32",
                                               "LoadLocal 2",
                                               "AddI32",
                                               "ReturnI32",
                                               "LoadLocal 2",
                                               "ReturnI32"}),
                                     0);
  const optimizer_test::Outcome before = optimizer_test::run(module);
  REQUIRE(before.ok);
  runGvnOnly(module);
  const std::string text = listing(module);
  CAPTURE(text);
  CHECK(countOccurrences(text, "MulI32") == 1);
  const optimizer_test::Outcome after = optimizer_test::run(module);
  REQUIRE(after.ok);
  CHECK(after.result == before.result);
  CHECK(after.result == 84);
}

TEST_CASE("gvn eliminates commutative binary ops") {
  primec::IrModule module = moduleOf(assemble({"PushI32 13",
                                               "StoreLocal 0",
                                               "PushI32 29",
                                               "StoreLocal 1",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "AddI32",
                                               "LoadLocal 1",
                                               "LoadLocal 0",
                                               "AddI32",
                                               "SubI32",
                                               "ReturnI32"}),
                                     0);
  runGvnOnly(module);
  const std::string text = listing(module);
  CAPTURE(text);
  CHECK(countOccurrences(text, "AddI32") == 1);
  const optimizer_test::Outcome after = optimizer_test::run(module);
  REQUIRE(after.ok);
  CHECK(after.result == 0);
}

TEST_CASE("gvn does not CSE division or side-effecting ops") {
  // DivI32, DivI64, DivU64 must stay duplicated so trapping behavior is preserved.
  for (const char *divOp : {"DivI32", "DivI64", "DivU64"}) {
    CAPTURE(divOp);
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "LoadLocal 1",
                                                 divOp,
                                                 "Pop",
                                                 "LoadLocal 0",
                                                 "LoadLocal 1",
                                                 divOp,
                                                 "ReturnI32"}),
                                       2);
    runGvnOnly(module);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(countOccurrences(text, divOp) == 2);
  }
  // HeapAlloc is side-effecting and must not be CSE'd.
  primec::IrModule allocModule = moduleOf(assemble({"PushI64 8",
                                                    "HeapAlloc",
                                                    "Pop",
                                                    "PushI64 8",
                                                    "HeapAlloc",
                                                    "Pop",
                                                    "PushI32 0",
                                                    "ReturnI32"}),
                                          0);
  runGvnOnly(allocModule);
  const std::string allocText = listing(allocModule);
  CAPTURE(allocText);
  CHECK(countOccurrences(allocText, "HeapAlloc") == 2);
}

TEST_CASE("gvn eliminates un-clobbered LoadLocal and resets on StoreLocal") {
  // Two loads of local 0 with no intervening store collapse to one; after StoreLocal 0, the third
  // load stays live.
  primec::IrModule module = moduleOf(assemble({"PushI32 3",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "LoadLocal 0",
                                               "AddI32",
                                               "PushI32 5",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "AddI32",
                                               "ReturnI32"}),
                                     0);
  const optimizer_test::Outcome before = optimizer_test::run(module);
  REQUIRE(before.ok);
  runGvnOnly(module);
  const std::string text = listing(module);
  CAPTURE(text);
  // Local-home coalescing folds the GVN-cached alias back into local 0 so no spill slot is
  // allocated (only the two original stores remain, locals=1).
  CHECK(text.find("locals=1") != std::string::npos);
  CHECK(countOccurrences(text, "StoreLocal") == 2);
  const optimizer_test::Outcome after = optimizer_test::run(module);
  REQUIRE(after.ok);
  CHECK(after.result == before.result);
  CHECK(after.result == 11);
}

TEST_CASE("gvn does not cross-CSE non-dominating sibling blocks") {
  primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                               "JumpIfZero 6",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "MulI32",
                                               "ReturnI32",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "MulI32",
                                               "ReturnI32"}),
                                     2);
  runGvnOnly(module);
  const std::string text = listing(module);
  CAPTURE(text);
  CHECK(countOccurrences(text, "MulI32") == 2);
}

TEST_CASE("gvn skips cross-block deduplication of trivial constants") {
  primec::IrModule module = moduleOf(assemble({"PushI32 123",
                                               "StoreLocal 0",
                                               "LoadLocal 1",
                                               "JumpIfZero 8",
                                               "PushI32 123",
                                               "LoadLocal 0",
                                               "AddI32",
                                               "ReturnI32",
                                               "PushI32 123",
                                               "ReturnI32"}),
                                     2);
  runGvnOnly(module);
  const std::string text = listing(module);
  CAPTURE(text);
  CHECK(countOccurrences(text, "PushI32 123") >= 2);
  CHECK(countOccurrences(text, "StoreLocal") <= 1);
}

TEST_CASE("licm does not hoist standalone trivial constants out of a loop") {
  primec::IrModule module = moduleOf(assemble({"PushI32 0",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "CmpLtI32",
                                               "JumpIfZero 13",
                                               "PushI32 123",
                                               "PrintI32",
                                               "LoadLocal 0",
                                               "PushI32 1",
                                               "AddI32",
                                               "StoreLocal 0",
                                               "Jump 2",
                                               "PushI32 0",
                                               "ReturnI32"}),
                                     2);
  primec::OptimizationOptions options;
  options.enabledPasses = {"licm"};
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  const std::string text = listing(module);
  CAPTURE(text);
  // PushI32 123 must stay inside the loop body, not hoisted into a preheader spill.
  const size_t jumpIfZeroPos = text.find("JumpIfZero");
  const size_t push123Pos = text.find("PushI32 123");
  REQUIRE(jumpIfZeroPos != std::string::npos);
  REQUIRE(push123Pos != std::string::npos);
  CHECK(push123Pos > jumpIfZeroPos);
}

TEST_CASE("cfg-simplify merges single-predecessor linear blocks with and without params") {
  // Without block params: three linear blocks collapse into one.
  expectGolden(
      "cfg-simplify",
      {"linear chain without block params merges into entry block",
       assemble({"PushI32 3",
                 "Jump 2",
                 "PushI32 4",
                 "AddI32",
                 "Jump 5",
                 "PushI32 5",
                 "AddI32",
                 "ReturnI32"}),
       assemble({"PushI32 3", "PushI32 4", "AddI32", "PushI32 5", "AddI32", "ReturnI32"})});

  // With block params: constant branch makes the join single-predecessor carrying a param.
  {
    primec::IrModule module = moduleOf(assemble({"PushI32 1",
                                                 "JumpIfZero 4",
                                                 "LoadLocal 0",
                                                 "Jump 5",
                                                 "PushI32 9",
                                                 "PushI32 1",
                                                 "AddI32",
                                                 "ReturnI32"}),
                                       1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"cfg-simplify"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    REQUIRE(ssa->functions.size() == 1);
    CHECK(ssa->functions[0].blocks.size() == 1);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(text.find("Jump") == std::string::npos);
    CHECK(text.find("AddI32") != std::string::npos);
  }
}

TEST_CASE("cfg-simplify does not merge self-loops or multi-predecessor blocks") {
  // Self-loop remains a single block branching to itself.
  expectGolden("cfg-simplify",
               {"self-loop is not merged into itself",
                assemble({"LoadLocal 0", "StoreLocal 0", "Jump 0"}),
                assemble({"LoadLocal 0", "StoreLocal 0", "Jump 0"}),
                1});

  // Multi-predecessor block stays separate.
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "JumpIfZero 4",
                                                 "PushI32 1",
                                                 "Jump 5",
                                                 "PushI32 2",
                                                 "PushI32 10",
                                                 "AddI32",
                                                 "ReturnI32"}),
                                       1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"cfg-simplify"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    REQUIRE(ssa->functions.size() == 1);
    CHECK(ssa->functions[0].blocks.size() >= 3);
  }
}

TEST_CASE(
    "cfg-simplify canonicalizes negated integer branch conditions and preserves float compares") {
  // CmpEqI32(x, 0) in CondBr drops the comparison and swaps arms.
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "PushI32 0",
                                                 "CmpEqI32",
                                                 "JumpIfZero 6",
                                                 "PushI32 10",
                                                 "ReturnI32",
                                                 "PushI32 20",
                                                 "ReturnI32"}),
                                       1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"cfg-simplify"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    CHECK(ssaText.find("CmpEqI32") == std::string::npos);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(text.find("CmpEqI32") == std::string::npos);
  }

  // CmpEqI64(x, 0) in CondBr drops the comparison and swaps arms.
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "PushI64 0",
                                                 "CmpEqI64",
                                                 "JumpIfZero 6",
                                                 "PushI32 10",
                                                 "ReturnI32",
                                                 "PushI32 20",
                                                 "ReturnI32"}),
                                       1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"cfg-simplify"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    CHECK(ssaText.find("CmpEqI64") == std::string::npos);
  }

  // CmpEqI32(CmpLtI32(a, b), 0) drops the CmpEqI32 and keeps CmpLtI32.
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "LoadLocal 1",
                                                 "CmpLtI32",
                                                 "PushI32 0",
                                                 "CmpEqI32",
                                                 "JumpIfZero 8",
                                                 "PushI32 1",
                                                 "ReturnI32",
                                                 "PushI32 2",
                                                 "ReturnI32"}),
                                       2);
    primec::OptimizationOptions options;
    options.enabledPasses = {"cfg-simplify"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    CHECK(ssaText.find("CmpEqI32") == std::string::npos);
    CHECK(ssaText.find("CmpLtI32") != std::string::npos);
  }

  // Float comparison wrapped in CmpEqI32(..., 0) is NOT folded.
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "LoadLocal 1",
                                                 "CmpLtF32",
                                                 "PushI32 0",
                                                 "CmpEqI32",
                                                 "JumpIfZero 8",
                                                 "PushI32 1",
                                                 "ReturnI32",
                                                 "PushI32 2",
                                                 "ReturnI32"}),
                                       2);
    primec::OptimizationOptions options;
    options.enabledPasses = {"cfg-simplify"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    CHECK(ssaText.find("CmpEqI32") != std::string::npos);
    CHECK(ssaText.find("CmpLtF32") != std::string::npos);
  }
}

TEST_CASE("mem2reg + erase-proved-checks + cfg-simplify collapses to PushI32 5; ReturnI32") {
  primec::IrModule module = moduleOf(assemble({"PushI32 5",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "PushI32 0",
                                               "CmpLtI32",
                                               "JumpIfZero 7",
                                               "Trap 1",
                                               "LoadLocal 0",
                                               "ReturnI32"}),
                                     0);
  const primec::IrModule expected = moduleOf(assemble({"PushI32 5", "ReturnI32"}), 0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"mem2reg", "erase-proved-checks", "cfg-simplify"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::optional<primec::SsaModule> ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::optimizeIrModule(
                      module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                  error);
  REQUIRE(ssa.has_value());
  const std::string ssaText = primec::formatSsaModule(*ssa);
  CAPTURE(ssaText);
  CHECK(ssaText.find("StoreLocal") == std::string::npos);
  CHECK(ssaText.find("LoadLocal") == std::string::npos);
  CHECK(ssaText.find("Trap") == std::string::npos);
  REQUIRE(module.functions.size() == 1);
  CHECK(module.functions[0].instructions.size() == 2);
  CHECK_MESSAGE(listing(module) == listing(expected),
                "\nactual:\n",
                listing(module),
                "expected:\n",
                listing(expected));
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 5);
}

TEST_CASE("inline splices multi-block callee with branch, trap, and early return") {
  primec::IrModule module;
  module.entryIndex = 0;

  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions = assemble({"PushI32 7", "Call 1", "ReturnI32"});

  primec::IrFunction helperFn;
  helperFn.name = "/checked_double";
  helperFn.parameterCount = 1;
  helperFn.instructions = assemble({
      "StoreLocal 0",
      "LoadLocal 0",
      "PushI32 0",
      "CmpLtI32",
      "JumpIfZero 6",
      "Trap 1",
      "LoadLocal 0",
      "PushI32 10",
      "CmpGtI32",
      "JumpIfZero 12",
      "PushI32 99",
      "ReturnI32",
      "LoadLocal 0",
      "PushI32 2",
      "MulI32",
      "ReturnI32",
  });
  module.functions = {mainFn, helperFn};

  primec::OptimizationOptions options;
  options.enabledPasses = {"inline"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  const std::string text = listing(module);
  CHECK(text.find("Call 1") == std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 14);
}

TEST_CASE("inline remaps callee locals to avoid colliding with caller locals") {
  primec::IrModule module;
  module.entryIndex = 0;

  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions = assemble({
      "PushI32 100",
      "StoreLocal 0",
      "PushI32 5",
      "Call 1",
      "LoadLocal 0",
      "AddI32",
      "ReturnI32",
  });

  primec::IrFunction helperFn;
  helperFn.name = "/scratch";
  helperFn.parameterCount = 1;
  helperFn.instructions = assemble({
      "StoreLocal 0",
      "LoadLocal 0",
      "PushI32 3",
      "AddI32",
      "StoreLocal 1",
      "LoadLocal 1",
      "ReturnI32",
  });
  module.functions = {mainFn, helperFn};

  primec::OptimizationOptions options;
  options.enabledPasses = {"inline"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  CHECK(listing(module).find("Call 1") == std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 108);
}

TEST_CASE("inline skips directly recursive callee") {
  primec::IrModule module;
  module.entryIndex = 0;

  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions = assemble({"PushI32 3", "Call 1", "ReturnI32"});

  primec::IrFunction recFn;
  recFn.name = "/countdown";
  recFn.parameterCount = 1;
  recFn.instructions = assemble({
      "StoreLocal 0",
      "LoadLocal 0",
      "JumpIfZero 8",
      "LoadLocal 0",
      "PushI32 1",
      "SubI32",
      "Call 1",
      "ReturnI32",
      "PushI32 42",
      "ReturnI32",
  });
  module.functions = {mainFn, recFn};

  primec::OptimizationOptions options;
  options.enabledPasses = {"inline"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  CHECK(module.functions[1].instructions.size() == recFn.instructions.size());
  bool mainStillCallsRec = false;
  for (const primec::IrInstruction &inst : module.functions[0].instructions) {
    if (inst.op == primec::IrOpcode::Call && inst.imm == 1) {
      mainStillCallsRec = true;
    }
  }
  CHECK(mainStillCallsRec);
  bool stillCallsSelf = false;
  for (const primec::IrInstruction &inst : module.functions[1].instructions) {
    if (inst.op == primec::IrOpcode::Call && inst.imm == 1) {
      stillCallsSelf = true;
    }
  }
  CHECK(stillCallsSelf);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 42);
}

TEST_CASE("inline skips callee whose effect mask exceeds caller") {
  primec::IrModule module;
  module.entryIndex = 0;

  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.metadata.effectMask = 0u;
  mainFn.metadata.capabilityMask = 0u;
  mainFn.instructions = assemble({"PushI32 9", "Call 1", "ReturnI32"});

  primec::IrFunction effectFn;
  effectFn.name = "/effectful";
  effectFn.parameterCount = 1;
  effectFn.metadata.effectMask = 1u;
  effectFn.metadata.capabilityMask = 1u;
  effectFn.instructions = assemble({"StoreLocal 0", "LoadLocal 0", "ReturnI32"});
  module.functions = {mainFn, effectFn};

  primec::OptimizationOptions options;
  options.enabledPasses = {"inline"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  CHECK(listing(module).find("Call 1") != std::string::npos);
}

TEST_CASE("dce-funcs removes unreferenced helpers and remaps call and entry indices") {
  primec::IrModule module;
  module.entryIndex = 1;

  primec::IrFunction deadFn;
  deadFn.name = "/dead";
  deadFn.instructions = assemble({"PushI32 1", "ReturnI32"});

  primec::IrFunction mainFn;
  mainFn.name = "/main";
  mainFn.instructions = assemble({"PushI32 20", "Call 2", "ReturnI32"});

  primec::IrFunction liveFn;
  liveFn.name = "/live";
  liveFn.parameterCount = 1;
  liveFn.instructions =
      assemble({"StoreLocal 0", "LoadLocal 0", "PushI32 22", "AddI32", "ReturnI32"});

  primec::IrFunction anotherDeadFn;
  anotherDeadFn.name = "/dead2";
  anotherDeadFn.instructions = assemble({"PushI32 2", "ReturnI32"});

  module.functions = {deadFn, mainFn, liveFn, anotherDeadFn};

  primec::OptimizationOptions options;
  options.enabledPasses = {"dce-funcs"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  REQUIRE(module.functions.size() == 2);
  CHECK(module.entryIndex == 0);
  CHECK(module.functions[0].name == "/main");
  CHECK(module.functions[1].name == "/live");
  CHECK(listing(module).find("Call 1") != std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 42);
}

namespace {

optimizer_test::Outcome
runWithSlots(const primec::IrModule &calleeModule,
             const std::vector<std::pair<primec::IrOpcode, uint64_t>> &args) {
  primec::IrModule wrapper = calleeModule;
  primec::IrFunction &fn = wrapper.functions[0];
  fn.parameterCount = 0;
  const uint64_t shift = static_cast<uint64_t>(args.size());
  std::vector<primec::IrInstruction> preamble;
  for (size_t i = 0; i < args.size(); ++i) {
    preamble.push_back({args[i].first, args[i].second});
  }
  for (primec::IrInstruction &inst : fn.instructions) {
    if (inst.op == primec::IrOpcode::Jump || inst.op == primec::IrOpcode::JumpIfZero) {
      inst.imm += shift;
    }
  }
  fn.instructions.insert(fn.instructions.begin(), preamble.begin(), preamble.end());
  return optimizer_test::run(wrapper);
}

} // namespace

TEST_CASE("cvp folds dominated redundant guards and implied integer comparisons") {
  // Dominated redundant guard: `if (x) { if (x) return 1 else return 2 } else return 3`.
  {
    primec::IrModule module = moduleOf(assemble({"StoreLocal 0",
                                                 "LoadLocal 0",
                                                 "JumpIfZero 9",
                                                 "LoadLocal 0",
                                                 "JumpIfZero 7",
                                                 "PushI32 1",
                                                 "ReturnI32",
                                                 "PushI32 2",
                                                 "ReturnI32",
                                                 "PushI32 3",
                                                 "ReturnI32"}),
                                       1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem2reg", "cvp", "cfg-simplify", "peephole"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
        error);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(text.find("PushI32 2") == std::string::npos);
    const auto r0 = runWithSlots(module, {{primec::IrOpcode::PushI32, 0}});
    const auto r7 = runWithSlots(module, {{primec::IrOpcode::PushI32, 7}});
    REQUIRE(r0.ok);
    REQUIRE(r7.ok);
    CHECK(r0.result == 3);
    CHECK(r7.result == 1);
  }

  // `x >= 0` implies `x < 0` is 0 on the dominated true branch.
  {
    primec::IrModule module = moduleOf(assemble({"StoreLocal 0",
                                                 "LoadLocal 0",
                                                 "PushI32 0",
                                                 "CmpGeI32",
                                                 "JumpIfZero 13",
                                                 "LoadLocal 0",
                                                 "PushI32 0",
                                                 "CmpLtI32",
                                                 "JumpIfZero 11",
                                                 "PushI32 99",
                                                 "ReturnI32",
                                                 "PushI32 1",
                                                 "ReturnI32",
                                                 "PushI32 2",
                                                 "ReturnI32"}),
                                       1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem2reg", "cvp", "cfg-simplify", "peephole"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
        error);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(text.find("CmpLtI32") == std::string::npos);
    CHECK(text.find("PushI32 99") == std::string::npos);
    const auto r5 = runWithSlots(module, {{primec::IrOpcode::PushI32, 5}});
    const auto r0 = runWithSlots(module, {{primec::IrOpcode::PushI32, 0}});
    const auto rn = runWithSlots(module, {{primec::IrOpcode::PushI32, static_cast<uint64_t>(-3)}});
    REQUIRE(r5.ok);
    REQUIRE(r0.ok);
    REQUIRE(rn.ok);
    CHECK(r5.result == 1);
    CHECK(r0.result == 1);
    CHECK(rn.result == 2);
  }

  // `x == 5` propagates to downstream `x != 0` and `x == 5` checks.
  {
    primec::IrModule module = moduleOf(
        assemble({"StoreLocal 0", "LoadLocal 0", "PushI32 5",     "CmpEqI32",      "JumpIfZero 19",
                  "LoadLocal 0",  "PushI32 0",   "CmpNeI32",      "JumpIfZero 17", "LoadLocal 0",
                  "PushI32 5",    "CmpEqI32",    "JumpIfZero 15", "PushI32 42",    "ReturnI32",
                  "PushI32 77",   "ReturnI32",   "PushI32 88",    "ReturnI32",     "PushI32 0",
                  "ReturnI32"}),
        1);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem2reg", "cvp", "cfg-simplify", "peephole"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
        error);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(text.find("CmpNeI32") == std::string::npos);
    CHECK(text.find("PushI32 77") == std::string::npos);
    CHECK(text.find("PushI32 88") == std::string::npos);
    const auto r5 = runWithSlots(module, {{primec::IrOpcode::PushI32, 5}});
    const auto r4 = runWithSlots(module, {{primec::IrOpcode::PushI32, 4}});
    REQUIRE(r5.ok);
    REQUIRE(r4.ok);
    CHECK(r5.result == 42);
    CHECK(r4.result == 0);
  }
}

TEST_CASE("cvp does not invert float comparisons (NaN safety)") {
  // On the false branch of `a < b`, `a >= b` must NOT be folded to true because of NaN.
  primec::IrModule module = moduleOf(assemble({"StoreLocal 1",
                                               "StoreLocal 0",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "CmpLtF32",
                                               "JumpIfZero 8",
                                               "PushI32 1",
                                               "ReturnI32",
                                               "LoadLocal 0",
                                               "LoadLocal 1",
                                               "CmpGeF32",
                                               "JumpIfZero 14",
                                               "PushI32 2",
                                               "ReturnI32",
                                               "PushI32 3",
                                               "ReturnI32"}),
                                     2);
  primec::OptimizationOptions options;
  options.enabledPasses = {"mem2reg", "cvp"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  const std::string text = listing(module);
  CAPTURE(text);
  CHECK(text.find("CmpGeF32") != std::string::npos);
  CHECK(text.find("PushI32 3") != std::string::npos);
  constexpr uint64_t kQuietNanF32 = 0x7fc00000u;
  constexpr uint64_t kOneF32 = 0x3f800000u;
  constexpr uint64_t kTwoF32 = 0x40000000u;
  const auto r12 = runWithSlots(
      module, {{primec::IrOpcode::PushF32, kOneF32}, {primec::IrOpcode::PushF32, kTwoF32}});
  const auto r21 = runWithSlots(
      module, {{primec::IrOpcode::PushF32, kTwoF32}, {primec::IrOpcode::PushF32, kOneF32}});
  const auto rnan = runWithSlots(
      module, {{primec::IrOpcode::PushF32, kQuietNanF32}, {primec::IrOpcode::PushF32, kOneF32}});
  REQUIRE(r12.ok);
  REQUIRE(r21.ok);
  REQUIRE(rnan.ok);
  CHECK(r12.result == 1);
  CHECK(r21.result == 2);
  CHECK(rnan.result == 3);
}

TEST_CASE("cvp threads jumps over a block parameter with a correlated condition") {
  //   entry(x: i32):
  //     cmp = CmpGeI32(x, 0)
  //     cond_br cmp, join(x), neg()
  //   neg():
  //     br join(x)
  //   join(p: i32):
  //     t = CmpLtI32(p, 0)
  //     cond_br t, bad(), good()
  //   bad(): return 99
  //   good(): return 1
  // CVP should thread `entry`'s true edge directly to `good()` because `x >= 0` implies `x < 0`
  // is false.
  primec::SsaModule module;
  module.functions.emplace_back();
  primec::SsaFunction &fn = module.functions.back();
  fn.name = "/test_thread";
  fn.returnType = primec::SsaType::I32;
  fn.parameterTypes = {primec::SsaType::I32};
  module.entryIndex = 0;

  const auto makeOp = [](primec::IrOpcode op,
                         uint64_t imm,
                         std::vector<primec::SsaValueId> ops,
                         primec::SsaValueId result) {
    primec::SsaInstruction inst;
    inst.kind = primec::SsaInstructionKind::Op;
    inst.op = op;
    inst.imm = imm;
    inst.operands = std::move(ops);
    inst.result = result;
    return inst;
  };
  const auto makeBr = [](primec::SsaBlockId block, std::vector<primec::SsaValueId> args = {}) {
    primec::SsaTerminator term;
    term.kind = primec::SsaTerminatorKind::Br;
    term.onTrue = {block, std::move(args)};
    return term;
  };
  const auto makeCondBr =
      [](primec::SsaValueId cond, primec::SsaBranchTarget onTrue, primec::SsaBranchTarget onFalse) {
        primec::SsaTerminator term;
        term.kind = primec::SsaTerminatorKind::CondBr;
        term.value = cond;
        term.onTrue = std::move(onTrue);
        term.onFalse = std::move(onFalse);
        return term;
      };
  const auto makeRet = [](primec::SsaValueId value) {
    primec::SsaTerminator term;
    term.kind = primec::SsaTerminatorKind::Ret;
    term.value = value;
    return term;
  };

  fn.blocks.resize(5);
  // Block 0: entry(x)
  const primec::SsaValueId x = fn.addValue(primec::SsaType::I32, true, 0, 0);
  fn.blocks[0].params.push_back(x);
  const primec::SsaValueId zero = fn.addValue(primec::SsaType::I32, false, 0, 0);
  const primec::SsaValueId cmp = fn.addValue(primec::SsaType::Bool, false, 0, 1);
  fn.blocks[0].instructions.push_back(makeOp(primec::IrOpcode::PushI32, 0, {}, zero));
  fn.blocks[0].instructions.push_back(makeOp(primec::IrOpcode::CmpGeI32, 0, {x, zero}, cmp));
  fn.blocks[0].terminator = makeCondBr(cmp, {2, {x}}, {1, {}});

  // Block 1: neg -> join(x)
  fn.blocks[1].terminator = makeBr(2, {x});

  // Block 2: join(p): t = CmpLtI32(p, zero); cond_br t, bad, good
  const primec::SsaValueId p = fn.addValue(primec::SsaType::I32, true, 2, 0);
  fn.blocks[2].params.push_back(p);
  const primec::SsaValueId t = fn.addValue(primec::SsaType::Bool, false, 2, 0);
  fn.blocks[2].instructions.push_back(makeOp(primec::IrOpcode::CmpLtI32, 0, {p, zero}, t));
  fn.blocks[2].terminator = makeCondBr(t, {3, {}}, {4, {}});

  // Block 3: bad -> return 99
  const primec::SsaValueId v99 = fn.addValue(primec::SsaType::I32, false, 3, 0);
  fn.blocks[3].instructions.push_back(makeOp(primec::IrOpcode::PushI32, 99, {}, v99));
  fn.blocks[3].terminator = makeRet(v99);

  // Block 4: good -> return 1
  const primec::SsaValueId v1 = fn.addValue(primec::SsaType::I32, false, 4, 0);
  fn.blocks[4].instructions.push_back(makeOp(primec::IrOpcode::PushI32, 1, {}, v1));
  fn.blocks[4].terminator = makeRet(v1);

  std::string error;
  REQUIRE_MESSAGE(primec::verifySsaModule(module, error), error);

  primec::OptimizationOptions options;
  options.enabledPasses = {"cvp"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  REQUIRE_MESSAGE(
      primec::optimizeSsaModule(module, options, primec::IrValidationTarget::Vm, report, error),
      error);
  REQUIRE_MESSAGE(primec::verifySsaModule(module, error), error);

  // Entry's true branch must now target `good` (return 1) directly, bypassing block 2 (`join`).
  const primec::SsaBlockId trueTarget = fn.blocks[0].terminator.onTrue.block;
  REQUIRE(trueTarget < fn.blocks.size());
  CHECK(fn.blocks[trueTarget].terminator.kind == primec::SsaTerminatorKind::Ret);
  REQUIRE(fn.blocks[trueTarget].instructions.size() == 1);
  CHECK(fn.blocks[trueTarget].instructions[0].imm == 1);
}

TEST_CASE("local-sroa partially rewrites safe local accesses when another address is compared") {
  primec::IrModule module = moduleOf(assemble({"PushI32 42",
                                               "StoreLocal 0",
                                               "PushI32 7",
                                               "StoreLocal 1",
                                               "AddressOfLocal 0",
                                               "LoadIndirect",
                                               "AddressOfLocal 1",
                                               "PushI64 0",
                                               "CmpGeU64",
                                               "AddI32",
                                               "ReturnI32"}),
                                     0);
  primec::OptimizationOptions options;
  options.enabledPasses = {"local-sroa"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::optional<primec::SsaModule> ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::optimizeIrModule(
                      module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                  error);
  REQUIRE(ssa.has_value());
  const std::string ssaText = primec::formatSsaModule(*ssa);
  CAPTURE(ssaText);
  // Safe LoadIndirect of slot 0 is rewritten to LoadLocal #0; compared AddressOfLocal #1 stays.
  CHECK(ssaText.find("LoadIndirect") == std::string::npos);
  CHECK(ssaText.find("AddressOfLocal #0") == std::string::npos);
  CHECK(ssaText.find("AddressOfLocal #1") != std::string::npos);
  CHECK(ssaText.find("CmpGeU64") != std::string::npos);
  const optimizer_test::Outcome outcome = optimizer_test::run(module);
  REQUIRE(outcome.ok);
  CHECK(outcome.result == 43);
}

TEST_CASE("local-sroa partial mode blocks escaping or mixed-store aliasing") {
  // Case 1: address stored as data through StoreIndirect escapes -> whole function stays untouched.
  {
    primec::IrModule module = moduleOf(assemble({"AddressOfLocal 0",
                                                 "LoadIndirect",
                                                 "Pop",
                                                 "LoadLocal 1",
                                                 "AddressOfLocal 0",
                                                 "StoreIndirect",
                                                 "Pop",
                                                 "PushI32 0",
                                                 "ReturnI32"}),
                                       2);
    primec::OptimizationOptions options;
    options.enabledPasses = {"local-sroa"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
        error);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(text.find("LoadIndirect") != std::string::npos);
  }

  // Case 2: dynamic-offset StoreIndirect through a local address -> whole function stays untouched.
  {
    primec::IrModule module = moduleOf(assemble({"PushI32 10",
                                                 "StoreLocal 0",
                                                 "AddressOfLocal 0",
                                                 "LoadIndirect",
                                                 "Pop",
                                                 "AddressOfLocal 0",
                                                 "LoadLocal 1",
                                                 "AddI64",
                                                 "PushI32 5",
                                                 "StoreIndirect",
                                                 "Pop",
                                                 "LoadLocal 0",
                                                 "ReturnI32"}),
                                       2);
    primec::OptimizationOptions options;
    options.enabledPasses = {"local-sroa"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error),
        error);
    const std::string text = listing(module);
    CAPTURE(text);
    CHECK(text.find("LoadIndirect") != std::string::npos);
    CHECK(text.find("StoreIndirect") != std::string::npos);
  }
}

TEST_CASE("mem-forward forwards store-to-load and load-to-load within a block") {
  // Store-to-load forwarding on the exact same SSA address value (via Dup).
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "Dup",
                                                 "LoadLocal 1",
                                                 "StoreIndirect",
                                                 "Pop",
                                                 "LoadIndirect",
                                                 "ReturnI32"}),
                                       2);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem-forward"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    CHECK(ssaText.find("StoreIndirect") != std::string::npos);
    CHECK(ssaText.find("LoadIndirect") == std::string::npos);
  }

  // Load-to-load forwarding on the exact same SSA address value (via Dup).
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "Dup",
                                                 "LoadIndirect",
                                                 "StoreLocal 1",
                                                 "LoadIndirect",
                                                 "LoadLocal 1",
                                                 "AddI32",
                                                 "ReturnI32"}),
                                       2);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem-forward"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    const size_t first = ssaText.find("LoadIndirect");
    REQUIRE(first != std::string::npos);
    CHECK(ssaText.find("LoadIndirect", first + 1) == std::string::npos);
  }
}

TEST_CASE("mem-forward invalidates on StoreIndirect, Call, and pinned StoreLocal") {
  // Intervening StoreIndirect invalidates earlier known loads.
  {
    primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                                 "LoadIndirect",
                                                 "StoreLocal 2",
                                                 "LoadLocal 1",
                                                 "PushI32 99",
                                                 "StoreIndirect",
                                                 "Pop",
                                                 "LoadLocal 0",
                                                 "LoadIndirect",
                                                 "LoadLocal 2",
                                                 "AddI32",
                                                 "ReturnI32"}),
                                       3);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem-forward"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    const size_t first = ssaText.find("LoadIndirect");
    REQUIRE(first != std::string::npos);
    CHECK(ssaText.find("LoadIndirect", first + 1) != std::string::npos);
  }

  // Intervening Call invalidates earlier known loads.
  {
    primec::IrModule module;
    primec::IrFunction callee;
    callee.name = "/clobber";
    callee.instructions = assemble({"ReturnVoid"});
    primec::IrFunction mainFn;
    mainFn.name = "/main";
    mainFn.instructions = assemble({"LoadLocal 0",
                                    "Dup",
                                    "LoadIndirect",
                                    "StoreLocal 1",
                                    "CallVoid 0",
                                    "LoadIndirect",
                                    "LoadLocal 1",
                                    "AddI32",
                                    "ReturnI32"});
    module.functions = {callee, mainFn};
    module.entryIndex = 1;
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem-forward"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    const size_t first = ssaText.find("LoadIndirect");
    REQUIRE(first != std::string::npos);
    CHECK(ssaText.find("LoadIndirect", first + 1) != std::string::npos);
  }

  // Intervening StoreLocal invalidates when the function has pinned local slots.
  {
    primec::IrModule module = moduleOf(assemble({"AddressOfLocal 0",
                                                 "StoreLocal 1",
                                                 "LoadLocal 1",
                                                 "LoadIndirect",
                                                 "StoreLocal 2",
                                                 "PushI32 123",
                                                 "StoreLocal 0",
                                                 "LoadLocal 1",
                                                 "LoadIndirect",
                                                 "LoadLocal 2",
                                                 "AddI32",
                                                 "ReturnI32"}),
                                       3);
    primec::OptimizationOptions options;
    options.enabledPasses = {"mem-forward"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::optional<primec::SsaModule> ssa;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeIrModule(
                        module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                    error);
    REQUIRE(ssa.has_value());
    const std::string ssaText = primec::formatSsaModule(*ssa);
    CAPTURE(ssaText);
    const size_t first = ssaText.find("LoadIndirect");
    REQUIRE(first != std::string::npos);
    CHECK(ssaText.find("LoadIndirect", first + 1) != std::string::npos);
  }
}

TEST_CASE("mem-forward skips forwarding on SsaType mismatch") {
  primec::IrModule module = moduleOf(assemble({"LoadLocal 0",
                                               "PushF32 1.0",
                                               "StoreIndirect",
                                               "Pop",
                                               "LoadLocal 0",
                                               "LoadIndirect",
                                               "PushI32 1",
                                               "AddI32",
                                               "ReturnI32"}),
                                     1);
  primec::OptimizationOptions options;
  options.enabledPasses = {"mem-forward"};
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::optional<primec::SsaModule> ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::optimizeIrModule(
                      module, options, primec::IrValidationTarget::Vm, report, error, &ssa),
                  error);
  REQUIRE(ssa.has_value());
  const std::string ssaText = primec::formatSsaModule(*ssa);
  CAPTURE(ssaText);
  CHECK(ssaText.find("LoadIndirect") != std::string::npos);
}

namespace {

primec::IrModule buildParallelDeterminismModule(size_t functionCount) {
  primec::IrModule module;
  module.entryIndex = 0;
  for (size_t i = 0; i < functionCount; ++i) {
    primec::IrFunction fn;
    fn.name = "/fn" + std::to_string(i);
    std::vector<primec::IrInstruction> instructions;
    auto push = [&](primec::IrOpcode op, uint64_t imm = 0) {
      primec::IrInstruction inst;
      inst.op = op;
      inst.imm = imm;
      instructions.push_back(inst);
    };
    // Build > 30 instructions per function so total SSA instructions easily exceeds 256.
    push(primec::IrOpcode::PushI32, static_cast<uint64_t>(i + 1));
    push(primec::IrOpcode::StoreLocal, 0);
    for (int step = 0; step < 12; ++step) {
      push(primec::IrOpcode::LoadLocal, 0);
      push(primec::IrOpcode::PushI32, static_cast<uint64_t>(step + 2));
      push(primec::IrOpcode::AddI32);
      push(primec::IrOpcode::PushI32, 0);
      push(primec::IrOpcode::AddI32);
      push(primec::IrOpcode::StoreLocal, 0);
    }
    push(primec::IrOpcode::PushI32, 99);
    push(primec::IrOpcode::StoreLocal, 1);
    push(primec::IrOpcode::LoadLocal, 0);
    push(primec::IrOpcode::ReturnI32);
    fn.instructions = std::move(instructions);
    module.functions.push_back(std::move(fn));
  }
  return module;
}

const primec::IrOptimizationPass &findBuiltInPass(const char *name) {
  for (const primec::IrOptimizationPass &pass : primec::irOptimizationPasses()) {
    if (pass.info.name == name) {
      return pass;
    }
  }
  REQUIRE_MESSAGE(false, "missing built-in pass: ", name);
  return primec::irOptimizationPasses().front();
}

} // namespace

TEST_CASE("SSA per-function passes produce byte-identical serial vs parallel output") {
  const primec::IrModule base = buildParallelDeterminismModule(12);
  const std::vector<const char *> passNames = {"const-fold", "peephole", "copy-prop", "dead-store"};
  const primec::IrPassContext context{primec::IrValidationTarget::Vm};

  primec::IrModule serialModule = base;
  primec::IrSsaSession serialSession;
  serialSession.setMaxWorkers(1);
  serialSession.setCache(nullptr);

  primec::IrModule parallelModule = base;
  primec::IrSsaSession parallelSession;
  parallelSession.setMaxWorkers(4);
  parallelSession.setCache(nullptr);

  bool sawParallel = false;
  for (const char *passName : passNames) {
    const primec::IrOptimizationPass &pass = findBuiltInPass(passName);
    bool serialChanged = false;
    bool parallelChanged = false;
    std::string serialError;
    std::string parallelError;
    REQUIRE_MESSAGE(
        serialSession.run(serialModule, pass, context, true, serialChanged, serialError) ==
            primec::IrSsaSession::Outcome::Ran,
        serialError);
    REQUIRE_MESSAGE(
        parallelSession.run(parallelModule, pass, context, true, parallelChanged, parallelError) ==
            primec::IrSsaSession::Outcome::Ran,
        parallelError);
    CHECK(serialChanged == parallelChanged);
    CHECK_FALSE(serialSession.lastPassRanInParallel());
    if (parallelSession.lastPassRanInParallel()) {
      sawParallel = true;
    }
  }
  CHECK(sawParallel);
  CHECK(listing(serialModule) == listing(parallelModule));
}

TEST_CASE("SSA parallel execution reports lowest-index error deterministically") {
  primec::IrModule base = buildParallelDeterminismModule(12);
  primec::SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(base, ssa, error, nullptr, {true}), error);

  primec::IrOptimizationPass failingPass;
  failingPass.info = {"fake-fail", "fails on functions 3 and 7", 0, primec::IrTargetsAll};
  failingPass.runSsa = [](primec::SsaFunction &function,
                          const primec::SsaModule &,
                          const primec::IrPassContext &,
                          bool &changed,
                          std::string &passError) {
    changed = false;
    if (function.name == "/fn3" || function.name == "/fn7" || function.name == "/fn10") {
      passError = "boom at " + function.name;
      return false;
    }
    return true;
  };
  failingPass.ssaCacheable = false;

  primec::IrSsaSession session(ssa);
  session.setMaxWorkers(4);
  session.setCache(nullptr);
  bool changed = false;
  const auto outcome = session.run(
      failingPass, primec::IrPassContext{primec::IrValidationTarget::Vm}, false, changed, error);
  CHECK(outcome == primec::IrSsaSession::Outcome::Failed);
  CHECK(error == "boom at /fn3");
}

TEST_CASE("SSA function optimization cache hits deterministically and enforces LRU bound") {
  const primec::IrOptimizationPass &tailSelfLoop = findBuiltInPass("tail-self-loop");
  CHECK_FALSE(tailSelfLoop.ssaCacheable);
  CHECK(findBuiltInPass("const-fold").ssaCacheable);
  CHECK(findBuiltInPass("peephole").ssaCacheable);

  const primec::IrModule base = buildParallelDeterminismModule(12);
  const primec::IrPassContext context{primec::IrValidationTarget::Vm};
  const primec::IrOptimizationPass &constFold = findBuiltInPass("const-fold");
  const primec::IrOptimizationPass &peephole = findBuiltInPass("peephole");

  primec::SsaFunctionOptCache cache(64);
  primec::IrModule coldModule = base;
  {
    primec::IrSsaSession session;
    session.setMaxWorkers(4);
    session.setCache(&cache);
    bool changed = false;
    std::string error;
    REQUIRE_MESSAGE(session.run(coldModule, constFold, context, true, changed, error) ==
                        primec::IrSsaSession::Outcome::Ran,
                    error);
    REQUIRE_MESSAGE(session.run(coldModule, peephole, context, true, changed, error) ==
                        primec::IrSsaSession::Outcome::Ran,
                    error);
  }
  const auto coldStats = cache.stats();
  CHECK(coldStats.misses > 0);
  CHECK(coldStats.stores > 0);

  primec::IrModule warmModule = base;
  {
    primec::IrSsaSession session;
    session.setMaxWorkers(4);
    session.setCache(&cache);
    bool changed = false;
    std::string error;
    REQUIRE_MESSAGE(session.run(warmModule, constFold, context, true, changed, error) ==
                        primec::IrSsaSession::Outcome::Ran,
                    error);
    REQUIRE_MESSAGE(session.run(warmModule, peephole, context, true, changed, error) ==
                        primec::IrSsaSession::Outcome::Ran,
                    error);
  }
  const auto warmStats = cache.stats();
  CHECK(warmStats.hits >= 24);
  CHECK(listing(coldModule) == listing(warmModule));

  // Verify bounded LRU eviction.
  primec::SsaFunctionOptCache tinyCache(2);
  primec::SsaFunction dummy;
  dummy.name = "/dummy";
  for (int i = 0; i < 5; ++i) {
    const auto key = primec::makeSsaFunctionOptCacheKey(
        "src-test", primec::IrValidationTarget::Vm, "peephole", "hash-" + std::to_string(i));
    tinyCache.store(key, false, dummy);
  }
  CHECK(tinyCache.size() == 2);
  CHECK(tinyCache.stats().evictions == 3);
}

TEST_CASE("SSA concurrent sessions sharing cache produce byte-identical output") {
  const primec::IrModule base = buildParallelDeterminismModule(10);
  const primec::IrPassContext context{primec::IrValidationTarget::Vm};
  const std::vector<const char *> passNames = {"const-fold", "peephole", "dead-store"};
  primec::SsaFunctionOptCache sharedCache(256);

  constexpr size_t ThreadCount = 4;
  std::vector<std::string> listings(ThreadCount);
  std::vector<std::string> errors(ThreadCount);
  std::vector<std::thread> threads;
  threads.reserve(ThreadCount);
  for (size_t t = 0; t < ThreadCount; ++t) {
    threads.emplace_back([&, t]() {
      primec::IrModule module = base;
      primec::IrSsaSession session;
      session.setMaxWorkers(4);
      session.setCache(&sharedCache);
      for (const char *passName : passNames) {
        bool changed = false;
        if (session.run(module, findBuiltInPass(passName), context, true, changed, errors[t]) !=
            primec::IrSsaSession::Outcome::Ran) {
          return;
        }
      }
      listings[t] = listing(module);
    });
  }
  for (std::thread &thread : threads) {
    thread.join();
  }
  for (size_t t = 0; t < ThreadCount; ++t) {
    REQUIRE_MESSAGE(errors[t].empty(), errors[t]);
    CHECK(listings[t] == listings[0]);
  }
  CHECK(sharedCache.stats().hits > 0);
}

TEST_CASE("sext-elim removes proved in-range SextI32 and keeps unknown or out-of-range") {
  const auto runSextElim = [](primec::IrModule &module) {
    primec::OptimizationOptions options;
    options.enabledPasses = {"sext-elim"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
        error);
    return listing(module);
  };

  SUBCASE("in-range constant sum eliminates SextI32") {
    primec::IrModule module =
        moduleOf(assemble({"PushI32 10", "PushI32 20", "AddI32", "SextI32", "ReturnI32"}), 0);
    const std::string text = runSextElim(module);
    CHECK(text.find("SextI32") == std::string::npos);
    const optimizer_test::Outcome outcome = optimizer_test::run(module);
    REQUIRE(outcome.ok);
    CHECK(outcome.result == 30);
  }

  SUBCASE("exact INT32_MIN and INT32_MAX boundaries eliminate SextI32") {
    primec::IrModule minMod =
        moduleOf(assemble({"PushI64 -2147483648", "SextI32", "ReturnI32"}), 0);
    CHECK(runSextElim(minMod).find("SextI32") == std::string::npos);

    primec::IrModule maxMod = moduleOf(assemble({"PushI64 2147483647", "SextI32", "ReturnI32"}), 0);
    CHECK(runSextElim(maxMod).find("SextI32") == std::string::npos);
  }

  SUBCASE("out-of-range and unknown operands keep SextI32") {
    primec::IrModule overflowMod =
        moduleOf(assemble({"PushI64 2147483648", "SextI32", "ReturnI32"}), 0);
    CHECK(runSextElim(overflowMod).find("SextI32") != std::string::npos);

    primec::IrModule unknownMod =
        moduleOf(assemble({"LoadLocal 0", "PushI64 1", "AddI64", "SextI32", "ReturnI32"}), 1);
    CHECK(runSextElim(unknownMod).find("SextI32") != std::string::npos);
  }
}

TEST_CASE("iv-elim removes lockstep countdown IV and folds dense equality chains") {
  SUBCASE("lockstep countdown loop rewrites exit to index bound and unlocks sext-elim") {
    primec::IrModule module = moduleOf(assemble({
                                           "PushI32 0",
                                           "StoreLocal 0", // idx = 0
                                           "PushI32 10",
                                           "StoreLocal 1", // rem = 10
                                           "PushI32 0",
                                           "StoreLocal 2", // acc = 0
                                           // 6: header
                                           "LoadLocal 2",
                                           "LoadLocal 0",
                                           "AddI32",
                                           "StoreLocal 2",
                                           "LoadLocal 0",
                                           "PushI32 1",
                                           "AddI32",
                                           "SextI32",
                                           "StoreLocal 0",
                                           "LoadLocal 1",
                                           "PushI32 1",
                                           "SubI32",
                                           "StoreLocal 1",
                                           "LoadLocal 1",
                                           "PushI32 0",
                                           "CmpLeI32",
                                           "JumpIfZero 6",
                                           "LoadLocal 2",
                                           "ReturnI32",
                                       }),
                                       0);
    primec::OptimizationOptions options;
    options.enabledPasses = {"iv-elim", "sext-elim", "dead-store", "peephole"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
        error);
    const std::string text = listing(module);
    CHECK(text.find("CmpGeI32") != std::string::npos);
    CHECK(text.find("SubI32") == std::string::npos);
    const optimizer_test::Outcome outcome = optimizer_test::run(module);
    REQUIRE(outcome.ok);
    CHECK(outcome.result == 45);
  }

  SUBCASE("pinned countdown IV is preserved untouched") {
    primec::IrModule module = moduleOf(assemble({
                                           "PushI32 0",
                                           "StoreLocal 0",
                                           "PushI32 5",
                                           "StoreLocal 1",
                                           "AddressOfLocal 1",
                                           "LoadIndirect",
                                           "Pop",
                                           // 7: header
                                           "LoadLocal 0",
                                           "PushI32 1",
                                           "AddI32",
                                           "StoreLocal 0",
                                           "LoadLocal 1",
                                           "PushI32 1",
                                           "SubI32",
                                           "StoreLocal 1",
                                           "LoadLocal 1",
                                           "PushI32 0",
                                           "CmpLeI32",
                                           "JumpIfZero 7",
                                           "LoadLocal 0",
                                           "ReturnI32",
                                       }),
                                       0);
    primec::OptimizationOptions options;
    options.enabledPasses = {"iv-elim"};
    options.verifyEachPass = true;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
        error);
    CHECK_FALSE(report.runs[0].changed);
    const optimizer_test::Outcome outcome = optimizer_test::run(module);
    REQUIRE(outcome.ok);
    CHECK(outcome.result == 5);
  }

  SUBCASE("dense byte-equality increment chain folds to bitmask with exact equivalence") {
    const auto makeSwitchMod = [](int32_t input) {
      primec::IrModule mod = moduleOf(assemble({
                                          "PushI32 0",
                                          "StoreLocal 0",
                                          "PushI64 0",
                                          "StoreLocal 1",
                                          "LoadLocal 0",
                                          "PushI32 34",
                                          "CmpEqI32",
                                          "JumpIfZero 12",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 12
                                          "LoadLocal 0",
                                          "PushI32 44",
                                          "CmpEqI32",
                                          "JumpIfZero 20",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 20
                                          "LoadLocal 0",
                                          "PushI32 58",
                                          "CmpEqI32",
                                          "JumpIfZero 28",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 28
                                          "LoadLocal 0",
                                          "PushI32 91",
                                          "CmpEqI32",
                                          "JumpIfZero 36",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 36
                                          "LoadLocal 0",
                                          "PushI32 93",
                                          "CmpEqI32",
                                          "JumpIfZero 44",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 44
                                          "LoadLocal 0",
                                          "PushI32 123",
                                          "CmpEqI32",
                                          "JumpIfZero 52",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 52
                                          "LoadLocal 0",
                                          "PushI32 125",
                                          "CmpEqI32",
                                          "JumpIfZero 60",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 60
                                          "LoadLocal 1",
                                          "ReturnI64",
                                      }),
                                      0);
      mod.functions[0].instructions[0].imm = static_cast<uint64_t>(static_cast<int64_t>(input));
      return mod;
    };
    const std::vector<int32_t> probes = {-100, -1, 0,  33, 34,  35,  44,  57,  58,  59, 90,
                                         91,   92, 93, 94, 122, 123, 124, 125, 126, 500};
    for (const int32_t probe : probes) {
      CAPTURE(probe);
      primec::IrModule module = makeSwitchMod(probe);
      const optimizer_test::Outcome before = optimizer_test::run(module);
      REQUIRE(before.ok);
      primec::OptimizationOptions options;
      options.enabledPasses = {"iv-elim", "cfg-simplify"};
      options.verifyEachPass = true;
      primec::IrOptimizationReport report;
      std::string error;
      REQUIRE_MESSAGE(
          primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
          error);
      const std::string text = listing(module);
      CHECK(text.find("ShrU64") != std::string::npos);
      CHECK(text.find("CmpLeU64") != std::string::npos);
      const optimizer_test::Outcome after = optimizer_test::run(module);
      REQUIRE(after.ok);
      CHECK(after.result == before.result);
    }
  }

  SUBCASE("mem2reg-promoted block-param equality chain folds to bitmask with exact equivalence") {
    const auto makeSwitchMod = [](int32_t input) {
      primec::IrModule mod = moduleOf(assemble({
                                          "PushI32 0",
                                          "StoreLocal 0",
                                          "PushI64 0",
                                          "StoreLocal 1",
                                          "LoadLocal 0",
                                          "PushI32 34",
                                          "CmpEqI32",
                                          "JumpIfZero 12",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 12
                                          "LoadLocal 0",
                                          "PushI32 44",
                                          "CmpEqI32",
                                          "JumpIfZero 20",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 20
                                          "LoadLocal 0",
                                          "PushI32 58",
                                          "CmpEqI32",
                                          "JumpIfZero 28",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 28
                                          "LoadLocal 0",
                                          "PushI32 91",
                                          "CmpEqI32",
                                          "JumpIfZero 36",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 36
                                          "LoadLocal 0",
                                          "PushI32 93",
                                          "CmpEqI32",
                                          "JumpIfZero 44",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 44
                                          "LoadLocal 0",
                                          "PushI32 123",
                                          "CmpEqI32",
                                          "JumpIfZero 52",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 52
                                          "LoadLocal 0",
                                          "PushI32 125",
                                          "CmpEqI32",
                                          "JumpIfZero 60",
                                          "LoadLocal 1",
                                          "PushI64 1",
                                          "AddI64",
                                          "StoreLocal 1",
                                          // 60
                                          "LoadLocal 1",
                                          "ReturnI64",
                                      }),
                                      0);
      mod.functions[0].instructions[0].imm = static_cast<uint64_t>(static_cast<int64_t>(input));
      return mod;
    };
    const std::vector<int32_t> probes = {-100, -1, 0,  33, 34,  35,  44,  57,  58,  59, 90,
                                         91,   92, 93, 94, 122, 123, 124, 125, 126, 500};
    for (const int32_t probe : probes) {
      CAPTURE(probe);
      primec::IrModule module = makeSwitchMod(probe);
      const optimizer_test::Outcome before = optimizer_test::run(module);
      REQUIRE(before.ok);
      primec::OptimizationOptions options;
      options.enabledPasses = {"mem2reg", "iv-elim", "cfg-simplify", "peephole"};
      options.verifyEachPass = true;
      primec::IrOptimizationReport report;
      std::string error;
      REQUIRE_MESSAGE(
          primec::optimizeIrModule(module, options, primec::IrValidationTarget::Any, report, error),
          error);
      const std::string text = listing(module);
      CHECK(text.find("ShrU64") != std::string::npos);
      CHECK((text.find("CmpLeU64") != std::string::npos ||
             text.find("CmpGtU64") != std::string::npos));
      CHECK(text.find("CmpEqI32") == std::string::npos);
      const optimizer_test::Outcome after = optimizer_test::run(module);
      REQUIRE(after.ok);
      CHECK(after.result == before.result);
    }
  }
}
