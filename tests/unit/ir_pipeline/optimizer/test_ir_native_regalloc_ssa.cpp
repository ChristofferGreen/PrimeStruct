#include "primec/ir/IrOptimizer.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "tests/support/NativeEmitterPromotion.h"
#include "tests/support/NativeEmitterRegAlloc.h"
#include "tests/support/NativeEmitterRegAllocSsa.h"

#include "test_ir_random_programs.h"
#include "test_ir_runtime_programs.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.native_regalloc_ssa");

// The register allocation plan built from an SsaFunction must describe the same allocation as the plan built from the
// PSIR the SSA came from: every instruction that emits code reads and writes values with the same kind of home (a
// constant, a register or a slot, a float register), the same compares fuse into their branches, and the function
// needs the same number of spill slots.

namespace {

using primec::IrFunction;
using primec::IrModule;
using primec::IrOpcode;
using primec::native_emitter::RegAllocFunctionPlan;
using primec::native_emitter::RegAllocLocation;
using primec::native_emitter::RegAllocLocationKind;

// What kind of home a value has: a constant, a general register or a slot (which of the two depends on how long
// the live ranges are, and the SSA form has no Dup, Pop or promoted-local positions to stretch them), a float
// register, or none.
std::string homeKind(const RegAllocLocation &location) {
  switch (location.kind) {
  case RegAllocLocationKind::None:
    return "none";
  case RegAllocLocationKind::Imm:
    return "imm" + std::to_string(location.imm);
  case RegAllocLocationKind::Reg:
  case RegAllocLocationKind::Slot:
    return "home";
  case RegAllocLocationKind::Xmm:
    return "xmm";
  case RegAllocLocationKind::Vec:
  case RegAllocLocationKind::VecSlot:
    return "vec";
  }
  return "?";
}

// One line per instruction that emits code: its opcode, whether a branch absorbed it, and the homes it reads and writes.
std::vector<std::string> describe(const RegAllocFunctionPlan &plan, const IrFunction &opStream) {
  std::vector<std::string> lines;
  for (const primec::native_emitter::RegAllocBlock &block : plan.blocks) {
    for (const primec::native_emitter::RegAllocInstruction &instruction : block.instructions) {
      if (instruction.folded) {
        continue;
      }
      const IrOpcode op = opStream.instructions[instruction.irIndex].op;
      if (op == IrOpcode::Jump) {
        continue; // a fall through has no jump in one form and may have it in the other
      }
      std::string line =
          std::to_string(static_cast<int>(op)) + (instruction.fusedIntoBranch ? "f" : "");
      line += " uses";
      for (const uint32_t use : instruction.uses) {
        line += " " + homeKind(plan.locations[use]);
      }
      line += " defs";
      for (const uint32_t def : instruction.defs) {
        line += " " + homeKind(plan.locations[def]);
      }
      lines.push_back(line);
    }
  }
  return lines;
}

struct Counts {
  size_t compared = 0;
  size_t spilled = 0;
  size_t unsupported = 0;
};

// Plans every function of `module` both ways over `pool` and compares them.
void comparePlans(const IrModule &module,
                  const std::vector<uint8_t> &pool,
                  const std::string &label,
                  Counts &counts) {
  primec::SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(module, ssa, error), label, ": ", error);
  REQUIRE(ssa.functions.size() == module.functions.size());
  for (size_t index = 0; index < module.functions.size(); ++index) {
    const IrFunction &function = module.functions[index];
    if (function.isImport || function.instructions.empty()) {
      continue;
    }
    RegAllocFunctionPlan fromPsir;
    std::string psirError;
    if (!primec::native_emitter::planNativeRegisterAllocation(
            module, index, pool, fromPsir, psirError)) {
      continue; // the PSIR form does not build, so nothing to compare with
    }
    primec::native_emitter::RegAllocSsaPlan fromSsa;
    std::string ssaError;
    if (!primec::native_emitter::planNativeRegisterAllocationFromSsa(
            ssa.functions[index], pool, fromSsa, ssaError)) {
      ++counts.unsupported;
      CHECK_MESSAGE(ssaError.find("different arguments") != std::string::npos,
                    label,
                    " ",
                    function.name,
                    ": ",
                    ssaError);
      continue;
    }
    ++counts.compared;
    counts.spilled += fromSsa.plan.spillSlotCount;
    CHECK_MESSAGE(fromSsa.plan.spillSlotCount == fromPsir.spillSlotCount,
                  label,
                  " ",
                  function.name,
                  ": spill slots");
    const std::vector<std::string> expected = describe(fromPsir, function);
    const std::vector<std::string> actual = describe(fromSsa.plan, fromSsa.opStream);
    if (actual != expected) {
      size_t at = 0;
      while (at < actual.size() && at < expected.size() && actual[at] == expected[at]) {
        ++at;
      }
      FAIL_CHECK(label << " " << function.name << ": line " << at << " of " << expected.size()
                       << " (PSIR) / " << actual.size() << " (SSA) differs: PSIR `"
                       << (at < expected.size() ? expected[at] : "end") << "` SSA `"
                       << (at < actual.size() ? actual[at] : "end") << "`");
    }
  }
}

