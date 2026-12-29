// The round trip over the IR test corpus: every module is converted to SSA, verified, printed twice (the text must be
// the same), converted back to PSIR, validated, and where the module terminates, run on the VM next to the original.
#include "primec/ir/IrCfg.h"
#include "primec/ir/IrOptimizer.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaPrinter.h"
#include "primec/ir/ssa/SsaRangeAnalysis.h"
#include "primec/ir/ssa/SsaStructure.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include "tests/unit/ir_pipeline/optimizer/test_ir_random_programs.h"
#include "tests/unit/ir_pipeline/optimizer/test_ir_runtime_programs.h"
#include "tests/unit/ir_pipeline/optimizer/test_ir_vm_run.h"
#include "tests/unit/ir_pipeline/test_ir_pipeline_helpers.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.corpus");

namespace {

using optimizer_test::Outcome;

struct Totals {
  size_t modules = 0;
  size_t functions = 0;
  size_t blocks = 0;
  size_t values = 0;
  size_t instructions = 0;
  size_t casts = 0;
  size_t runs = 0;
  size_t skipped = 0;
  size_t structured = 0;
  size_t emptyStack = 0;
  size_t emptyStackSkipped = 0;
  size_t argumentsBound = 0;
  size_t irreducible = 0;
  size_t obligations = 0;
  size_t obligationsProved = 0;
  std::chrono::steady_clock::duration rangeTime{};
  // The range analysis runs on every `rangeStride`-th module (the random cases sample, to keep the case short).
  size_t rangeStride = 1;

  void report(const char *label) const {
    std::fprintf(
        stderr,
        "ssa corpus %s: %zu modules, %zu functions, %zu blocks, %zu values, %zu "
        "instructions, %zu casts, "
        "%zu compared runs, %zu skipped, %zu functions structured, %zu irreducible, "
        "%zu with an empty stack between blocks, %zu skipped there, %zu with the arguments bound, "
        "%zu range obligations of which %zu proved in %lld ms\n",
        label,
        modules,
        functions,
        blocks,
        values,
        instructions,
        casts,
        runs,
        skipped,
        structured,
        irreducible,
        emptyStack,
        emptyStackSkipped,
        argumentsBound,
        obligations,
        obligationsProved,
        static_cast<long long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(rangeTime).count()));
  }
};

// The behavior two runs must share. The text of a fault names an instruction index, which the round trip changes, so a
// fault is compared by its presence.
bool sameBehavior(const Outcome &left, const Outcome &right) {
  return left.ok == right.ok && left.result == right.result && left.output == right.output &&
         left.error.empty() == right.error.empty();
}

