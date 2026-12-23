// Tests for opt-in proved runtime check erasure (SsaEraseProvedChecks.h):
//   - Golden SSA IR dumps showing proved bounds/contract checks disappear while unproved checks stay.
//   - Explicit divisor zero-guards disappear when proved non-zero while division ops stay intact.
//   - Differential VM execution comparing outputs and trap behavior with erasure off vs on.
#include "SsaTestModules.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaEraseProvedChecks.h"
#include "primec/ir/ssa/SsaPrinter.h"
#include "primec/ir/ssa/SsaRangeAnalysis.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "tests/unit/ir_pipeline/optimizer/test_ir_vm_run.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.range");

namespace {

using namespace ssa_test;
using optimizer_test::Outcome;
using primec::IrOpcode;
using primec::SsaRangeOptions;

constexpr const char *BoundsMessage = "array index out of bounds";
constexpr const char *ContractMessage = "require failed";

struct Fn {
  SsaFunction function;

  explicit Fn(const std::string &name, std::vector<SsaType> parameters, SsaType returnType)
      : function(makeFunction(name, std::move(parameters), returnType)) {
  }

  SsaBlockId block(std::vector<SsaType> parameters = {}) {
    return primec::ssaAddBlock(function, parameters);
  }
  SsaValueId param(SsaBlockId block, size_t index) const {
    return function.blocks[block].params[index];
  }
  SsaValueId op(SsaBlockId block,
                IrOpcode opcode,
                std::vector<SsaValueId> operands,
                SsaType type,
                uint64_t imm = 0) {
    return primec::ssaAppend(function, block, opcode, imm, std::move(operands), type);
  }
  SsaValueId i32(SsaBlockId block, int32_t value) {
    return op(block, IrOpcode::PushI32, {}, SsaType::I32, static_cast<uint32_t>(value));
  }
  SsaValueId cmp(SsaBlockId block, IrOpcode opcode, SsaValueId left, SsaValueId right) {
    return op(block, opcode, {left, right}, SsaType::Bool);
  }
  SsaValueId load(SsaBlockId block, uint32_t slot) {
    return op(block, IrOpcode::LoadLocal, {}, SsaType::I32, slot);
  }
  void store(SsaBlockId block, uint32_t slot, SsaValueId value) {
    op(block, IrOpcode::StoreLocal, {value}, SsaType::Void, slot);
  }
  void br(SsaBlockId block, SsaBlockId target, std::vector<SsaValueId> args = {}) {
    primec::ssaSetBr(function, block, SsaBranchTarget{target, std::move(args)});
  }
  void condBr(SsaBlockId block, SsaValueId cond, SsaBlockId onTrue, SsaBlockId onFalse) {
    primec::ssaSetCondBr(
        function, block, cond, SsaBranchTarget{onTrue, {}}, SsaBranchTarget{onFalse, {}});
  }
  void ret(SsaBlockId block, SsaValueId value) {
    primec::ssaSetRet(function, block, value);
  }
  SsaBlockId fault(uint64_t message) {
    const SsaBlockId block = this->block();
    op(block,
       IrOpcode::PrintString,
       {},
       SsaType::Void,
       primec::encodePrintStringImm(message, primec::encodePrintFlags(true, true)));
    primec::ssaSetTrap(function, block, 3);
    return block;
  }
};

SsaModule moduleOf(Fn &fn) {
  SsaModule module;
  module.functions.push_back(fn.function);
  module.entryIndex = 0;
  module.stringTable = {BoundsMessage, ContractMessage};
  std::string error;
  REQUIRE_MESSAGE(primec::verifySsaModule(module, error), error);
  return module;
}

Outcome runSsaOnVm(const SsaModule &module) {
  primec::IrModule ir;
  std::string error;
  REQUIRE_MESSAGE(primec::convertSsaToPsir(module, ir, error), error);
  REQUIRE_MESSAGE(primec::validateIrModule(ir, primec::IrValidationTarget::Vm, error), error);
  return optimizer_test::run(ir);
}

bool contains(const std::string &text, const std::string &needle) {
  return text.find(needle) != std::string::npos;
}

// /loop(count): walks i from 0 while i < count, checking both 0 <= i and i < count.
// Both checks are proved and erased when increment does not wrap.
Fn countedBoundsLoop(bool wrapIncrement) {
  Fn fn("/loop", {SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32});
  const SsaBlockId header = fn.block();
  const SsaBlockId lowCheck = fn.block();
  const SsaBlockId highCheck = fn.block();
  const SsaBlockId step = fn.block();
  const SsaBlockId exit = fn.block();
  const SsaBlockId lowFault = fn.fault(0);
  const SsaBlockId highFault = fn.fault(0);
  const SsaValueId count = fn.param(entry, 0);
  fn.store(entry, 0, fn.i32(entry, 0));
  fn.br(entry, header);
  fn.condBr(header, fn.cmp(header, IrOpcode::CmpLtI32, fn.load(header, 0), count), lowCheck, exit);
  fn.condBr(lowCheck,
            fn.cmp(lowCheck, IrOpcode::CmpLtI32, fn.load(lowCheck, 0), fn.i32(lowCheck, 0)),
            lowFault,
            highCheck);
  fn.condBr(highCheck,
            fn.cmp(highCheck, IrOpcode::CmpGeI32, fn.load(highCheck, 0), count),
            highFault,
            step);
  SsaValueId next =
      fn.op(step, IrOpcode::AddI32, {fn.load(step, 0), fn.i32(step, 1)}, SsaType::I32);
  if (wrapIncrement) {
    next = fn.op(step, IrOpcode::SextI32, {next}, SsaType::I32);
  }
  fn.store(step, 0, next);
  fn.br(step, header);
  fn.ret(exit, count);
  return fn;
}

} // namespace