const std::vector<uint8_t> WidePool = primec::native_emitter::X64RegAllocPool;
// Two registers: most functions spill.
const std::vector<uint8_t> NarrowPool = {3, 6};

} // namespace

TEST_CASE("SSA register plans match the PSIR plans of the runtime programs") {
  std::vector<std::pair<std::string, IrModule>> modules;
  modules.emplace_back("calls", optimizer_test::callsProgram());
  modules.emplace_back("heap", optimizer_test::heapProgram());
  modules.emplace_back("heap_reuse", optimizer_test::heapReuseProgram());
  modules.emplace_back("fused_forms", optimizer_test::fusedFormsProgram());
  for (optimizer_test::FaultProgram &fault : optimizer_test::faultPrograms()) {
    modules.emplace_back("fault " + fault.name, std::move(fault.module));
  }
  Counts counts;
  for (const auto &entry : modules) {
    comparePlans(entry.second, WidePool, entry.first, counts);
    comparePlans(entry.second, NarrowPool, entry.first + " narrow", counts);
  }
  CHECK(counts.compared > 0);
}

TEST_CASE("SSA register plans match the PSIR plans of random programs") {
  Counts counts;
  for (uint64_t seed = 0; seed < 300; ++seed) {
    const IrModule module = optimizer_test::makeModule(seed);
    comparePlans(module, WidePool, "seed " + std::to_string(seed), counts);
    comparePlans(module, NarrowPool, "seed " + std::to_string(seed) + " narrow", counts);
  }
  CHECK(counts.compared > 0);
  CHECK(counts.spilled > 0);
}

TEST_CASE("SSA register plans match the PSIR plans of optimized random programs") {
  Counts counts;
  for (const uint8_t level : {1, 3}) {
    primec::OptimizationOptions options;
    options.level = level;
    for (uint64_t seed = 400; seed < 500; ++seed) {
      IrModule module = optimizer_test::makeModule(seed);
      primec::IrOptimizationReport report;
      std::string error;
      REQUIRE(
          primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error));
      comparePlans(module,
                   WidePool,
                   "level " + std::to_string(level) + " seed " + std::to_string(seed),
                   counts);
    }
  }
  CHECK(counts.compared > 0);
}

