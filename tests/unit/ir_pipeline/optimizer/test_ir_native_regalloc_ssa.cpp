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