TEST_CASE("erase-proved-checks removes proved bounds checks in golden SSA IR") {
  Fn fn = countedBoundsLoop(false);
  SsaModule module = moduleOf(fn);

  const std::string beforeFacts =
      primec::formatSsaDischargeFacts(module, primec::analyzeSsaRanges(module));
  CHECK(beforeFacts == "function /loop block b2 terminator bounds proved\n"
                       "function /loop block b3 terminator bounds proved\n");

  bool changed = false;
  std::string error;
  REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(module, SsaRangeOptions{}, changed, error), error);
  CHECK(changed);
  CHECK(primec::verifySsaModule(module, error));

  const std::string afterDump = primec::formatSsaModule(module);
  CHECK_FALSE(contains(afterDump, "trap"));
  CHECK_FALSE(contains(afterDump, "PrintString"));
  CHECK(primec::formatSsaDischargeFacts(module, primec::analyzeSsaRanges(module)).empty());

  // Running erasure again is a no-op.
  bool changedAgain = false;
  REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(module, SsaRangeOptions{}, changedAgain, error),
                  error);
  CHECK_FALSE(changedAgain);
}

TEST_CASE("erase-proved-checks preserves unproved checks and erases only proved ones") {
  // With wrapping i32 increment and no parameter assumption:
  //   b2 (i < 0) is unproved -> MUST stay intact.
  //   b3 (i >= count) is proved -> erased.
  Fn fn = countedBoundsLoop(true);
  SsaModule module = moduleOf(fn);

  bool changed = false;
  std::string error;
  REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(module, SsaRangeOptions{}, changed, error), error);
  CHECK(changed);
  CHECK(primec::verifySsaModule(module, error));

  const std::string afterPartial =
      primec::formatSsaDischargeFacts(module, primec::analyzeSsaRanges(module));
  CHECK(afterPartial == "function /loop block b2 terminator bounds unproved\n");
  CHECK(contains(primec::formatSsaModule(module), "trap"));

  // With count in [0, INT32_MAX], the remaining low check is now proved and erased too.
  SsaRangeOptions assumed;
  assumed.parameterAssumptions.push_back({0, 0, 0, INT32_MAX});
  bool changedWithAssumption = false;
  REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(module, assumed, changedWithAssumption, error),
                  error);
  CHECK(changedWithAssumption);
  CHECK(primec::verifySsaModule(module, error));
  CHECK(primec::formatSsaDischargeFacts(module, primec::analyzeSsaRanges(module, assumed)).empty());
  CHECK_FALSE(contains(primec::formatSsaModule(module), "trap"));
}