TEST_CASE("cross-block SSA value in a multi-block loop splits and coalesces") {
  // Block 0 (entry/preheader): param p0, v1 = p0 + 1 (cross-block value), br block 1(p0)
  // Block 1 (header): param i, cond = i > 0, condbr cond, block 2, block 3
  // Block 2 (body): next = i - v1, br block 1(next)
  // Block 3 (exit): ret v1
  primec::SsaFunction fn;
  fn.name = "loop_cross_block";
  fn.parameterTypes = {primec::SsaType::I32};
  fn.returnType = primec::SsaType::I32;

  auto addValue = [&](primec::SsaType type, bool isParam, primec::SsaBlockId block, uint32_t idx) {
    const primec::SsaValueId id = static_cast<primec::SsaValueId>(fn.values.size());
    fn.values.push_back({type, isParam, block, idx});
    return id;
  };
  auto pushI32 = [&](primec::SsaBlock &b, primec::SsaBlockId bid, int32_t val) {
    const uint32_t idx = static_cast<uint32_t>(b.instructions.size());
    const primec::SsaValueId res = addValue(primec::SsaType::I32, false, bid, idx);
    primec::SsaInstruction inst;
    inst.op = IrOpcode::PushI32;
    inst.imm = static_cast<uint64_t>(static_cast<uint32_t>(val));
    inst.result = res;
    b.instructions.push_back(std::move(inst));
    return res;
  };

  fn.blocks.resize(4);
  const auto p0 = addValue(primec::SsaType::I32, true, 0, 0);
  fn.blocks[0].params = {p0};
  const auto c1 = pushI32(fn.blocks[0], 0, 1);
  const auto v1 = addValue(primec::SsaType::I32, false, 0, 1);
  fn.blocks[0].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {p0, c1}, v1});
  fn.blocks[0].terminator = {
      primec::SsaTerminatorKind::Br, primec::SsaNoValue, {1, {p0}}, {}, 0, 0};

  const auto iVal = addValue(primec::SsaType::I32, true, 1, 0);
  fn.blocks[1].params = {iVal};
  const auto c0 = pushI32(fn.blocks[1], 1, 0);
  const auto cond = addValue(primec::SsaType::Bool, false, 1, 1);
  fn.blocks[1].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::CmpGtI32, 0, 0, false, {iVal, c0}, cond});
  fn.blocks[1].terminator = {primec::SsaTerminatorKind::CondBr, cond, {2, {}}, {3, {}}, 0, 0};

  const auto next = addValue(primec::SsaType::I32, false, 2, 0);
  fn.blocks[2].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::SubI32, 0, 0, false, {iVal, v1}, next});
  fn.blocks[2].terminator = {
      primec::SsaTerminatorKind::Br, primec::SsaNoValue, {1, {next}}, {}, 0, 0};

  fn.blocks[3].terminator = {primec::SsaTerminatorKind::Ret, v1, {}, {}, 0, 0};

  primec::native_emitter::RegAllocSsaPlan planned;
  std::string error;
  REQUIRE_MESSAGE(
      primec::native_emitter::planNativeRegisterAllocationFromSsa(fn, WidePool, planned, error),
      error);

  const uint32_t v1Plan = planned.valueOf[v1];
  REQUIRE(v1Plan < planned.plan.locations.size());
  const RegAllocLocation &v1Loc = planned.plan.locations[v1Plan];
  REQUIRE(v1Loc.kind == RegAllocLocationKind::Reg);

  // Every non-defining block (1, 2, 3) should have a split local value coalesced into v1's register
  // and receiving an edge move from each predecessor.
  for (size_t b = 1; b <= 3; ++b) {
    bool foundSameReg = false;
    for (const uint32_t val : planned.plan.blocks[b].values) {
      if (val != v1Plan && planned.plan.locations[val].kind == RegAllocLocationKind::Reg &&
          planned.plan.locations[val].reg == v1Loc.reg) {
        foundSameReg = true;
      }
    }
    CHECK_MESSAGE(foundSameReg, "block ", b, " is missing a split value for v1");
  }

  // Edge 2 -> 1 (back-edge) must carry a move for v1 into block 1's split value.
  bool foundBackEdgeMove = false;
  for (const auto &edge : planned.plan.blocks[2].edges) {
    if (edge.successorBlock == 1) {
      for (const auto &move : edge.moves) {
        if (planned.plan.locations[move.source].kind == RegAllocLocationKind::Reg &&
            planned.plan.locations[move.source].reg == v1Loc.reg &&
            planned.plan.locations[move.destination].kind == RegAllocLocationKind::Reg &&
            planned.plan.locations[move.destination].reg == v1Loc.reg) {
          foundBackEdgeMove = true;
        }
      }
    }
  }
  CHECK(foundBackEdgeMove);

  // The use of v1 in block 2 (SubI32) must use block 2's split value, not v1Plan.
  const auto &subInst = planned.plan.blocks[2].instructions[0];
  REQUIRE(subInst.uses.size() == 2);
  CHECK(subInst.uses[1] != v1Plan);
  CHECK(planned.plan.locations[subInst.uses[1]].kind == RegAllocLocationKind::Reg);
  CHECK(planned.plan.locations[subInst.uses[1]].reg == v1Loc.reg);
}

