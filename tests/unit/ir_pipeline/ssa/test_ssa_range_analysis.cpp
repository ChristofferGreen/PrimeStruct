// The Tier 1 range analysis (SsaRangeAnalysis.h) on hand-built SsaModules: what it proves about loop indices, copy
// loops and divisors, and what it leaves unproved.
#include "SsaTestModules.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/ir/ssa/SsaRangeAnalysis.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.range");

namespace {

using namespace ssa_test;
using primec::IrOpcode;
using primec::SsaDischarge;
using primec::SsaObligationKind;
using primec::SsaRangeFacts;
using primec::SsaRangeOptions;

constexpr const char *BoundsMessage = "array index out of bounds";
constexpr const char *ContractMessage = "require failed";

// Appends instructions to a function without spelling out the builder arguments each time.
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
  SsaValueId i64(SsaBlockId block, int64_t value) {
    return op(block, IrOpcode::PushI64, {}, SsaType::I64, static_cast<uint64_t>(value));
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
  // A block that prints message `message` (a string table index) to stderr and ends the program.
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

std::string facts(const SsaModule &module, const SsaRangeOptions &options = {}) {
  const SsaRangeFacts result = primec::analyzeSsaRanges(module, options);
  REQUIRE(result.functions.size() == 1);
  CHECK(result.functions[0].converged);
  return primec::formatSsaDischargeFacts(module, result);
}

SsaRangeOptions countInI32Range() {
  SsaRangeOptions options;
  options.parameterAssumptions.push_back({0, 0, 0, INT32_MAX});
  return options;
}

// /loop(count) walks a local i from 0 while i < count and checks 0 <= i and i < count before using it, as the bounds
// check of `v[i]` does. `wrapIncrement` follows the add with the SextI32 of user-level i32 arithmetic.
//   b0(count): i = 0; br b1
//   b1: i < count ? b2 : b6
//   b2: i < 0 ? fault : b3             b3: i >= count ? fault : b4
//   b4: i = i + 1; br b1               b6: ret count
Fn indexLoop(bool wrapIncrement, uint64_t message = 0) {
  Fn fn("/loop", {SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32});
  const SsaBlockId header = fn.block();
  const SsaBlockId lowCheck = fn.block();
  const SsaBlockId highCheck = fn.block();
  const SsaBlockId step = fn.block();
  const SsaBlockId exit = fn.block();
  const SsaBlockId lowFault = fn.fault(message);
  const SsaBlockId highFault = fn.fault(message);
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

TEST_CASE("a counted loop proves 0 <= i < count for both checks of an index") {
  Fn fn = indexLoop(false);
  const SsaModule module = moduleOf(fn);
  CHECK(facts(module) == "function /loop block b2 terminator bounds proved\n"
                         "function /loop block b3 terminator bounds proved\n");
}

TEST_CASE("the same loop with a wrapping i32 increment needs count to fit i32") {
  Fn fn = indexLoop(true);
  const SsaModule module = moduleOf(fn);
  // Without a bound on count, i + 1 may leave the i32 range, so i may wrap below zero: the low check stays unproved
  // while the high check, which only needs i < count, is still proved.
  CHECK(facts(module) == "function /loop block b2 terminator bounds unproved\n"
                         "function /loop block b3 terminator bounds proved\n");
  // A caller that promises count in [0, INT32_MAX] makes the increment fit.
  CHECK(facts(module, countInI32Range()) == "function /loop block b2 terminator bounds proved\n"
                                            "function /loop block b3 terminator bounds proved\n");
}

TEST_CASE("a check that does not follow from the loop is unproved") {
  // /loop2(count, limit) checks i < limit although the loop runs to count: nothing relates the two.
  Fn fn("/loop2", {SsaType::I32, SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32, SsaType::I32});
  const SsaBlockId header = fn.block();
  const SsaBlockId check = fn.block();
  const SsaBlockId step = fn.block();
  const SsaBlockId exit = fn.block();
  const SsaBlockId bad = fn.fault(0);
  fn.store(entry, 0, fn.i32(entry, 0));
  fn.br(entry, header);
  fn.condBr(header,
            fn.cmp(header, IrOpcode::CmpLtI32, fn.load(header, 0), fn.param(entry, 0)),
            check,
            exit);
  fn.condBr(
      check, fn.cmp(check, IrOpcode::CmpGeI32, fn.load(check, 0), fn.param(entry, 1)), bad, step);
  fn.store(
      step, 0, fn.op(step, IrOpcode::AddI32, {fn.load(step, 0), fn.i32(step, 1)}, SsaType::I32));
  fn.br(step, header);
  fn.ret(exit, fn.param(entry, 0));
  const SsaModule module = moduleOf(fn);
  CHECK(facts(module) == "function /loop2 block b2 terminator bounds unproved\n");
}

TEST_CASE("a loop on block parameters proves its bounds the same way") {
  // The SSA form of the loop: i is a parameter of the header that the back edge updates.
  Fn fn("/loop3", {SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32});
  const SsaBlockId header = fn.block({SsaType::I32});
  const SsaBlockId check = fn.block();
  const SsaBlockId step = fn.block();
  const SsaBlockId exit = fn.block();
  const SsaBlockId lowFault = fn.fault(0);
  const SsaBlockId highFault = fn.fault(0);
  const SsaBlockId high = fn.block();
  const SsaValueId count = fn.param(entry, 0);
  const SsaValueId i = fn.param(header, 0);
  fn.br(entry, header, {fn.i32(entry, 0)});
  fn.condBr(header, fn.cmp(header, IrOpcode::CmpLtI32, i, count), check, exit);
  fn.condBr(check, fn.cmp(check, IrOpcode::CmpLtI32, i, fn.i32(check, 0)), lowFault, high);
  fn.condBr(high, fn.cmp(high, IrOpcode::CmpGeI32, i, count), highFault, step);
  const SsaValueId next = fn.op(step, IrOpcode::AddI32, {i, fn.i32(step, 1)}, SsaType::I32);
  fn.br(step, header, {next});
  fn.ret(exit, count);
  const SsaModule module = moduleOf(fn);
  CHECK(facts(module) == "function /loop3 block b2 terminator bounds proved\n"
                         "function /loop3 block b7 terminator bounds proved\n");
}

namespace {

// /copy(src, dst) copies src into dst: for i < src, dst[i] = src[i], checking i against both counts. It first requires
// count(dst) == count(src), as a precondition would.
//   b0: [require src == dst ? b1 : fault]
//   loop: i < src; check i >= src; check i >= dst
Fn copyLoop() {
  Fn fn("/copy", {SsaType::I32, SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32, SsaType::I32});
  const SsaBlockId start = fn.block();
  const SsaBlockId header = fn.block({SsaType::I32});
  const SsaBlockId srcCheck = fn.block();
  const SsaBlockId dstCheck = fn.block();
  const SsaBlockId step = fn.block();
  const SsaBlockId exit = fn.block();
  const SsaBlockId contractFault = fn.fault(1);
  const SsaBlockId srcFault = fn.fault(0);
  const SsaBlockId dstFault = fn.fault(0);
  const SsaValueId src = fn.param(entry, 0);
  const SsaValueId dst = fn.param(entry, 1);
  fn.condBr(entry, fn.cmp(entry, IrOpcode::CmpEqI32, src, dst), start, contractFault);
  fn.br(start, header, {fn.i32(start, 0)});
  const SsaValueId i = fn.param(header, 0);
  fn.condBr(header, fn.cmp(header, IrOpcode::CmpLtI32, i, src), srcCheck, exit);
  fn.condBr(srcCheck, fn.cmp(srcCheck, IrOpcode::CmpGeI32, i, src), srcFault, dstCheck);
  fn.condBr(dstCheck, fn.cmp(dstCheck, IrOpcode::CmpGeI32, i, dst), dstFault, step);
  fn.br(step, header, {fn.op(step, IrOpcode::AddI32, {i, fn.i32(step, 1)}, SsaType::I32)});
  fn.ret(exit, src);
  return fn;
}

} // namespace

TEST_CASE("a copy loop proves count(dst) == count(src) from a require") {
  Fn fn = copyLoop();
  const SsaModule module = moduleOf(fn);
  // The require itself is a check that can fire; the two index checks inside the loop cannot.
  CHECK(facts(module) == "function /copy block b0 terminator contract unproved\n"
                         "function /copy block b3 terminator bounds proved\n"
                         "function /copy block b4 terminator bounds proved\n");
}

TEST_CASE("a copy loop without the require leaves the destination check unproved") {
  Fn fn("/copy2", {SsaType::I32, SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32, SsaType::I32});
  const SsaBlockId header = fn.block({SsaType::I32});
  const SsaBlockId srcCheck = fn.block();
  const SsaBlockId dstCheck = fn.block();
  const SsaBlockId step = fn.block();
  const SsaBlockId exit = fn.block();
  const SsaBlockId srcFault = fn.fault(0);
  const SsaBlockId dstFault = fn.fault(0);
  const SsaValueId src = fn.param(entry, 0);
  const SsaValueId dst = fn.param(entry, 1);
  fn.br(entry, header, {fn.i32(entry, 0)});
  const SsaValueId i = fn.param(header, 0);
  fn.condBr(header, fn.cmp(header, IrOpcode::CmpLtI32, i, src), srcCheck, exit);
  fn.condBr(srcCheck, fn.cmp(srcCheck, IrOpcode::CmpGeI32, i, src), srcFault, dstCheck);
  fn.condBr(dstCheck, fn.cmp(dstCheck, IrOpcode::CmpGeI32, i, dst), dstFault, step);
  fn.br(step, header, {fn.op(step, IrOpcode::AddI32, {i, fn.i32(step, 1)}, SsaType::I32)});
  fn.ret(exit, src);
  const SsaModule module = moduleOf(fn);
  CHECK(facts(module) == "function /copy2 block b2 terminator bounds proved\n"
                         "function /copy2 block b3 terminator bounds unproved\n");
}

TEST_CASE("a divisor is proved non-zero by a constant, a guard or a range") {
  Fn fn("/divide", {SsaType::I32, SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32, SsaType::I32});
  const SsaBlockId guarded = fn.block();
  const SsaBlockId fail = fn.fault(1);
  const SsaValueId value = fn.param(entry, 0);
  const SsaValueId divisor = fn.param(entry, 1);
  // A constant divisor, then a parameter nothing checked.
  const SsaValueId byConstant =
      fn.op(entry, IrOpcode::DivI32, {value, fn.i32(entry, 4)}, SsaType::I32);
  fn.op(entry, IrOpcode::DivI32, {value, divisor}, SsaType::I32);
  // `require(divisor != 0)`: the check itself can fire, and after it the divisor is not zero.
  fn.condBr(entry, fn.cmp(entry, IrOpcode::CmpNeI32, divisor, fn.i32(entry, 0)), guarded, fail);
  fn.ret(guarded, fn.op(guarded, IrOpcode::DivI32, {byConstant, divisor}, SsaType::I32));
  const SsaModule module = moduleOf(fn);
  const std::string expected = "function /divide block b0 instruction 1 divisor proved\n"
                               "function /divide block b0 instruction 2 divisor unproved\n"
                               "function /divide block b0 terminator contract unproved\n"
                               "function /divide block b1 instruction 0 divisor proved\n";
  CHECK(facts(module) == expected);
  // A caller that promises divisor in [1, 9] proves the second division too.
  SsaRangeOptions positive;
  positive.parameterAssumptions.push_back({0, 1, 1, 9});
  CHECK(facts(module, positive) == "function /divide block b0 instruction 1 divisor proved\n"
                                   "function /divide block b0 instruction 2 divisor proved\n"
                                   "function /divide block b0 terminator contract proved\n"
                                   "function /divide block b1 instruction 0 divisor proved\n");
}

TEST_CASE("a division by a value that wraps to zero is unproved") {
  // x in [-1, 5] and the divisor x + 1: zero at x == -1. With x in [0, 5] the divisor is in [1, 6].
  Fn fn("/wrap", {SsaType::I32}, SsaType::I32);
  const SsaBlockId entry = fn.block({SsaType::I32});
  const SsaValueId x = fn.param(entry, 0);
  const SsaValueId divisor = fn.op(entry, IrOpcode::AddI32, {x, fn.i32(entry, 1)}, SsaType::I32);
  fn.ret(entry, fn.op(entry, IrOpcode::DivI32, {fn.i32(entry, 100), divisor}, SsaType::I32));
  const SsaModule module = moduleOf(fn);
  SsaRangeOptions options;
  options.parameterAssumptions.push_back({0, 0, -1, 5});
  CHECK(facts(module, options) == "function /wrap block b0 instruction 3 divisor unproved\n");
  options.parameterAssumptions[0].min = 0;
  CHECK(facts(module, options) == "function /wrap block b0 instruction 3 divisor proved\n");
  // No assumption: x may be anything, and x + 1 wraps to the minimum rather than to a fact.
  CHECK(facts(module) == "function /wrap block b0 instruction 3 divisor unproved\n");
}

TEST_CASE("a product that may overflow the slot gives no bound") {
  Fn fn("/mul", {SsaType::I64, SsaType::I64}, SsaType::I64);
  const SsaBlockId entry = fn.block({SsaType::I64, SsaType::I64});
  const SsaValueId product =
      fn.op(entry, IrOpcode::MulI64, {fn.param(entry, 0), fn.param(entry, 1)}, SsaType::I64);
  const SsaValueId small =
      fn.op(entry, IrOpcode::MulI64, {fn.param(entry, 0), fn.i64(entry, 3)}, SsaType::I64);
  fn.ret(entry, fn.op(entry, IrOpcode::DivI64, {small, product}, SsaType::I64));
  const SsaModule module = moduleOf(fn);
  SsaRangeOptions options;
  options.parameterAssumptions.push_back({0, 0, 1, 1000});
  options.parameterAssumptions.push_back({0, 1, 1, 1000});
  // Bounded operands: the product is in [1, 1000000], so the divisor is not zero, and `small` is in [3, 3000].
  const SsaRangeFacts bounded = primec::analyzeSsaRanges(module, options);
  CHECK(primec::formatSsaDischargeFacts(module, bounded) ==
        "function /mul block b0 instruction 3 divisor proved\n");
  CHECK(bounded.functions[0].values[small].min == 3);
  CHECK(bounded.functions[0].values[small].max == 3000);
  // Unbounded operands: the product may wrap to zero, so it is unknown and the division is unproved.
  CHECK(facts(module) == "function /mul block b0 instruction 3 divisor unproved\n");
}

TEST_CASE("a branch on a constant leaves the other arm unreachable") {
  Fn fn("/dead", {}, SsaType::I32);
  const SsaBlockId entry = fn.block();
  const SsaBlockId live = fn.block();
  const SsaBlockId dead = fn.block();
  const SsaValueId zero = fn.i32(entry, 0);
  fn.condBr(entry, fn.cmp(entry, IrOpcode::CmpLtI32, zero, fn.i32(entry, 1)), live, dead);
  fn.ret(live, zero);
  const SsaValueId divisor = fn.i32(dead, 0);
  fn.ret(dead, fn.op(dead, IrOpcode::DivI32, {zero, divisor}, SsaType::I32));
  const SsaModule module = moduleOf(fn);
  // The division by zero is in a block no execution reaches, so it holds vacuously.
  CHECK(facts(module) == "function /dead block b2 instruction 1 divisor proved (unreachable)\n");
}

TEST_CASE("an unbounded counter loop converges and proves nothing about its bound") {
  // i counts up without a limit; a check i >= 100 inside the loop can fire.
  Fn fn("/count_up", {}, SsaType::I32);
  const SsaBlockId entry = fn.block();
  const SsaBlockId header = fn.block({SsaType::I32});
  const SsaBlockId step = fn.block();
  const SsaBlockId fail = fn.fault(0);
  const SsaValueId i = fn.param(header, 0);
  fn.br(entry, header, {fn.i32(entry, 0)});
  fn.condBr(header, fn.cmp(header, IrOpcode::CmpGeI32, i, fn.i32(header, 100)), fail, step);
  fn.br(step, header, {fn.op(step, IrOpcode::AddI32, {i, fn.i32(step, 1)}, SsaType::I32)});
  const SsaModule module = moduleOf(fn);
  CHECK(facts(module) == "function /count_up block b1 terminator bounds unproved\n");
  // The index is non-negative on every iteration, whatever the bound.
  const SsaRangeFacts result = primec::analyzeSsaRanges(module);
  CHECK(result.functions[0].values[i].min == 0);
}

TEST_CASE("two loads of one count are one value until memory may change") {
  // /reload(p, i): the count is the word at p + 16. The loop check i < count guards a second load of it.
  for (const bool storeBetween : {false, true}) {
    Fn fn("/reload", {SsaType::Ptr, SsaType::I32}, SsaType::I32);
    const SsaBlockId entry = fn.block({SsaType::Ptr, SsaType::I32});
    const SsaBlockId check = fn.block();
    const SsaBlockId ok = fn.block();
    const SsaBlockId fail = fn.fault(0);
    const SsaValueId p = fn.param(entry, 0);
    const SsaValueId i = fn.param(entry, 1);
    const SsaValueId base = primec::ssaAppendCast(fn.function, entry, p, SsaType::I64);
    const SsaValueId address = primec::ssaAppendCast(
        fn.function,
        entry,
        fn.op(entry, IrOpcode::AddI64, {base, fn.i64(entry, 16)}, SsaType::I64),
        SsaType::Ptr);
    const SsaValueId first = fn.op(entry, IrOpcode::LoadIndirect, {address}, SsaType::I32);
    fn.condBr(entry, fn.cmp(entry, IrOpcode::CmpLtI32, i, first), check, fail);
    if (storeBetween) {
      // A store to an unrelated address may alias the count.
      fn.op(check, IrOpcode::StoreIndirect, {fn.param(entry, 0), fn.i32(check, 7)}, SsaType::I32);
    }
    const SsaValueId againBase = primec::ssaAppendCast(fn.function, check, p, SsaType::I64);
    const SsaValueId againAddress = primec::ssaAppendCast(
        fn.function,
        check,
        fn.op(check, IrOpcode::AddI64, {againBase, fn.i64(check, 16)}, SsaType::I64),
        SsaType::Ptr);
    const SsaValueId again = fn.op(check, IrOpcode::LoadIndirect, {againAddress}, SsaType::I32);
    fn.condBr(check, fn.cmp(check, IrOpcode::CmpGeI32, i, again), fail, ok);
    fn.ret(ok, i);
    const SsaModule module = moduleOf(fn);
    const std::string status = storeBetween ? "unproved" : "proved";
    CHECK(facts(module) == "function /reload block b0 terminator bounds unproved\n"
                           "function /reload block b1 terminator bounds " +
                               status + "\n");
  }
}

TEST_CASE("the analysis is deterministic") {
  Fn fn = copyLoop();
  const SsaModule module = moduleOf(fn);
  CHECK(facts(module) == facts(module));
}

namespace {

struct Random {
  uint64_t state;
  uint64_t next() {
    state = state * 6364136223846793005ull + 1442695040888963407ull;
    return state >> 33;
  }
  uint64_t below(uint64_t limit) {
    return next() % limit;
  }
};

// One value of a random function: a parameter (op PushI64 with no constant flag), a constant, or an operation on
// earlier values (indices into the list the step belongs to).
struct Step {
  IrOpcode op = IrOpcode::PushI64;
  bool isParameter = false;
  int64_t constant = 0;
  size_t left = 0;
  size_t right = 0;
  SsaValueId value = primec::SsaNoValue;
};

constexpr IrOpcode UnaryOps[] = {IrOpcode::NegI64, IrOpcode::SextI32, IrOpcode::ZextU8};
constexpr IrOpcode BinaryOps[] = {IrOpcode::AddI64,
                                  IrOpcode::SubI64,
                                  IrOpcode::MulI64,
                                  IrOpcode::DivI64,
                                  IrOpcode::DivU64,
                                  IrOpcode::AndI64,
                                  IrOpcode::OrI64,
                                  IrOpcode::XorI64,
                                  IrOpcode::ShrI64,
                                  IrOpcode::ShrU64};
constexpr IrOpcode CompareOps[] = {IrOpcode::CmpLtI64,
                                   IrOpcode::CmpLeI64,
                                   IrOpcode::CmpGtI64,
                                   IrOpcode::CmpGeI64,
                                   IrOpcode::CmpEqI64,
                                   IrOpcode::CmpNeI64,
                                   IrOpcode::CmpLtU64,
                                   IrOpcode::CmpGeU64};

bool isUnsignedOp(IrOpcode op) {
  return op == IrOpcode::DivU64 || op == IrOpcode::ShrU64 || op == IrOpcode::CmpLtU64 ||
         op == IrOpcode::CmpGeU64;
}

// Appends an operation on i64 values to `block`, with the casts its operand and result types ask for, and returns the
// i64 value that holds the result.
SsaValueId emit(Fn &fn, SsaBlockId block, IrOpcode op, SsaValueId left, SsaValueId right) {
  const bool unary = op == IrOpcode::NegI64 || op == IrOpcode::SextI32 || op == IrOpcode::ZextU8;
  const SsaType operandType = isUnsignedOp(op) ? SsaType::U64 : SsaType::I64;
  const auto as = [&](SsaValueId value, SsaType type) {
    return primec::ssaAppendCast(fn.function, block, value, type);
  };
  SsaType resultType = SsaType::I64;
  if (op == IrOpcode::SextI32) {
    resultType = SsaType::I32;
  } else if (op == IrOpcode::ZextU8) {
    resultType = SsaType::U8;
  } else if (op == IrOpcode::DivU64 || op == IrOpcode::ShrU64) {
    resultType = SsaType::U64;
  }
  std::vector<SsaValueId> operands = {as(left, operandType)};
  if (!unary) {
    operands.push_back(as(right, operandType));
  }
  const SsaValueId result = fn.op(block, op, operands, resultType);
  return resultType == SsaType::I64 ? result : as(result, SsaType::I64);
}

void addStep(Fn &fn, Random &random, SsaBlockId block, std::vector<Step> &steps) {
  Step step;
  const uint64_t pick = random.below(10);
  if (pick < 2) {
    const int64_t choices[] = {0, 1, -1, 2, 7, 255, 1000, INT32_MAX, INT64_MAX, INT64_MIN};
    step.constant = choices[random.below(10)];
    step.value = fn.i64(block, step.constant);
  } else if (pick < 4) {
    step.op = UnaryOps[random.below(3)];
    step.left = random.below(steps.size());
    step.value = emit(fn, block, step.op, steps[step.left].value, primec::SsaNoValue);
  } else {
    step.op = BinaryOps[random.below(10)];
    step.left = random.below(steps.size());
    step.right = random.below(steps.size());
    step.value = emit(fn, block, step.op, steps[step.left].value, steps[step.right].value);
  }
  steps.push_back(step);
}

// Runs `steps` on the parameters; false when a division by zero ends the run. `values` gets one slot per step.
bool evaluate(const std::vector<Step> &steps, std::vector<uint64_t> &values) {
  for (size_t index = values.size(); index < steps.size(); ++index) {
    const Step &step = steps[index];
    uint64_t result = static_cast<uint64_t>(step.constant);
    if (step.op != IrOpcode::PushI64) {
      const uint64_t left = values[step.left];
      const uint64_t right =
          step.op == IrOpcode::NegI64 || step.op == IrOpcode::SextI32 || step.op == IrOpcode::ZextU8
              ? left
              : values[step.right];
      if (primec::evalPureOpcode(step.op, left, right, result) != primec::IrPureEval::Ok) {
        return false;
      }
    }
    values.push_back(result);
  }
  return true;
}

} // namespace

TEST_CASE("the published ranges hold on random straight-line and branching code") {
  Random random{12345};
  const int64_t interesting[] = {INT64_MIN, -1000, -2, -1, 0, 1, 2, 3, 100, 255, 70000, INT64_MAX};
  size_t compared = 0;
  size_t informative = 0;
  for (int round = 0; round < 400; ++round) {
    Fn fn("/fuzz", {SsaType::I64, SsaType::I64}, SsaType::I64);
    const SsaBlockId entry = fn.block({SsaType::I64, SsaType::I64});
    const SsaBlockId left = fn.block();
    const SsaBlockId right = fn.block();
    std::vector<Step> shared;
    for (size_t index = 0; index < 2; ++index) {
      Step parameter;
      parameter.isParameter = true;
      parameter.value = fn.param(entry, index);
      shared.push_back(parameter);
    }
    for (int count = 0; count < 4; ++count) {
      addStep(fn, random, entry, shared);
    }
    const IrOpcode compareOp = CompareOps[random.below(8)];
    const size_t compareLeft = random.below(shared.size());
    const size_t compareRight = random.below(shared.size());
    const SsaType compareType = isUnsignedOp(compareOp) ? SsaType::U64 : SsaType::I64;
    fn.condBr(
        entry,
        fn.cmp(entry,
               compareOp,
               primec::ssaAppendCast(fn.function, entry, shared[compareLeft].value, compareType),
               primec::ssaAppendCast(fn.function, entry, shared[compareRight].value, compareType)),
        left,
        right);
    std::vector<Step> arms[2] = {shared, shared};
    for (int arm = 0; arm < 2; ++arm) {
      for (int count = 0; count < 4; ++count) {
        addStep(fn, random, arm == 0 ? left : right, arms[arm]);
      }
      fn.ret(arm == 0 ? left : right, arms[arm].back().value);
    }
    const SsaModule module = moduleOf(fn);

    // Parameters in a random range each; runs inside the ranges.
    SsaRangeOptions options;
    int64_t low[2];
    int64_t high[2];
    for (uint32_t index = 0; index < 2; ++index) {
      low[index] = interesting[random.below(12)];
      high[index] = interesting[random.below(12)];
      if (low[index] > high[index]) {
        std::swap(low[index], high[index]);
      }
      options.parameterAssumptions.push_back({0, index, low[index], high[index]});
    }
    const SsaRangeFacts result = primec::analyzeSsaRanges(module, options);
    REQUIRE(result.functions.size() == 1);
    CHECK(result.functions[0].converged);
    for (int run = 0; run < 24; ++run) {
      const auto pick = [&](int64_t lo, int64_t hi) {
        if (random.below(3) == 0) {
          return random.below(2) == 0 ? lo : hi;
        }
        const uint64_t span = static_cast<uint64_t>(hi) - static_cast<uint64_t>(lo);
        return static_cast<int64_t>(static_cast<uint64_t>(lo) + (span == ~uint64_t{0}
                                                                     ? random.next()
                                                                     : random.below(span + 1)));
      };
      std::vector<uint64_t> values = {static_cast<uint64_t>(pick(low[0], high[0])),
                                      static_cast<uint64_t>(pick(low[1], high[1]))};
      const bool ok = evaluate(shared, values);
      for (size_t index = 0; index < values.size(); ++index) {
        const primec::SsaValueRange &range = result.functions[0].values[shared[index].value];
        const int64_t concrete = static_cast<int64_t>(values[index]);
        ++compared;
        informative += range.min != INT64_MIN || range.max != INT64_MAX ? 1 : 0;
        const bool inside = concrete >= range.min && concrete <= range.max;
        CHECK_MESSAGE(inside,
                      "round ",
                      round,
                      " shared step ",
                      index,
                      " value ",
                      concrete,
                      " range [",
                      range.min,
                      ", ",
                      range.max,
                      "]");
      }
      if (!ok) {
        continue;
      }
      uint64_t condition = 0;
      primec::evalPureOpcode(compareOp, values[compareLeft], values[compareRight], condition);
      const std::vector<Step> &arm = arms[condition != 0 ? 0 : 1];
      std::vector<uint64_t> armValues = values;
      evaluate(arm, armValues);
      for (size_t index = shared.size(); index < armValues.size(); ++index) {
        const primec::SsaValueRange &range = result.functions[0].values[arm[index].value];
        const int64_t concrete = static_cast<int64_t>(armValues[index]);
        ++compared;
        informative += range.min != INT64_MIN || range.max != INT64_MAX ? 1 : 0;
        const bool inside = concrete >= range.min && concrete <= range.max;
        CHECK_MESSAGE(inside,
                      "round ",
                      round,
                      " arm step ",
                      index,
                      " value ",
                      concrete,
                      " range [",
                      range.min,
                      ", ",
                      range.max,
                      "]");
      }
    }
  }
  CHECK(compared > 10000);
  CHECK(informative > 5000);
}

TEST_SUITE_END();
