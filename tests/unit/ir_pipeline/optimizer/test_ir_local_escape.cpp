#include "primec/ir/IrLocalEscape.h"

#include "compiler/ir/src/optimizer/ssa/SsaLocals.h"
#include "primec/ir/ssa/SsaModule.h"

#include "../test_ir_pipeline_helpers.h"

#include "third_party/doctest.h"

#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.local_escape");

namespace {

using primec::IrFunction;
using primec::IrInstruction;
using primec::IrOpcode;

IrFunction makeFunction(std::vector<IrInstruction> instructions) {
  IrFunction function;
  function.name = "/f";
  function.instructions = std::move(instructions);
  return function;
}

std::vector<uint32_t> slots(std::initializer_list<uint32_t> values) {
  return std::vector<uint32_t>(values);
}

} // namespace

TEST_CASE("a function with only scalar local traffic pins nothing") {
  const auto info = primec::analyzeIrLocalEscape(makeFunction({
      {IrOpcode::PushI32, 1},
      {IrOpcode::StoreLocal, 0},
      {IrOpcode::LoadLocal, 0},
      {IrOpcode::StoreLocal, 3},
      {IrOpcode::LoadLocal, 3},
      {IrOpcode::ReturnI32, 0},
  }));
  CHECK(info.localCount == 4);
  CHECK(info.pinnedSlots.empty());
  CHECK(info.canPromoteAll());
  CHECK_FALSE(info.addressTaken);
  CHECK_FALSE(info.isPinned(0));
}

TEST_CASE("taking any local's address pins every slot of the frame") {
  const auto info = primec::analyzeIrLocalEscape(makeFunction({
      {IrOpcode::PushI32, 1},
      {IrOpcode::StoreLocal, 0},
      {IrOpcode::AddressOfLocal, 2},
      {IrOpcode::LoadIndirect, 0},
      {IrOpcode::StoreLocal, 4},
      {IrOpcode::ReturnVoid, 0},
  }));
  CHECK(info.localCount == 5);
  // Negative pointer offsets are legal, so slots below the addressed one are reachable too.
  CHECK(info.pinnedSlots == slots({0, 1, 2, 3, 4}));
  CHECK(info.addressTaken);
  CHECK(info.lowestAddressedSlot == 2);
  CHECK(info.isPinned(0));
  CHECK_FALSE(info.isPinned(5));
  CHECK_FALSE(info.canPromoteAll());
}

TEST_CASE("the lowest addressed slot is recorded across several address-of instructions") {
  const auto info = primec::analyzeIrLocalEscape(makeFunction({
      {IrOpcode::AddressOfLocal, 3},
      {IrOpcode::Pop, 0},
      {IrOpcode::AddressOfLocal, 1},
      {IrOpcode::Pop, 0},
      {IrOpcode::AddressOfLocal, 6},
      {IrOpcode::Pop, 0},
      {IrOpcode::ReturnVoid, 0},
  }));
  CHECK(info.lowestAddressedSlot == 1);
  CHECK(info.localCount == 7);
}

TEST_CASE("FileReadByte pins the local it writes even when no address is taken") {
  const auto info = primec::analyzeIrLocalEscape(makeFunction({
      {IrOpcode::PushI32, 0},
      {IrOpcode::StoreLocal, 0},
      {IrOpcode::LoadLocal, 0},
      {IrOpcode::FileReadByte, 2},
      {IrOpcode::StoreLocal, 1},
      {IrOpcode::LoadLocal, 2},
      {IrOpcode::FileReadByte, 2},
      {IrOpcode::ReturnVoid, 0},
  }));
  CHECK(info.localCount == 3);
  CHECK(info.pinnedSlots == slots({2}));
  CHECK_FALSE(info.addressTaken);
}

TEST_CASE("an empty function has no locals and nothing pinned") {
  const auto info = primec::analyzeIrLocalEscape(makeFunction({}));
  CHECK(info.localCount == 0);
  CHECK(info.pinnedSlots.empty());
  CHECK(info.canPromoteAll());
}