// Converts, verifies and converts back; returns an empty string on success, otherwise what failed.
std::string roundTrip(const primec::IrModule &module, bool compareRuns, Totals &totals) {
  primec::SsaModule ssa;
  primec::SsaConversionStats stats;
  std::string error;
  if (!primec::convertPsirToSsa(module, ssa, error, &stats)) {
    return "conversion failed: " + error;
  }
  if (!primec::verifySsaModule(ssa, error)) {
    return "verifier: " + error;
  }
  // Every function the structure unit takes is written once, with branches that name the frames they leave.
  for (const primec::SsaFunction &function : ssa.functions) {
    if (function.isImport || function.blocks.empty()) {
      continue;
    }
    primec::SsaStructure structure;
    std::string structureError;
    if (!primec::buildSsaStructure(function, structure, structureError)) {
      if (structureError.find("irreducible") == std::string::npos) {
        return "structure of " + function.name + ": " + structureError;
      }
      ++totals.irreducible;
      continue;
    }
    if (!primec::verifySsaStructure(function, structure, structureError)) {
      return "structure of " + function.name + " does not verify: " + structureError;
    }
    ++totals.structured;
  }
  if (totals.modules % totals.rangeStride == 0) {
    // The range analysis ends on every function, gives the same facts twice, and proves some obligations.
    const auto rangeStart = std::chrono::steady_clock::now();
    const primec::SsaRangeFacts ranges = primec::analyzeSsaRanges(ssa);
    totals.rangeTime += std::chrono::steady_clock::now() - rangeStart;
    for (const primec::SsaFunctionRangeFacts &function : ranges.functions) {
      if (!function.converged) {
        return "the range analysis of " + ssa.functions[function.function].name +
               " did not converge";
      }
      for (const primec::SsaDischargeFact &fact : function.obligations) {
        ++totals.obligations;
        totals.obligationsProved += fact.status == primec::SsaDischarge::Proved ? 1 : 0;
      }
    }
    if (primec::formatSsaDischargeFacts(ssa, ranges) !=
        primec::formatSsaDischargeFacts(ssa, primec::analyzeSsaRanges(ssa))) {
      return "the range analysis gives different facts on a second run";
    }
  }
  const std::string text = primec::formatSsaModule(ssa);
  primec::SsaModule again;
  if (!primec::convertPsirToSsa(module, again, error) || primec::formatSsaModule(again) != text) {
    return "the text differs between two conversions";
  }
  primec::IrModule back;
  if (!primec::convertSsaToPsir(ssa, back, error)) {
    return "back conversion failed: " + error;
  }
  if (!primec::validateIrModule(back, primec::IrValidationTarget::Vm, error)) {
    return "the module converted back is invalid: " + error;
  }
  // The same functions with the operand stack empty between blocks: every block of the PSIR starts with an empty stack
  // (the entry with the arguments), the layout describes the blocks, and the module behaves as the original does.
  primec::IrModule emptied = back;
  bool emptiedAll = true;
  for (size_t index = 0; index < ssa.functions.size() && emptiedAll; ++index) {
    primec::SsaPsirLayout layout;
    primec::SsaToPsirOptions options;
    options.emptyStackBetweenBlocks = true;
    std::string emptyError;
    if (!primec::convertSsaFunctionToPsir(
            ssa.functions[index], emptied.functions[index], emptyError, options, &layout)) {
      if (emptyError.find("entry block has a predecessor") == std::string::npos) {
        return "empty-stack conversion failed: " + emptyError;
      }
      emptiedAll = false;
      ++totals.emptyStackSkipped;
      break;
    }
    const primec::IrFunction &function = emptied.functions[index];
    for (size_t block = 0; block < layout.blockStart.size(); ++block) {
      if (layout.blockStart[block] == primec::SsaPsirLayout::Absent) {
        continue;
      }
      if (layout.codeEnd[block] < layout.blockStart[block] ||
          layout.codeEnd[block] > function.instructions.size()) {
        return "the layout of " + function.name + " has a block whose code ends before it starts";
      }
    }
    if (!function.isImport && !function.instructions.empty()) {
      primec::IrCfg cfg;
      primec::IrCfgError cfgError;
      if (!primec::buildIrCfg(function, emptied, cfg, cfgError)) {
        return "the CFG of " + function.name + " with an empty stack does not build";
      }
      for (size_t block = 1; block < cfg.blocks.size(); ++block) {
        if (cfg.blocks[block].reachable && cfg.blocks[block].entryDepth != 0) {
          return "a block of " + function.name + " starts with a stack of depth " +
                 std::to_string(cfg.blocks[block].entryDepth);
        }
      }
    }
  }
  if (emptiedAll) {
    if (!primec::validateIrModule(emptied, primec::IrValidationTarget::Vm, error)) {
      return "the module with an empty stack is invalid: " + error;
    }
    ++totals.emptyStack;
  }
  // The arguments in the locals 0 to n-1, as wasm has them: the function begins with the stores that bind them, the
  // edges of every block are ranges after its code, and the module still behaves as the original does. A function whose
  // parameters are read by more than the prologue is reported, and the module is not run then.
  primec::IrModule bound = back;
  bool boundAll = true;
  for (size_t index = 0; index < ssa.functions.size() && boundAll; ++index) {
    primec::SsaPsirLayout layout;
    primec::SsaToPsirOptions options;
    options.emptyStackBetweenBlocks = true;
    options.argumentsInLocals = true;
    std::string boundError;
    if (!primec::convertSsaFunctionToPsir(
            ssa.functions[index], bound.functions[index], boundError, options, &layout)) {
      if (boundError.find("entry block has a predecessor") == std::string::npos &&
          boundError.find("read by something other than the store of the prologue") ==
              std::string::npos) {
        return "argument-binding conversion failed: " + boundError;
      }
      boundAll = false;
      break;
    }
    const primec::IrFunction &function = bound.functions[index];
    for (uint32_t position = 0; position < function.parameterCount; ++position) {
      const primec::IrInstruction &store = function.instructions[position];
      if (store.op != primec::IrOpcode::StoreLocal ||
          store.imm != function.parameterCount - 1 - position) {
        return "the prologue of " + function.name +
               " does not store the arguments to the locals 0 to n-1";
      }
    }
    for (size_t block = 0; block < layout.blockStart.size(); ++block) {
      if (layout.blockStart[block] == primec::SsaPsirLayout::Absent) {
        continue;
      }
      for (const auto &range :
           {std::make_pair(layout.trueEdgeBegin[block], layout.trueEdgeEnd[block]),
            std::make_pair(layout.falseEdgeBegin[block], layout.falseEdgeEnd[block])}) {
        if (range.first > range.second || range.second > function.instructions.size() ||
            (range.first != range.second && range.first < layout.codeEnd[block])) {
          return "the edge ranges of " + function.name + " are not after the code of a block";
        }
      }
    }
  }
  if (boundAll) {
    if (!primec::validateIrModule(bound, primec::IrValidationTarget::Vm, error)) {
      return "the module with bound arguments is invalid: " + error;
    }
    ++totals.argumentsBound;
  }
  if (compareRuns) {
    const Outcome before = optimizer_test::run(module);
    if (boundAll && !sameBehavior(before, optimizer_test::run(bound))) {
      return "behavior differs with the arguments bound to locals";
    }
    if (emptiedAll && !sameBehavior(before, optimizer_test::run(emptied))) {
      return "behavior differs with an empty stack between blocks";
    }
    const Outcome after = optimizer_test::run(back);
    ++totals.runs;
    if (!sameBehavior(before, after)) {
      return "behavior differs: original ok=" + std::to_string(before.ok) +
             " result=" + std::to_string(before.result) + " error=" + before.error +
             ", round trip ok=" + std::to_string(after.ok) +
             " result=" + std::to_string(after.result) + " error=" + after.error;
    }
  }
  ++totals.modules;
  totals.functions += stats.functions;
  totals.blocks += stats.blocks;
  totals.values += stats.values;
  totals.instructions += stats.instructions;
  totals.casts += stats.casts;
  return {};
}

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path);
  std::stringstream text;
  text << file.rdbuf();
  return text.str();
}

} // namespace