TEST_CASE("cross-block SSA value live across a Call in a non-defining block is reported") {
  // Block 0: param p0, v1 = p0 + 1, br block 1
  // Block 1: call foo(), ret v1
  primec::SsaFunction fn;
  fn.name = "call_cross_block";
  fn.parameterTypes = {primec::SsaType::I32};
  fn.returnType = primec::SsaType::I32;

  auto addValue = [&](primec::SsaType type, bool isParam, primec::SsaBlockId block, uint32_t idx) {
    const primec::SsaValueId id = static_cast<primec::SsaValueId>(fn.values.size());
    fn.values.push_back({type, isParam, block, idx});
    return id;
  };

  fn.blocks.resize(2);
  const auto p0 = addValue(primec::SsaType::I32, true, 0, 0);
  fn.blocks[0].params = {p0};
  const auto c1 = addValue(primec::SsaType::I32, false, 0, 0);
  fn.blocks[0].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, c1});
  const auto v1 = addValue(primec::SsaType::I32, false, 0, 1);
  fn.blocks[0].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {p0, c1}, v1});
  fn.blocks[0].terminator = {primec::SsaTerminatorKind::Br, primec::SsaNoValue, {1, {}}, {}, 0, 0};

  fn.blocks[1].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::CallVoid, 0, 0, false, {}, primec::SsaNoValue});
  fn.blocks[1].terminator = {primec::SsaTerminatorKind::Ret, v1, {}, {}, 0, 0};

  primec::native_emitter::RegAllocSsaPlan planned;
  std::string error;
  REQUIRE_MESSAGE(
      primec::native_emitter::planNativeRegisterAllocationFromSsa(fn, WidePool, planned, error),
      error);

  const uint32_t v1Plan = planned.valueOf[v1];
  const RegAllocLocation &v1Loc = planned.plan.locations[v1Plan];
  REQUIRE(v1Loc.kind == RegAllocLocationKind::Reg);

  // Block 1's instruction 0 is CallVoid. v1's split value must be reported live across it!
  const size_t callIrIndex = planned.plan.blocks[1].instructions[0].irIndex;
  const std::vector<uint8_t> live =
      primec::native_emitter::regAllocRegistersLiveAcross(planned.plan, 1, callIrIndex);
  CHECK(std::find(live.begin(), live.end(), v1Loc.reg) != live.end());
}