TEST_CASE("erase-proved-checks erases proved require and zero-guard while preserving div") {
  // Entry checks:
  //   1. require(divisor != 0) -> proved under assumption divisor in [1, 9], unproved without.
  //   2. DivI32(value, divisor) -> MUST remain even when zero-guard is erased.
  Fn fn("/divide", {SsaType::I32, SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32, SsaType::I32});
  const SsaBlockId guarded = fn.block();
  const SsaBlockId fail = fn.fault(1);
  const SsaValueId value = fn.param(entry, 0);
  const SsaValueId divisor = fn.param(entry, 1);
  fn.condBr(entry, fn.cmp(entry, IrOpcode::CmpNeI32, divisor, fn.i32(entry, 0)), guarded, fail);
  fn.ret(guarded, fn.op(guarded, IrOpcode::DivI32, {value, divisor}, SsaType::I32));

  // Without assumptions: contract check is unproved -> module is untouched.
  SsaModule unproved = moduleOf(fn);
  const std::string originalDump = primec::formatSsaModule(unproved);
  bool changed = false;
  std::string error;
  REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(unproved, SsaRangeOptions{}, changed, error), error);
  CHECK_FALSE(changed);
  CHECK(primec::formatSsaModule(unproved) == originalDump);

  // With divisor in [1, 9]: zero-guard contract check is erased, DivI32 stays intact.
  SsaModule proved = moduleOf(fn);
  SsaRangeOptions positive;
  positive.parameterAssumptions.push_back({0, 1, 1, 9});
  REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(proved, positive, changed, error), error);
  CHECK(changed);
  CHECK(primec::verifySsaModule(proved, error));

  const std::string afterDump = primec::formatSsaModule(proved);
  CHECK_FALSE(contains(afterDump, "trap"));
  CHECK_FALSE(contains(afterDump, "PrintString"));
  CHECK(contains(afterDump, "DivI32"));
  CHECK(primec::formatSsaDischargeFacts(proved, primec::analyzeSsaRanges(proved, positive)) ==
        "function /divide block b1 instruction 0 divisor proved\n");
}

TEST_CASE("erase-proved-checks preserves VM outputs and trap behavior") {
  // Helper function /main() calls /check_and_run(x):
  //   - proved check (x is 10, require(x > 0)) is erased
  //   - unproved check (param y is 0, require(y > 0)) still traps cleanly!
  auto buildModule = [](int32_t secondArg) {
    Fn fn("/main", {}, SsaType::I32);
    const SsaBlockId entry = fn.block();
    const SsaBlockId afterProved = fn.block();
    const SsaBlockId afterUnproved = fn.block();
    const SsaBlockId faultProved = fn.fault(0);
    const SsaBlockId faultUnproved = fn.fault(1);
    const SsaValueId ten = fn.i32(entry, 10);
    const SsaValueId zero = fn.i32(entry, 0);
    fn.condBr(entry, fn.cmp(entry, IrOpcode::CmpGtI32, ten, zero), afterProved, faultProved);
    const SsaValueId arg = fn.i32(afterProved, secondArg);
    const SsaValueId zero2 = fn.i32(afterProved, 0);
    fn.condBr(afterProved,
              fn.cmp(afterProved, IrOpcode::CmpGtI32, arg, zero2),
              afterUnproved,
              faultUnproved);
    fn.ret(afterUnproved, fn.op(afterUnproved, IrOpcode::AddI32, {ten, arg}, SsaType::I32));
    return moduleOf(fn);
  };

  // Safe execution: identical result with erasure off and on.
  {
    SsaModule before = buildModule(5);
    SsaModule after = before;
    bool changed = false;
    std::string error;
    REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(after, SsaRangeOptions{}, changed, error), error);
    CHECK(changed);
    CHECK(runSsaOnVm(after) == runSsaOnVm(before));
    CHECK(runSsaOnVm(after).ok);
    CHECK(runSsaOnVm(after).result == 15);
  }

  // Trapping execution: unproved check still traps with identical error/exit status.
  {
    SsaModule before = buildModule(-1);
    SsaModule after = before;
    bool changed = false;
    std::string error;
    REQUIRE_MESSAGE(primec::eraseProvedSsaChecks(after, SsaRangeOptions{}, changed, error), error);
    CHECK(changed);
    const Outcome outBefore = runSsaOnVm(before);
    const Outcome outAfter = runSsaOnVm(after);
    CHECK(outBefore.ok);
    CHECK(outBefore.result == 3);
    CHECK(outAfter == outBefore);
  }
}

TEST_SUITE_END();