TEST_CASE("hand-written runtime programs round trip through SSA") {
  Totals totals;
  std::vector<std::pair<std::string, primec::IrModule>> modules;
  modules.emplace_back("calls", optimizer_test::callsProgram());
  modules.emplace_back("heap", optimizer_test::heapProgram());
  modules.emplace_back("heap_reuse", optimizer_test::heapReuseProgram());
  modules.emplace_back("fused_forms", optimizer_test::fusedFormsProgram());
  for (optimizer_test::FaultProgram &fault : optimizer_test::faultPrograms()) {
    modules.emplace_back("fault " + fault.name, std::move(fault.module));
  }
  for (const auto &entry : modules) {
    const std::string failure = roundTrip(entry.second, true, totals);
    CHECK_MESSAGE(failure.empty(), entry.first, ": ", failure);
  }
  totals.report("runtime programs");
  CHECK(totals.modules == modules.size());
}

TEST_CASE("seeded random programs round trip through SSA") {
  Totals totals;
  totals.rangeStride = 4;
  for (uint64_t seed = 0; seed < 300; ++seed) {
    const primec::IrModule module = optimizer_test::makeModule(seed);
    const std::string failure = roundTrip(module, true, totals);
    CHECK_MESSAGE(failure.empty(), "seed ", seed, ": ", failure);
  }
  totals.report("random programs");
  CHECK(totals.modules == 300);
}

TEST_CASE("optimized random programs round trip through SSA") {
  Totals totals;
  totals.rangeStride = 4;
  for (const uint8_t level : {1, 3}) {
    primec::OptimizationOptions options;
    options.level = level;
    for (uint64_t seed = 400; seed < 600; ++seed) {
      primec::IrModule module = optimizer_test::makeModule(seed);
      primec::IrOptimizationReport report;
      std::string error;
      REQUIRE(
          primec::optimizeIrModule(module, options, primec::IrValidationTarget::Vm, report, error));
      const std::string failure = roundTrip(module, true, totals);
      CHECK_MESSAGE(failure.empty(), "level ", int(level), " seed ", seed, ": ", failure);
    }
  }
  totals.report("optimized random programs");
  CHECK(totals.modules == 400);
}

TEST_CASE("compiled example programs round trip through SSA") {
  const std::filesystem::path root = PRIMESTRUCT_SOURCE_DIR;
  // The programs of the language tour; the ones that read arguments or draw are verified but not run.
  const std::vector<std::string> directories = {
      "examples/0.Concrete", "examples/1.Template", "examples/2.Inference", "examples/3.Surface"};
  const std::vector<std::string> notRun = {
      "argv.prime", "raytracer.prime", "gpu_compute.prime", "soa_ecs.prime"};
  Totals totals;
  for (const std::string &directory : directories) {
    std::vector<std::filesystem::path> files;
    for (const auto &entry : std::filesystem::directory_iterator(root / directory)) {
      if (entry.path().extension() == ".prime") {
        files.push_back(entry.path());
      }
    }
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path &file : files) {
      PreparedCompilePipelineIrForTesting prepared;
      std::string error;
      if (!prepareIrThroughCompilePipeline(readFile(file), "/main", "vm", prepared, error)) {
        ++totals
              .skipped; // a design sketch the compiler does not take, or a program for another back end
        continue;
      }
      bool run = true;
      for (const std::string &name : notRun) {
        run = run && file.filename() != name;
      }
      for (const primec::IrFunction &fn : prepared.ir.functions) {
        CHECK_MESSAGE(
            fn.hasTypedSignature, file.string(), ": ", fn.name, " missing typed metadata");
        CHECK_MESSAGE(fn.parameterTypes.size() == fn.parameterCount,
                      file.string(),
                      ": ",
                      fn.name,
                      " parameterTypes size mismatch");
      }
      const std::string failure = roundTrip(prepared.ir, run, totals);
      CHECK_MESSAGE(failure.empty(), file.string(), ": ", failure);
    }
  }
  totals.report("examples");
  CHECK(totals.modules >= 15);
}