TEST_CASE("cross-block SSA value read in a lower-numbered plan block splits cleanly") {
  // Block 0: br block 2
  // Block 1 (lower index than block 2!): ret v1
  // Block 2 (higher index): v1 = p0 + 1, br block 1
  primec::SsaFunction fn;
  fn.name = "non_rpo_cross_block";
  fn.parameterTypes = {primec::SsaType::I32};
  fn.returnType = primec::SsaType::I32;

  auto addValue = [&](primec::SsaType type, bool isParam, primec::SsaBlockId block, uint32_t idx) {
    const primec::SsaValueId id = static_cast<primec::SsaValueId>(fn.values.size());
    fn.values.push_back({type, isParam, block, idx});
    return id;
  };

  fn.blocks.resize(3);
  const auto p0 = addValue(primec::SsaType::I32, true, 0, 0);
  fn.blocks[0].params = {p0};
  fn.blocks[0].terminator = {primec::SsaTerminatorKind::Br, primec::SsaNoValue, {2, {}}, {}, 0, 0};

  const auto c1 = addValue(primec::SsaType::I32, false, 2, 0);
  fn.blocks[2].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 1, 0, false, {}, c1});
  const auto v1 = addValue(primec::SsaType::I32, false, 2, 1);
  fn.blocks[2].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::AddI32, 0, 0, false, {p0, c1}, v1});
  fn.blocks[2].terminator = {primec::SsaTerminatorKind::Br, primec::SsaNoValue, {1, {}}, {}, 0, 0};

  fn.blocks[1].terminator = {primec::SsaTerminatorKind::Ret, v1, {}, {}, 0, 0};

  primec::native_emitter::RegAllocSsaPlan planned;
  std::string error;
  REQUIRE_MESSAGE(
      primec::native_emitter::planNativeRegisterAllocationFromSsa(fn, WidePool, planned, error),
      error);

  const uint32_t v1Plan = planned.valueOf[v1];
  const RegAllocLocation &v1Loc = planned.plan.locations[v1Plan];
  REQUIRE(v1Loc.kind == RegAllocLocationKind::Reg);

  // Block 1's Ret must use block 1's split value, not v1Plan.
  const auto &retInst = planned.plan.blocks[1].instructions[0];
  REQUIRE(retInst.uses.size() == 1);
  CHECK(retInst.uses[0] != v1Plan);
  CHECK(planned.plan.locations[retInst.uses[0]].kind == RegAllocLocationKind::Reg);
  CHECK(planned.plan.locations[retInst.uses[0]].reg == v1Loc.reg);

  // Block 2 -> 1 edge must carry a move for v1.
  bool foundMove = false;
  for (const auto &edge : planned.plan.blocks[2].edges) {
    if (edge.successorBlock == 1) {
      for (const auto &move : edge.moves) {
        if (move.source == v1Plan && move.destination == retInst.uses[0]) {
          foundMove = true;
        }
      }
    }
  }
  CHECK(foundMove);
}

TEST_CASE("cross-block folded PushI32 constant stays Imm with no edge moves") {
  // Block 0: c = PushI32 42, br block 1
  // Block 1: ret c
  primec::SsaFunction fn;
  fn.name = "const_cross_block";
  fn.parameterTypes = {};
  fn.returnType = primec::SsaType::I32;

  auto addValue = [&](primec::SsaType type, bool isParam, primec::SsaBlockId block, uint32_t idx) {
    const primec::SsaValueId id = static_cast<primec::SsaValueId>(fn.values.size());
    fn.values.push_back({type, isParam, block, idx});
    return id;
  };

  fn.blocks.resize(2);
  const auto c = addValue(primec::SsaType::I32, false, 0, 0);
  fn.blocks[0].instructions.push_back(
      {primec::SsaInstructionKind::Op, IrOpcode::PushI32, 42, 0, false, {}, c});
  fn.blocks[0].terminator = {primec::SsaTerminatorKind::Br, primec::SsaNoValue, {1, {}}, {}, 0, 0};

  fn.blocks[1].terminator = {primec::SsaTerminatorKind::Ret, c, {}, {}, 0, 0};

  primec::native_emitter::RegAllocSsaPlan planned;
  std::string error;
  REQUIRE_MESSAGE(
      primec::native_emitter::planNativeRegisterAllocationFromSsa(fn, WidePool, planned, error),
      error);

  const uint32_t cPlan = planned.valueOf[c];
  CHECK(planned.plan.locations[cPlan].kind == RegAllocLocationKind::Imm);
  CHECK(planned.plan.locations[cPlan].imm == 42);
  CHECK(planned.plan.blocks[0].edges.size() == 1);
  CHECK(planned.plan.blocks[0].edges[0].moves.empty());
  CHECK(planned.plan.blocks[1].instructions[0].uses[0] == cPlan);
}