TEST_CASE("lowered scalar programs promote every local and address-taking programs pin") {
  struct Program {
    const char *name;
    const char *source;
    bool expectAddressTaken;
  };
  const std::vector<Program> programs = {
      {"scalar loop",
       R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  [i32 mut] index{0i32}
  repeat(5i32) {
    assign(total, plus(total, index))
    assign(index, plus(index, 1i32))
  }
  return(total)
}
)",
       false},
      {"struct field read",
       R"(
[struct]
Pair() {
  [i32] left{0i32}
  [i32] right{0i32}
}

[return<int>]
main() {
  [Pair] value{Pair{3i32, 9i32}}
  return(value.right)
}
)",
       true},
      {"explicit pointer",
       R"(
[return<int>]
main() {
  [i32] value{5i32}
  return(dereference(location(value)))
}
)",
       true},
  };
  for (const Program &program : programs) {
    CAPTURE(program.name);
    PreparedCompilePipelineIrForTesting prepared;
    std::string error;
    REQUIRE_MESSAGE(prepareIrThroughCompilePipeline(program.source, "/main", "vm", prepared, error),
                    error);
    bool sawAddressTaken = false;
    for (const IrFunction &function : prepared.ir.functions) {
      const auto info = primec::analyzeIrLocalEscape(function);
      sawAddressTaken = sawAddressTaken || info.addressTaken;
      // Pinned slots are always in range and sorted.
      uint32_t previous = 0;
      bool first = true;
      for (const uint32_t slot : info.pinnedSlots) {
        CHECK(slot < info.localCount);
        if (!first) {
          CHECK(slot > previous);
        }
        previous = slot;
        first = false;
      }
      if (!info.addressTaken) {
        CHECK(info.pinnedSlots.size() <= 1);
      }
    }
    CHECK(sawAddressTaken == program.expectAddressTaken);
  }
}

TEST_CASE("ssa per-slot escape analysis classifies address uses") {
  using primec::SsaBlock;
  using primec::SsaFunction;
  using primec::SsaInstruction;
  using primec::SsaInstructionKind;
  using primec::SsaNoValue;
  using primec::SsaTerminatorKind;
  using primec::SsaType;
  using primec::SsaValueId;
  using primec::ir_opt::ssaLocalEscape;

  const auto makeSsaFn = []() {
    SsaFunction fn;
    fn.name = "/f";
    fn.returnType = SsaType::Void;
    fn.blocks.resize(1);
    fn.blocks[0].terminator.kind = SsaTerminatorKind::RetVoid;
    return fn;
  };
  const auto emitOp = [](SsaFunction &fn,
                         uint32_t blockId,
                         IrOpcode op,
                         uint64_t imm,
                         std::vector<SsaValueId> operands,
                         SsaType resultType) -> SsaValueId {
    SsaBlock &block = fn.blocks[blockId];
    SsaValueId result = SsaNoValue;
    if (resultType != SsaType::Void) {
      result =
          fn.addValue(resultType, false, blockId, static_cast<uint32_t>(block.instructions.size()));
    }
    SsaInstruction inst;
    inst.kind = SsaInstructionKind::Op;
    inst.op = op;
    inst.imm = imm;
    inst.operands = std::move(operands);
    inst.result = result;
    block.instructions.push_back(std::move(inst));
    return result;
  };
  const auto emitCast = [](SsaFunction &fn, uint32_t blockId, SsaValueId operand, SsaType toType) {
    SsaBlock &block = fn.blocks[blockId];
    const SsaValueId result =
        fn.addValue(toType, false, blockId, static_cast<uint32_t>(block.instructions.size()));
    SsaInstruction inst;
    inst.kind = SsaInstructionKind::Cast;
    inst.operands = {operand};
    inst.result = result;
    block.instructions.push_back(std::move(inst));
    return result;
  };

  SUBCASE("comparison-only AddressOfLocal pins zero slots") {
    SsaFunction fn = makeSsaFn();
    const SsaValueId v0 = emitOp(fn, 0, IrOpcode::PushI32, 1, {}, SsaType::I32);
    emitOp(fn, 0, IrOpcode::StoreLocal, 0, {v0}, SsaType::Void);
    const SsaValueId v1 = emitOp(fn, 0, IrOpcode::PushI32, 2, {}, SsaType::I32);
    emitOp(fn, 0, IrOpcode::StoreLocal, 1, {v1}, SsaType::Void);
    const SsaValueId addr0 = emitOp(fn, 0, IrOpcode::AddressOfLocal, 0, {}, SsaType::Ptr);
    const SsaValueId addr1 = emitOp(fn, 0, IrOpcode::AddressOfLocal, 1, {}, SsaType::Ptr);
    const SsaValueId i64a = emitCast(fn, 0, addr0, SsaType::I64);
    const SsaValueId i64b = emitCast(fn, 0, addr1, SsaType::I64);
    emitOp(fn, 0, IrOpcode::CmpEqI64, 0, {i64a, i64b}, SsaType::Bool);
    const SsaValueId u64a = emitCast(fn, 0, addr0, SsaType::U64);
    const SsaValueId u64b = emitCast(fn, 0, addr1, SsaType::U64);
    emitOp(fn, 0, IrOpcode::CmpLtU64, 0, {u64a, u64b}, SsaType::Bool);

    const auto info = ssaLocalEscape(fn);
    CHECK(info.localCount == 2);
    CHECK(info.addressTaken);
    CHECK(info.lowestAddressedSlot == 0);
    CHECK(info.pinnedSlots.empty());
    CHECK(info.canPromoteAll());
  }

  SUBCASE("disjoint constant-offset accesses pin only touched slots") {
    SsaFunction fn = makeSsaFn();
    const SsaValueId init = emitOp(fn, 0, IrOpcode::PushI32, 0, {}, SsaType::I32);
    for (uint64_t slot = 0; slot < 4; ++slot) {
      emitOp(fn, 0, IrOpcode::StoreLocal, slot, {init}, SsaType::Void);
    }
    const SsaValueId addr1 = emitOp(fn, 0, IrOpcode::AddressOfLocal, 1, {}, SsaType::Ptr);
    const SsaValueId step =
        emitOp(fn, 0, IrOpcode::PushI64, primec::IrSlotBytes * 2, {}, SsaType::I64);
    const SsaValueId addr3 = emitOp(fn, 0, IrOpcode::AddI64, 0, {addr1, step}, SsaType::Ptr);
    emitOp(fn, 0, IrOpcode::LoadIndirect, 0, {addr3}, SsaType::I32);

    const SsaValueId back = emitOp(fn, 0, IrOpcode::PushI64, primec::IrSlotBytes, {}, SsaType::I64);
    const SsaValueId addr0 = emitOp(fn, 0, IrOpcode::SubI64, 0, {addr1, back}, SsaType::Ptr);
    emitOp(fn, 0, IrOpcode::StoreIndirect, 0, {addr0, init}, SsaType::I32);

    const auto info = ssaLocalEscape(fn);
    CHECK(info.localCount == 4);
    CHECK(info.addressTaken);
    CHECK(info.pinnedSlots == slots({0, 3}));
    CHECK(info.isPinned(0));
    CHECK_FALSE(info.isPinned(1));
    CHECK_FALSE(info.isPinned(2));
    CHECK(info.isPinned(3));
  }

  SUBCASE("escaping into Call, Ret, StoreLocal, or StoreIndirect value pins all slots") {
    for (int mode = 0; mode < 4; ++mode) {
      CAPTURE(mode);
      SsaFunction fn = makeSsaFn();
      const SsaValueId init = emitOp(fn, 0, IrOpcode::PushI32, 0, {}, SsaType::I32);
      emitOp(fn, 0, IrOpcode::StoreLocal, 0, {init}, SsaType::Void);
      emitOp(fn, 0, IrOpcode::StoreLocal, 1, {init}, SsaType::Void);
      const SsaValueId addr = emitOp(fn, 0, IrOpcode::AddressOfLocal, 0, {}, SsaType::Ptr);
      if (mode == 0) {
        emitOp(fn, 0, IrOpcode::CallVoid, 0, {addr}, SsaType::Void);
      } else if (mode == 1) {
        fn.returnType = SsaType::I64;
        fn.blocks[0].terminator.kind = SsaTerminatorKind::Ret;
        fn.blocks[0].terminator.value = emitCast(fn, 0, addr, SsaType::I64);
      } else if (mode == 2) {
        emitOp(fn, 0, IrOpcode::StoreLocal, 2, {addr}, SsaType::Void);
      } else {
        const SsaValueId dst = emitOp(fn, 0, IrOpcode::AddressOfLocal, 1, {}, SsaType::Ptr);
        emitOp(fn, 0, IrOpcode::StoreIndirect, 0, {dst, addr}, SsaType::Ptr);
      }
      const auto info = ssaLocalEscape(fn);
      CHECK(info.addressTaken);
      CHECK(info.pinnedSlots.size() == info.localCount);
    }
  }

  SUBCASE("dynamic, negative, and out-of-range offsets pin all slots") {
    for (int mode = 0; mode < 3; ++mode) {
      CAPTURE(mode);
      SsaFunction fn = makeSsaFn();
      const SsaValueId init = emitOp(fn, 0, IrOpcode::PushI32, 0, {}, SsaType::I32);
      emitOp(fn, 0, IrOpcode::StoreLocal, 0, {init}, SsaType::Void);
      emitOp(fn, 0, IrOpcode::StoreLocal, 1, {init}, SsaType::Void);
      const SsaValueId addr = emitOp(fn, 0, IrOpcode::AddressOfLocal, 0, {}, SsaType::Ptr);
      SsaValueId delta = SsaNoValue;
      if (mode == 0) {
        delta = emitOp(fn, 0, IrOpcode::LoadLocal, 1, {}, SsaType::I64);
      } else if (mode == 1) {
        delta = emitOp(fn,
                       0,
                       IrOpcode::PushI64,
                       static_cast<uint64_t>(-static_cast<int64_t>(primec::IrSlotBytes)),
                       {},
                       SsaType::I64);
      } else {
        delta = emitOp(fn, 0, IrOpcode::PushI64, primec::IrSlotBytes * 5, {}, SsaType::I64);
      }
      const SsaValueId derived = emitOp(fn, 0, IrOpcode::AddI64, 0, {addr, delta}, SsaType::Ptr);
      emitOp(fn, 0, IrOpcode::LoadIndirect, 0, {derived}, SsaType::I32);

      const auto info = ssaLocalEscape(fn);
      CHECK(info.pinnedSlots == slots({0, 1}));
    }
  }

  SUBCASE("AddressOfLocalBytes stays conservative") {
    SsaFunction fn = makeSsaFn();
    const SsaValueId init = emitOp(fn, 0, IrOpcode::PushI32, 0, {}, SsaType::I32);
    emitOp(fn, 0, IrOpcode::StoreLocal, 0, {init}, SsaType::Void);
    emitOp(fn, 0, IrOpcode::StoreLocal, 1, {init}, SsaType::Void);
    emitOp(fn, 0, IrOpcode::AddressOfLocalBytes, 0, {}, SsaType::Ptr);
    const auto info = ssaLocalEscape(fn);
    CHECK(info.addressTaken);
    CHECK(info.pinnedSlots == slots({0, 1}));
  }

  SUBCASE("cyclic block-parameter address flow terminates cleanly") {
    // Invariant cycle: param carries the exact same offset back to block 1.
    {
      SsaFunction fn = makeSsaFn();
      fn.blocks.resize(2);
      const SsaValueId init = emitOp(fn, 0, IrOpcode::PushI32, 0, {}, SsaType::I32);
      emitOp(fn, 0, IrOpcode::StoreLocal, 0, {init}, SsaType::Void);
      emitOp(fn, 0, IrOpcode::StoreLocal, 1, {init}, SsaType::Void);
      const SsaValueId addr1 = emitOp(fn, 0, IrOpcode::AddressOfLocal, 1, {}, SsaType::Ptr);
      fn.blocks[0].terminator.kind = SsaTerminatorKind::Br;
      fn.blocks[0].terminator.onTrue = {1, {addr1}};

      const SsaValueId loopPtr = fn.addValue(SsaType::Ptr, true, 1, 0);
      fn.blocks[1].params.push_back(loopPtr);
      emitOp(fn, 1, IrOpcode::LoadIndirect, 0, {loopPtr}, SsaType::I32);
      fn.blocks[1].terminator.kind = SsaTerminatorKind::Br;
      fn.blocks[1].terminator.onTrue = {1, {loopPtr}};

      const auto info = ssaLocalEscape(fn);
      CHECK(info.localCount == 2);
      CHECK(info.pinnedSlots == slots({1}));
    }
    // Varying-offset cycle: adding a non-zero constant around the loop falls back to pinning all.
    {
      SsaFunction fn = makeSsaFn();
      fn.blocks.resize(2);
      const SsaValueId init = emitOp(fn, 0, IrOpcode::PushI32, 0, {}, SsaType::I32);
      emitOp(fn, 0, IrOpcode::StoreLocal, 0, {init}, SsaType::Void);
      emitOp(fn, 0, IrOpcode::StoreLocal, 1, {init}, SsaType::Void);
      const SsaValueId addr0 = emitOp(fn, 0, IrOpcode::AddressOfLocal, 0, {}, SsaType::Ptr);
      fn.blocks[0].terminator.kind = SsaTerminatorKind::Br;
      fn.blocks[0].terminator.onTrue = {1, {addr0}};

      const SsaValueId loopPtr = fn.addValue(SsaType::Ptr, true, 1, 0);
      fn.blocks[1].params.push_back(loopPtr);
      const SsaValueId step =
          emitOp(fn, 1, IrOpcode::PushI64, primec::IrSlotBytes, {}, SsaType::I64);
      const SsaValueId nextPtr = emitOp(fn, 1, IrOpcode::AddI64, 0, {loopPtr, step}, SsaType::Ptr);
      emitOp(fn, 1, IrOpcode::LoadIndirect, 0, {loopPtr}, SsaType::I32);
      fn.blocks[1].terminator.kind = SsaTerminatorKind::Br;
      fn.blocks[1].terminator.onTrue = {1, {nextPtr}};

      const auto info = ssaLocalEscape(fn);
      CHECK(info.pinnedSlots == slots({0, 1}));
    }
  }
}
