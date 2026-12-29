#include "primec/ir/IrOptimizer.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/runtime/VmHeapCore.h"
#include "tests/support/TestScratch.h"
#include "tests/support/VmKernelSelection.h"

#include "test_ir_optimizer_helpers.h"
#include "test_ir_random_programs.h"
#include "test_ir_runtime_programs.h"
#include "test_ir_vm_run.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.vm_fast_kernel");

// The VM has two execution kernels: the step kernel that debug sessions share,
// and a flat loop for plain runs of modules that pass the shared CFG analysis.
// They must agree on everything observable: result, printed output, and the
// fault message. Every test runs a module on both and compares.

namespace {

using optimizer_test::Outcome;

struct BothKernels {
  Outcome step;
  Outcome fast;
};

BothKernels runBoth(const primec::IrModule &module,
                    const std::vector<std::string_view> &args = {}) {
  BothKernels both;
  primec::testing::setVmFastKernelEnabled(false);
  both.step = optimizer_test::run(module, args);
  primec::testing::setVmFastKernelEnabled(true);
  both.fast = optimizer_test::run(module, args);
  return both;
}

void expectSame(const primec::IrModule &module,
                const std::string &name,
                const std::vector<std::string_view> &args = {}) {
  const BothKernels both = runBoth(module, args);
  INFO(name);
  CHECK(both.fast == both.step);
}

} // namespace

TEST_CASE("the flat loop accepts valid programs and the step kernel keeps the rest") {
  using optimizer_test::moduleOf;
  CHECK(primec::testing::vmFastKernelAccepts(
      moduleOf(optimizer_test::assemble({"PushI32 1", "ReturnI32"}))));
  CHECK(primec::testing::vmFastKernelAccepts(optimizer_test::callsProgram()));
  CHECK(primec::testing::vmFastKernelAccepts(optimizer_test::heapProgram()));

  // Underflow, a return that leaves an operand behind, an entry that takes
  // arguments, and an out-of-range jump are all left to the step kernel.
  CHECK_FALSE(primec::testing::vmFastKernelAccepts(
      moduleOf(optimizer_test::assemble({"AddI64", "ReturnVoid"}))));
  CHECK_FALSE(primec::testing::vmFastKernelAccepts(
      moduleOf(optimizer_test::assemble({"PushI32 1", "PushI32 2", "ReturnI32"}))));
  CHECK_FALSE(
      primec::testing::vmFastKernelAccepts(moduleOf(optimizer_test::assemble({"ReturnVoid"}), 1)));
  CHECK_FALSE(primec::testing::vmFastKernelAccepts(
      moduleOf(optimizer_test::assemble({"Jump 9", "ReturnVoid"}))));
}

TEST_CASE("both kernels agree on random programs, optimized or not") {
  for (uint64_t seed = 0; seed < 300; ++seed) {
    const primec::IrModule module = optimizer_test::makeModule(seed + 77000);
    REQUIRE(primec::testing::vmFastKernelAccepts(module));
    expectSame(module, "seed " + std::to_string(seed));

    primec::IrModule optimized = module;
    primec::OptimizationOptions options;
    options.level = 2;
    primec::IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeIrModule(optimized, options, primec::IrValidationTarget::Vm, report, error),
        error);
    expectSame(optimized, "optimized seed " + std::to_string(seed));
  }
}

TEST_CASE("both kernels agree on calls, recursion, heap and indirect addressing") {
  expectSame(optimizer_test::callsProgram(), "calls");
  expectSame(optimizer_test::heapProgram(), "heap");
  expectSame(optimizer_test::heapReuseProgram(), "heap reuse");
}

TEST_CASE("the VM heap reuses freed slots under new generations") {
  primec::VmHeapCore heap;
  std::string error;
  uint64_t a = 0;
  uint64_t b = 0;
  uint64_t c = 0;
  REQUIRE(heap.allocate(2, a, error));
  CHECK(a == primec::VmHeapCore::Tag);
  REQUIRE(heap.release(a, error));
  REQUIRE(heap.allocate(2, b, error));
  // Same slots, next generation: the old address no longer names them.
  CHECK(b == (primec::VmHeapCore::Tag | (uint64_t{1} << 48)));
  CHECK(heap.slotAt(a) == nullptr);
  REQUIRE(heap.slotAt(b) != nullptr);
  CHECK_FALSE(heap.release(a, error));
  CHECK(error == "invalid heap free address in IR: " + std::to_string(a));

  // Adjacent free runs merge, the best fit is taken, and a free run at the end is extended.
  primec::VmHeapCore runs;
  uint64_t x = 0;
  uint64_t y = 0;
  uint64_t z = 0;
  REQUIRE(runs.allocate(3, x, error));
  REQUIRE(runs.allocate(2, y, error));
  REQUIRE(runs.allocate(1, z, error));
  REQUIRE(runs.release(x, error));
  REQUIRE(runs.release(y, error));
  REQUIRE(runs.allocate(4, c, error));
  CHECK((c & primec::VmHeapCore::OffsetMask) == 0); // in the merged run of 5
  REQUIRE(runs.release(z, error));
  REQUIRE(runs.allocate(4, c, error));
  CHECK((c & primec::VmHeapCore::OffsetMask) == 4 * primec::VmHeapCore::SlotBytes);
  CHECK(runs.slots.size() == 8); // the free tail (slots 4 and 5) grew by two

  // A vector growing by doubling and dropped, a thousand times over, keeps reusing its slots.
  primec::VmHeapCore churn;
  for (int round = 0; round < 1000; ++round) {
    uint64_t vector = 0;
    for (uint64_t size = 1; size <= 64; size *= 2) {
      uint64_t grown = 0;
      REQUIRE(churn.reallocate(vector, size, grown, error));
      vector = grown;
    }
    REQUIRE(churn.release(vector, error));
  }
  CHECK(churn.slots.size() < 256);

  // The C++ backends paste the same code into generated programs.
  CHECK(std::string_view(primec::VmHeapCoreSource).find("class VmHeapCore {") == 0);
}

TEST_CASE("both kernels agree on strings, arguments and files") {
  const std::filesystem::path file = primec::testing::testScratchPath("vm_fast_kernel/io.txt");
  const std::vector<std::string_view> args = {"program", "first", "se cond"};
  const primec::IrModule module = optimizer_test::ioProgram(file.string());
  primec::testing::setVmFastKernelEnabled(false);
  const Outcome step = optimizer_test::run(module, args);
  primec::testing::setVmFastKernelEnabled(true);
  const Outcome fast = optimizer_test::run(module, args);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  REQUIRE(step.ok);
  CHECK(fast == step);
  CHECK(fast.output.find("first") != std::string::npos);
}

TEST_CASE("both kernels report the same fault for every runtime fault") {
  for (const optimizer_test::FaultProgram &fault : optimizer_test::faultPrograms()) {
    CAPTURE(fault.name);
    const BothKernels both = runBoth(fault.module, {"program"});
    CHECK_FALSE(both.step.ok);
    CHECK(both.fast == both.step);
  }
}

TEST_CASE("faults the flat loop owns match the step kernel") {
  using optimizer_test::moduleOf;
  struct Case {
    const char *name;
    std::vector<const char *> code;
  };
  const std::vector<Case> cases = {
      // Falling off the end and jumping to the end are both a missing return.
      {"fall_off_end", {"PushI32 1", "Pop"}},
      {"jump_to_end", {"Jump 1"}},
      {"empty_function", {}},
      {"divide_min_by_minus_one",
       {"PushI64 9223372036854775808", "PushI64 18446744073709551615", "DivI64", "ReturnI64"}},
      {"float_conversion", {"PushF64 4611686018427387904", "ConvertF64ToI32", "ReturnI32"}},
  };
  for (const Case &testCase : cases) {
    CAPTURE(testCase.name);
    std::vector<primec::IrInstruction> code;
    for (const char *line : testCase.code) {
      code.push_back(optimizer_test::assembleOne(line));
    }
    const primec::IrModule module = moduleOf(std::move(code));
    expectSame(module, testCase.name);
  }
}

TEST_CASE("modules the flat loop does not take still run, with the step kernel's faults") {
  using optimizer_test::moduleOf;
  // Underflow: the step kernel reports it at run time.
  expectSame(moduleOf(optimizer_test::assemble({"AddI64", "ReturnVoid"})), "underflow");
  // A return that leaves an operand behind is fine for the step kernel.
  expectSame(moduleOf(optimizer_test::assemble({"PushI32 1", "PushI32 2", "ReturnI32"})),
             "leftover");
  // An entry function that takes an argument underflows on its first use.
  expectSame(moduleOf(optimizer_test::assemble({"StoreLocal 0", "PushI32 0", "ReturnI32"}), 1),
             "entry argument");
}

TEST_CASE("deep recursion grows the operand stack and locals") {
  using primec::IrOpcode;
  // sum(n) = n == 0 ? 0 : n + sum(n - 1); each frame keeps one local and one
  // pending operand, so a depth of 3000 forces both arenas to grow.
  primec::IrModule module;
  module.entryIndex = 0;
  module.functions.push_back(optimizer_test::functionOf(
      "/main",
      optimizer_test::assemble(
          {"PushI32 3000", "Call 1", "PrintI32 1", "PushI32 0", "ReturnI32"})));
  module.functions.push_back(optimizer_test::functionOf("/sum",
                                                        optimizer_test::assemble({"StoreLocal 0",
                                                                                  "LoadLocal 0",
                                                                                  "JumpIfZero 12",
                                                                                  "LoadLocal 0",
                                                                                  "LoadLocal 0",
                                                                                  "PushI32 1",
                                                                                  "SubI32",
                                                                                  "Call 1",
                                                                                  "AddI32",
                                                                                  "ReturnI32",
                                                                                  "PushI32 0",
                                                                                  "ReturnI32",
                                                                                  "PushI32 0",
                                                                                  "ReturnI32"}),
                                                        1));
  const BothKernels both = runBoth(module);
  REQUIRE(both.step.ok);
  CHECK(both.fast == both.step);
  CHECK(both.fast.output == "4501500\n");
}

namespace {

// `LoadLocal; Push; Cmp; JumpIfZero` where a branch lands on the Push: the
// sequence must not be fused because two paths reach its middle.
primec::IrModule jumpIntoSequenceModule(uint64_t selector) {
  primec::IrModule module = optimizer_test::moduleOf(optimizer_test::assemble(
      {"PushI32 0",   "StoreLocal 2",  "PushI32 5",   "StoreLocal 0", "PushI32 -2",  "StoreLocal 1",
       "LoadLocal 2", "JumpIfZero 10", "LoadLocal 0", "Jump 11",      "LoadLocal 1", "PushI32 3",
       "CmpLtI32",    "JumpIfZero 17", "PushI32 111", "PrintI32 1",   "Jump 19",     "PushI32 222",
       "PrintI32 1",  "PushI32 0",     "ReturnI32"}));
  module.functions[0].instructions[0].imm = selector;
  module.functions[0].metadata.effectMask = primec::EffectIoOut;
  return module;
}

} // namespace

TEST_CASE("fused instruction forms agree with the step kernel over edge-case operands") {
  const primec::IrModule module = optimizer_test::fusedFormsProgram();
  REQUIRE(primec::testing::vmFastKernelAccepts(module));
  const BothKernels both = runBoth(module);
  REQUIRE(both.step.ok);
  CHECK(both.fast == both.step);
  CHECK(both.fast.output.size() > 10000);
}

TEST_CASE("fusion never spans a jump target") {
  for (const uint64_t selector : {0u, 1u}) {
    CAPTURE(selector);
    const primec::IrModule module = jumpIntoSequenceModule(selector);
    REQUIRE(primec::testing::vmFastKernelAccepts(module));
    const BothKernels both = runBoth(module);
    REQUIRE(both.step.ok);
    CHECK(both.fast == both.step);
    CHECK(both.fast.output == (selector == 0 ? "111\n" : "222\n"));
  }
}

TEST_CASE("fused string byte loads match the step kernel, including their faults") {
  using optimizer_test::assembleOne;
  using optimizer_test::moduleOf;
  for (const char *position : {"0", "1", "2", "3", "18446744073709551615"}) {
    for (const char *stringIndex : {"0", "5"}) {
      CAPTURE(position);
      CAPTURE(stringIndex);
      // LoadLocal; LoadStringByte; StoreLocal and LoadLocal; LoadStringByte.
      for (const bool store : {true, false}) {
        std::vector<std::string> lines = {std::string("PushI64 ") + position,
                                          "StoreLocal 0",
                                          "LoadLocal 0",
                                          std::string("LoadStringByte ") + stringIndex};
        if (store) {
          lines.insert(lines.end(), {"StoreLocal 1", "LoadLocal 1"});
        }
        lines.push_back("ReturnI32");
        std::vector<primec::IrInstruction> code;
        for (const std::string &line : lines) {
          code.push_back(assembleOne(line.c_str()));
        }
        primec::IrModule module = moduleOf(std::move(code));
        module.stringTable = {"abc"};
        REQUIRE(primec::testing::vmFastKernelAccepts(module));
        expectSame(module, store ? "store form" : "push form");
      }
    }
  }
}

TEST_CASE("byte-region loads and stores match the step kernel, including their faults") {
  using optimizer_test::assembleOne;
  using optimizer_test::moduleOf;
  // Region A (20 bytes) in local 0 and region B (5 bytes, in A's last granule) in local 1.
  const std::vector<std::string> prologue = {"PushI32 20",
                                             "HeapAllocBytes",
                                             "StoreLocal 0",
                                             "PushI32 5",
                                             "HeapAllocBytes",
                                             "StoreLocal 1",
                                             "LoadLocal 0",
                                             "PushI32 3",
                                             "AddI64",
                                             "PushI32 300",
                                             "StoreU8",
                                             "Pop",
                                             "LoadLocal 1",
                                             "PushI32 4",
                                             "AddI64",
                                             "PushI32 7",
                                             "StoreU8",
                                             "Pop"};
  const std::vector<std::pair<const char *, std::vector<std::string>>> tails = {
      {"both bytes",
       {"LoadLocal 0",
        "PushI32 3",
        "AddI64",
        "LoadU8",
        "LoadLocal 1",
        "PushI32 4",
        "AddI64",
        "LoadU8",
        "AddI32",
        "ReturnI32"}},
      {"one past A", {"LoadLocal 0", "PushI32 20", "AddI64", "LoadU8", "ReturnI32"}},
      {"one past B", {"LoadLocal 1", "PushI32 5", "AddI64", "PushI32 1", "StoreU8", "ReturnI32"}},
      {"freed B", {"LoadLocal 1", "HeapFree", "LoadLocal 1", "LoadU8", "ReturnI32"}},
      {"u8 local",
       {"AddressOfLocal 2",
        "PushI32 513",
        "StoreU8",
        "Pop",
        "AddressOfLocal 2",
        "LoadU8",
        "ReturnI32"}},
      {"unaligned local", {"AddressOfLocal 2", "PushI32 1", "AddI64", "LoadU8", "ReturnI32"}},
      {"slot region", {"PushI32 1", "HeapAlloc", "LoadU8", "ReturnI32"}},
  };
  for (const auto &[name, tail] : tails) {
    std::vector<primec::IrInstruction> code;
    for (const std::string &line : prologue) {
      code.push_back(assembleOne(line.c_str()));
    }
    for (const std::string &line : tail) {
      code.push_back(assembleOne(line.c_str()));
    }
    const primec::IrModule module = moduleOf(std::move(code));
    REQUIRE(primec::testing::vmFastKernelAccepts(module));
    const BothKernels both = runBoth(module);
    INFO(name);
    CHECK(both.fast == both.step);
    const std::string kind = name;
    CHECK(both.step.ok == (kind == "both bytes" || kind == "u8 local" || kind == "slot region"));
  }
}

TEST_CASE("a trap ends the run with its code from any frame on both kernels") {
  using optimizer_test::assemble;
  using optimizer_test::moduleOf;
  // In main with an operand left on the stack.
  const primec::IrModule direct = moduleOf(assemble({"PushI32 9", "Trap 3"}));
  REQUIRE(primec::testing::vmFastKernelAccepts(direct));
  const BothKernels inMain = runBoth(direct);
  CHECK(inMain.fast == inMain.step);
  CHECK(inMain.step.ok);
  CHECK(inMain.step.result == 3);
  // Two frames down, after printing, with the callers' code never reached.
  primec::IrModule nested = moduleOf(assemble({"PushI32 1", "PrintI32 1", "Call 1", "ReturnI32"}));
  primec::IrFunction middle;
  middle.name = "/middle";
  middle.instructions = assemble({"CallVoid 2", "PushI32 7", "ReturnI32"});
  primec::IrFunction fails;
  fails.name = "/fails";
  fails.instructions = assemble({"PushI32 2", "PrintI32 1", "Trap 4"});
  nested.functions.push_back(std::move(middle));
  nested.functions.push_back(std::move(fails));
  REQUIRE(primec::testing::vmFastKernelAccepts(nested));
  const BothKernels deep = runBoth(nested);
  CHECK(deep.fast == deep.step);
  CHECK(deep.step.ok);
  CHECK(deep.step.result == 4);
  CHECK(deep.step.output == "1\n2\n");
}

TEST_CASE("fused sext forms match the step kernel over wrapping operands") {
  using optimizer_test::assembleOne;
  using optimizer_test::moduleOf;
  const std::vector<const char *> values = {
      "0", "1", "2147483647", "2147483648", "4294967295", "4294967296", "18446744073709551615"};
  struct Form {
    const char *name;
    std::vector<std::string> body; // uses locals 0 and 1; leaves one value
  };
  const std::vector<Form> forms = {
      {"add_imm", {"LoadLocal 0", "PushI32 1", "AddI32", "SextI32"}},
      {"sub_imm", {"LoadLocal 0", "PushI32 1", "SubI32", "SextI32"}},
      {"mul_imm", {"LoadLocal 0", "PushI32 65537", "MulI32", "SextI32"}},
      {"add_local", {"LoadLocal 0", "LoadLocal 1", "AddI32", "SextI32"}},
      {"sub_local", {"LoadLocal 0", "LoadLocal 1", "SubI32", "SextI32"}},
      {"mul_local", {"LoadLocal 0", "LoadLocal 1", "MulI32", "SextI32"}},
      {"add_imm_store",
       {"LoadLocal 0", "PushI32 1", "AddI32", "SextI32", "StoreLocal 2", "LoadLocal 2"}},
      {"sub_imm_store",
       {"LoadLocal 0", "PushI32 1", "SubI32", "SextI32", "StoreLocal 2", "LoadLocal 2"}},
  };
  for (const Form &form : forms) {
    for (const char *first : values) {
      for (const char *second : values) {
        CAPTURE(form.name);
        CAPTURE(first);
        CAPTURE(second);
        std::vector<std::string> lines = {std::string("PushI64 ") + first,
                                          "StoreLocal 0",
                                          std::string("PushI64 ") + second,
                                          "StoreLocal 1"};
        lines.insert(lines.end(), form.body.begin(), form.body.end());
        lines.push_back("PrintI64 1");
        lines.push_back("PushI32 0");
        lines.push_back("ReturnI32");
        std::vector<primec::IrInstruction> code;
        for (const std::string &line : lines) {
          code.push_back(assembleOne(line.c_str()));
        }
        primec::IrModule module = moduleOf(std::move(code));
        module.functions[0].metadata.effectMask = primec::EffectIoOut;
        REQUIRE(primec::testing::vmFastKernelAccepts(module));
        const BothKernels both = runBoth(module);
        REQUIRE(both.step.ok);
        CHECK(both.fast == both.step);
      }
    }
  }
}

namespace {

// A chain of `local == c` tests (the shape `if (x == a) ... else if (x == b) ...` lowers to),
// which the flat loop turns into one table lookup when it has three or more tests. Each hit
// prints 100 + its position; a miss prints 999. When local 1 is zero the program enters the
// chain at its second test, which must keep working after the rewrite.
primec::IrModule
compareChainModule(const std::vector<int64_t> &constants, int64_t value, bool enterAtSecond) {
  std::vector<std::string> lines = {"PushI64 " + std::to_string(value),
                                    "StoreLocal 0",
                                    std::string("PushI64 ") + (enterAtSecond ? "0" : "1"),
                                    "StoreLocal 1"};
  const size_t testsStart = lines.size() + 2;
  constexpr size_t TestLength = 7; // LoadLocal, Push, CmpEq, JumpIfZero, Push, Print, Jump
  const size_t missStart = testsStart + constants.size() * TestLength;
  const size_t end = missStart + 3;
  lines.push_back("LoadLocal 1");
  lines.push_back("JumpIfZero " + std::to_string(testsStart + TestLength));
  for (size_t k = 0; k < constants.size(); ++k) {
    const size_t next = testsStart + (k + 1) * TestLength;
    lines.push_back("LoadLocal 0");
    lines.push_back("PushI64 " + std::to_string(constants[k]));
    lines.push_back("CmpEqI64");
    lines.push_back("JumpIfZero " + std::to_string(next));
    lines.push_back("PushI32 " + std::to_string(100 + k));
    lines.push_back("PrintI32 1");
    lines.push_back("Jump " + std::to_string(end));
  }
  lines.push_back("PushI32 999");
  lines.push_back("PrintI32 1");
  lines.push_back("Jump " + std::to_string(end));
  lines.push_back("PushI32 0");
  lines.push_back("ReturnI32");
  std::vector<primec::IrInstruction> code;
  for (const std::string &line : lines) {
    code.push_back(optimizer_test::assembleOne(line));
  }
  primec::IrModule module = optimizer_test::moduleOf(std::move(code));
  module.functions[0].metadata.effectMask = primec::EffectIoOut;
  return module;
}

} // namespace

TEST_CASE("compare chains looked up in a table agree with the step kernel") {
  const std::vector<std::vector<int64_t>> chains = {
      {3, 7, 3, 12, 5},                 // a repeated constant: the first test wins
      {-2, -1, 0, 1},                   // negative constants
      {65, 66, 67, 68, 69, 70, 71, 72}, // a long chain
      {10, 300},                        // too short for a table
      {10, 300, 1000},                  // constants too far apart for a table
  };
  const std::vector<int64_t> probes = {
      -3,        -2,       -1, 0,  1,  2,  3,   4,   5,   7,    10,
      12,        13,       64, 65, 72, 73, 255, 256, 300, 1000, static_cast<int64_t>(1) << 40,
      INT64_MIN, INT64_MAX};
  for (const std::vector<int64_t> &chain : chains) {
    for (const int64_t probe : probes) {
      for (const bool enterAtSecond : {false, true}) {
        CAPTURE(chain.size());
        CAPTURE(chain.front());
        CAPTURE(probe);
        CAPTURE(enterAtSecond);
        const primec::IrModule module = compareChainModule(chain, probe, enterAtSecond);
        REQUIRE(primec::testing::vmFastKernelAccepts(module));
        const BothKernels both = runBoth(module);
        REQUIRE(both.step.ok);
        CHECK(both.fast == both.step);
      }
    }
  }
}

TEST_CASE("three-address store forms match the step kernel over edge-case operands") {
  using optimizer_test::assembleOne;
  using optimizer_test::moduleOf;
  struct Form {
    const char *name;
    std::vector<std::string> body; // reads locals 0 and 1, writes local 2
    bool floats;
  };
  const std::vector<Form> forms = {
      {"add_local_store", {"LoadLocal 0", "LoadLocal 1", "AddI64", "StoreLocal 2"}, false},
      {"sub_local_store", {"LoadLocal 0", "LoadLocal 1", "SubI64", "StoreLocal 2"}, false},
      {"mul_local_store", {"LoadLocal 0", "LoadLocal 1", "MulI64", "StoreLocal 2"}, false},
      {"add_i32_local_store", {"LoadLocal 0", "LoadLocal 1", "AddI32", "StoreLocal 2"}, false},
      {"add_local_sext_store",
       {"LoadLocal 0", "LoadLocal 1", "AddI32", "SextI32", "StoreLocal 2"},
       false},
      {"sub_local_sext_store",
       {"LoadLocal 0", "LoadLocal 1", "SubI32", "SextI32", "StoreLocal 2"},
       false},
      {"mul_local_sext_store",
       {"LoadLocal 0", "LoadLocal 1", "MulI32", "SextI32", "StoreLocal 2"},
       false},
      {"add_store",
       {"PushI64 3", "LoadLocal 0", "LoadLocal 1", "MulI64", "AddI64", "StoreLocal 2"},
       false},
      {"sub_store",
       {"PushI64 3", "LoadLocal 0", "LoadLocal 1", "MulI64", "SubI64", "StoreLocal 2"},
       false},
      {"mul_sext_store",
       {"PushI64 3", "LoadLocal 0", "LoadLocal 1", "AddI64", "MulI32", "SextI32", "StoreLocal 2"},
       false},
      {"add_local_store_f64", {"LoadLocal 0", "LoadLocal 1", "AddF64", "StoreLocal 2"}, true},
      {"sub_local_store_f64", {"LoadLocal 0", "LoadLocal 1", "SubF64", "StoreLocal 2"}, true},
      {"mul_local_store_f64", {"LoadLocal 0", "LoadLocal 1", "MulF64", "StoreLocal 2"}, true},
      {"div_local_store_f64", {"LoadLocal 0", "LoadLocal 1", "DivF64", "StoreLocal 2"}, true},
      {"add_imm_store_f64",
       {"LoadLocal 0", "PushF64 0x4008000000000000", "AddF64", "StoreLocal 2"},
       true},
      {"div_imm_store_f64",
       {"LoadLocal 0", "PushF64 0x4008000000000000", "DivF64", "StoreLocal 2"},
       true},
      {"sub_store_f64",
       {"PushF64 0x3ff8000000000000",
        "LoadLocal 0",
        "LoadLocal 1",
        "MulF64",
        "SubF64",
        "StoreLocal 2"},
       true},
      {"div_store_f64",
       {"PushF64 0x3ff8000000000000",
        "LoadLocal 0",
        "LoadLocal 1",
        "AddF64",
        "DivF64",
        "StoreLocal 2"},
       true},
      {"neg_store_f64", {"LoadLocal 0", "NegF64", "StoreLocal 2"}, true},
  };
  const std::vector<const char *> integers = {
      "0", "1", "-1", "2147483647", "2147483648", "4294967295", "9223372036854775807"};
  const std::vector<const char *> floats = {"0x0",
                                            "0x8000000000000000",
                                            "0x3ff0000000000000",
                                            "0xc000000000000000",
                                            "0x7ff0000000000000",
                                            "0x7ff8000000000000",
                                            "0x0000000000000001"};
  for (const Form &form : forms) {
    const std::vector<const char *> &values = form.floats ? floats : integers;
    for (const char *first : values) {
      for (const char *second : values) {
        CAPTURE(form.name);
        CAPTURE(first);
        CAPTURE(second);
        const std::string push = form.floats ? "PushF64 " : "PushI64 ";
        std::vector<std::string> lines = {
            push + first, "StoreLocal 0", push + second, "StoreLocal 1"};
        lines.insert(lines.end(), form.body.begin(), form.body.end());
        lines.insert(lines.end(), {"LoadLocal 2", "PrintI64 1", "PushI32 0", "ReturnI32"});
        std::vector<primec::IrInstruction> code;
        for (const std::string &line : lines) {
          code.push_back(assembleOne(line));
        }
        primec::IrModule module = moduleOf(std::move(code));
        module.functions[0].metadata.effectMask = primec::EffectIoOut;
        REQUIRE(primec::testing::vmFastKernelAccepts(module));
        const BothKernels both = runBoth(module);
        REQUIRE(both.step.ok);
        CHECK(both.fast == both.step);
      }
    }
  }
}

TEST_CASE("store-then-compare branches match the step kernel") {
  using optimizer_test::assembleOne;
  using optimizer_test::moduleOf;
  // StoreLocal a; LoadLocal a; Push c; Cmp; JumpIfZero: the stored value is the one tested.
  const std::vector<const char *> comparisons = {
      "CmpEqI64", "CmpNeI64", "CmpLtI64", "CmpLeI64", "CmpGtI64", "CmpGeI64", "CmpLtI32"};
  const std::vector<const char *> values = {"-5", "-1", "0", "1", "2", "3", "9223372036854775807"};
  for (const char *comparison : comparisons) {
    for (const char *value : values) {
      CAPTURE(comparison);
      CAPTURE(value);
      const std::vector<std::string> lines = {std::string("PushI64 ") + value,
                                              "StoreLocal 0",
                                              "LoadLocal 0",
                                              "PushI64 2",
                                              comparison,
                                              "JumpIfZero 9",
                                              "PushI32 1",
                                              "PrintI32 1",
                                              "Jump 11",
                                              "PushI32 0",
                                              "PrintI32 1",
                                              "LoadLocal 0",
                                              "PrintI64 1",
                                              "PushI32 0",
                                              "ReturnI32"};
      std::vector<primec::IrInstruction> code;
      for (const std::string &line : lines) {
        code.push_back(assembleOne(line));
      }
      primec::IrModule module = moduleOf(std::move(code));
      module.functions[0].metadata.effectMask = primec::EffectIoOut;
      REQUIRE(primec::testing::vmFastKernelAccepts(module));
      const BothKernels both = runBoth(module);
      REQUIRE(both.step.ok);
      CHECK(both.fast == both.step);
    }
  }
}

namespace {

struct SinkChunks {
  std::vector<std::pair<int, std::string>> chunks;
};

void recordChunk(int fd, std::string_view chunk, void *userData) {
  static_cast<SinkChunks *>(userData)->chunks.emplace_back(fd, std::string(chunk));
}

} // namespace

TEST_CASE("the output sink receives stdout and stderr bytes in program order on both kernels") {
  using primec::IrInstruction;
  using primec::IrOpcode;
  primec::IrModule module = optimizer_test::moduleOf({});
  module.stringTable = {"text"};
  module.functions[0].instructions = {
      {IrOpcode::PushI32, 7},
      {IrOpcode::PrintI32, primec::encodePrintFlags(true, false)},
      {IrOpcode::PushI32, 8},
      {IrOpcode::PrintI32, primec::encodePrintFlags(false, true)},
      {IrOpcode::PrintString,
       primec::encodePrintStringImm(0, primec::encodePrintFlags(true, true))},
      {IrOpcode::PushI32, 1}, // file handle 1 is stdout
      {IrOpcode::FileWriteNewline, 0},
      {IrOpcode::Pop, 0},
      {IrOpcode::PushI32, 2}, // file handle 2 is stderr
      {IrOpcode::FileWriteString, 0},
      {IrOpcode::Pop, 0},
      {IrOpcode::PushI32, 0},
      {IrOpcode::ReturnI32, 0},
  };
  module.functions[0].metadata.effectMask = primec::EffectIoOut | primec::EffectIoErr;
  for (const bool fast : {false, true}) {
    CAPTURE(fast);
    primec::testing::setVmFastKernelEnabled(fast);
    SinkChunks sink;
    primec::Vm vm;
    vm.setOutputSink({&recordChunk, &sink});
    uint64_t result = 99;
    std::string error;
    REQUIRE_MESSAGE(vm.execute(module, result, error), error);
    CHECK(result == 0);
    const std::vector<std::pair<int, std::string>> expected = {
        {1, "7\n"}, {2, "8"}, {2, "text\n"}, {1, "\n"}, {2, "text"}};
    CHECK(sink.chunks == expected);

    // Clearing the sink restores the process streams: nothing more reaches the old sink.
    vm.clearOutputSink();
    SinkChunks after;
    vm.setOutputSink({&recordChunk, &after});
    vm.clearOutputSink();
    uint64_t again = 0;
    REQUIRE(
        vm.execute(optimizer_test::moduleOf(optimizer_test::assemble({"PushI32 3", "ReturnI32"})),
                   again,
                   error));
    CHECK(after.chunks.empty());
    CHECK(again == 3);
  }
  primec::testing::setVmFastKernelEnabled(true);
}

namespace {

// /main calls through an address; /double (index 1) takes one parameter and /nine (index 2) none.
primec::IrModule indirectCallModule(std::vector<primec::IrInstruction> mainCode) {
  using optimizer_test::assemble;
  using optimizer_test::functionOf;
  primec::IrModule module;
  module.entryIndex = 0;
  module.functions.push_back(functionOf("/main", std::move(mainCode)));
  module.functions.push_back(functionOf(
      "/double", assemble({"StoreLocal 0", "LoadLocal 0", "LoadLocal 0", "AddI32", "ReturnI32"}), 1));
  module.functions.push_back(functionOf("/nine", assemble({"PushI32 9", "ReturnI32"})));
  return module;
}

} // namespace

TEST_CASE("the flat loop runs calls through function addresses as the step kernel does") {
  using optimizer_test::assemble;
  // The value below the call survives: 100 + double(5), then a call with no parameters.
  const primec::IrModule value = indirectCallModule(assemble({"PushI32 100",
                                                              "FunctionAddress 1",
                                                              "PushI32 5",
                                                              "CallIndirect 1",
                                                              "AddI32",
                                                              "PrintI32 1",
                                                              "FunctionAddress 2",
                                                              "CallIndirect 0",
                                                              "ReturnI32"}));
  REQUIRE(primec::testing::vmFastKernelAccepts(value));
  const BothKernels both = runBoth(value);
  REQUIRE_MESSAGE(both.step.ok, both.step.error);
  CHECK(both.fast == both.step);
  CHECK(both.fast.output == "110\n");
  CHECK(both.fast.result == 9);
}

TEST_CASE("the flat loop faults on a bad function address as the step kernel does") {
  using optimizer_test::assemble;
  const std::vector<std::pair<std::vector<primec::IrInstruction>, std::string>> cases = {
      {assemble({"PushI64 0", "PushI32 5", "CallIndirect 1", "ReturnI32"}),
       "indirect call through a null function address"},
      {assemble({"PushI64 4", "PushI32 5", "CallIndirect 1", "ReturnI32"}),
       "indirect call through an invalid function address"},
      {assemble({"FunctionAddress 1", "PushI32 5", "PushI32 6", "CallIndirect 2", "ReturnI32"}),
       "indirect call passes 2 parameters to /double, which takes 1"},
      // The function calls itself through its own address until the call stack is full.
      {assemble({"FunctionAddress 0", "CallIndirect 0", "ReturnI32"}), "VM call stack overflow"}};
  for (const auto &[code, message] : cases) {
    CAPTURE(message);
    const primec::IrModule module = indirectCallModule(code);
    REQUIRE(primec::testing::vmFastKernelAccepts(module));
    const BothKernels both = runBoth(module);
    CHECK_FALSE(both.step.ok);
    CHECK(both.step.error == message);
    CHECK(both.fast == both.step);
  }
}

TEST_CASE("a local only FileReadByte names still gets a frame slot in both kernels") {
  using optimizer_test::assemble;
  // The handle is not a file, so the read reports an error code and leaves the local alone. The local is named by
  // nothing but the FileReadByte, which must still size the frame.
  const primec::IrModule module =
      optimizer_test::moduleOf(assemble({"PushI32 -1", "FileReadByte 3", "ReturnI32"}));
  const BothKernels both = runBoth(module);
  INFO(both.step.error);
  CHECK(both.step.ok);
  CHECK(both.step.result != 0);
  CHECK(both.fast == both.step);
}

namespace {

Outcome runSsaDirect(const primec::SsaModule &ssa,
                     const primec::IrModule &psir,
                     const std::vector<std::string_view> &args = {}) {
  Outcome out;
  std::string output;
  struct SinkState {
    std::string *text = nullptr;
  } sinkState{&output};
  const auto write = [](int, std::string_view chunk, void *userData) {
    static_cast<SinkState *>(userData)->text->append(chunk);
  };
  primec::Vm vm;
  vm.setOutputSink({write, &sinkState});
  primec::testing::setVmFastKernelEnabled(true);
  out.ok = vm.executeSsa(ssa, psir, out.result, out.error, args, primec::VmHostFunctions{});
  out.output = std::move(output);
  return out;
}

void checkDirectSsaParity(const primec::IrModule &module,
                          const std::vector<std::string_view> &args = {}) {
  primec::SsaModule ssa;
  std::string error;
  REQUIRE_MESSAGE(primec::convertPsirToSsa(module, ssa, error), error);

  primec::IrModule roundtripped;
  REQUIRE_MESSAGE(primec::convertSsaToPsir(ssa, roundtripped, error), error);

  const BothKernels ref = runBoth(roundtripped, args);
  const Outcome direct = runSsaDirect(ssa, roundtripped, args);
  INFO(ref.fast.error);
  INFO(direct.error);
  CHECK(direct == ref.fast);
  CHECK(direct == ref.step);
}

} // namespace

TEST_CASE("direct SsaModule fast kernel matches SsaToPsir fast and step kernels") {
  using optimizer_test::assemble;
  using optimizer_test::functionOf;
  using optimizer_test::moduleOf;

  SUBCASE("loop with block-param swap cycle") {
    // Hand-built SSA module whose loop header swaps (a, b) -> (b, a + b) on the backedge
    // to exercise cycle-safe parallel edge copy breaking.
    primec::SsaModule ssa;
    ssa.entryIndex = 0;
    primec::SsaFunction fn;
    fn.name = "/main";
    fn.returnType = primec::SsaType::I32;

    fn.blocks.resize(3);
    // Block 0: entry -> br b1(a=0, b=1, i=0)
    const primec::SsaValueId c0 = fn.addValue(primec::SsaType::I32, false, 0, 0);
    const primec::SsaValueId c1 = fn.addValue(primec::SsaType::I32, false, 0, 1);
    const primec::SsaValueId c0b = fn.addValue(primec::SsaType::I32, false, 0, 2);
    fn.blocks[0].instructions = {
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 0, 0, false, {}, c0},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 1, 0, false, {}, c1},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 0, 0, false, {}, c0b},
    };
    fn.blocks[0].terminator.kind = primec::SsaTerminatorKind::Br;
    fn.blocks[0].terminator.onTrue = {1, {c0, c1, c0b}};

    // Block 1: header(a, b, i) -> if (i < 10) br b1(b, a + b, i + 1) else br b2(a)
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
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 10, 0, false, {}, ten},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 1, 0, false, {}, one},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::AddI32, 0, 0, false, {pA, pB}, sum},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::AddI32, 0, 0, false, {pI, one}, nextI},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::CmpLtI32, 0, 0, false, {pI, ten}, cond},
    };
    fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::CondBr;
    fn.blocks[1].terminator.value = cond;
    fn.blocks[1].terminator.onTrue = {1, {pB, sum, nextI}};
    fn.blocks[1].terminator.onFalse = {2, {pA}};

    // Block 2: exit(res) -> ret res
    const primec::SsaValueId pRes = fn.addValue(primec::SsaType::I32, true, 2, 0);
    fn.blocks[2].params = {pRes};
    fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
    fn.blocks[2].terminator.value = pRes;

    ssa.functions.push_back(std::move(fn));
    primec::IrModule psir;
    std::string error;
    REQUIRE_MESSAGE(primec::convertSsaToPsir(ssa, psir, error), error);

    const BothKernels ref = runBoth(psir);
    const Outcome direct = runSsaDirect(ssa, psir);
    REQUIRE_MESSAGE(direct.ok, direct.error);
    CHECK(direct.result == 55);
    CHECK(direct == ref.fast);
    CHECK(direct == ref.step);

    primec::IrModule psirEmpty;
    psirEmpty.entryIndex = 0;
    primec::IrFunction psirEmptyFn;
    primec::SsaToPsirOptions opts;
    opts.emptyStackBetweenBlocks = true;
    REQUIRE_MESSAGE(
        primec::convertSsaFunctionToPsir(ssa.functions[0], psirEmptyFn, error, opts, nullptr),
        error);
    psirEmpty.functions.push_back(std::move(psirEmptyFn));
    const BothKernels refEmpty = runBoth(psirEmpty);
    CHECK(refEmpty.fast == direct);
    CHECK(refEmpty.step == direct);
  }

  SUBCASE("explicit 2-cycle parallel edge copy (a, b) -> (b, a)") {
    primec::SsaModule ssa;
    ssa.entryIndex = 0;
    primec::SsaFunction fn;
    fn.name = "/main";
    fn.returnType = primec::SsaType::I32;

    fn.blocks.resize(3);
    const primec::SsaValueId a0 = fn.addValue(primec::SsaType::I32, false, 0, 0);
    const primec::SsaValueId b0 = fn.addValue(primec::SsaType::I32, false, 0, 1);
    const primec::SsaValueId n0 = fn.addValue(primec::SsaType::I32, false, 0, 2);
    fn.blocks[0].instructions = {
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 3, 0, false, {}, a0},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 7, 0, false, {}, b0},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 3, 0, false, {}, n0},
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
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 1, 0, false, {}, one},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::SubI32, 0, 0, false, {pN, one}, nextN},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::PushI32, 0, 0, false, {}, zero},
        {primec::SsaInstructionKind::Op, primec::IrOpcode::CmpGtI32, 0, 0, false, {pN, zero}, cond},
    };
    fn.blocks[1].terminator.kind = primec::SsaTerminatorKind::CondBr;
    fn.blocks[1].terminator.value = cond;
    fn.blocks[1].terminator.onTrue = {1, {pB, pA, nextN}}; // pure 2-cycle swap!
    fn.blocks[1].terminator.onFalse = {2, {pA}};

    const primec::SsaValueId pRes = fn.addValue(primec::SsaType::I32, true, 2, 0);
    fn.blocks[2].params = {pRes};
    fn.blocks[2].terminator.kind = primec::SsaTerminatorKind::Ret;
    fn.blocks[2].terminator.value = pRes;

    ssa.functions.push_back(std::move(fn));
    primec::IrModule psir;
    std::string error;
    REQUIRE_MESSAGE(primec::convertSsaToPsir(ssa, psir, error), error);

    const BothKernels ref = runBoth(psir);
    const Outcome direct = runSsaDirect(ssa, psir);
    REQUIRE_MESSAGE(direct.ok, direct.error);
    CHECK(direct.result == 7);
    CHECK(direct == ref.fast);
    CHECK(direct == ref.step);
  }

  SUBCASE("locals, AddressOfLocal, indirect load/store, and calls") {
    primec::IrModule module;
    module.entryIndex = 0;
    module.functions.push_back(functionOf("/main",
                                          assemble({
                                              "PushI32 10",
                                              "StoreLocal 0",
                                              "PushI32 20",
                                              "StoreLocal 1",
                                              "AddressOfLocal 0",
                                              "CallVoid 1",
                                              "LoadLocal 0",
                                              "LoadLocal 1",
                                              "AddI32",
                                              "ReturnI32",
                                          })));
    module.functions.push_back(functionOf("/bump",
                                          assemble({
                                              "StoreLocal 0",
                                              "LoadLocal 0",
                                              "LoadLocal 0",
                                              "LoadIndirect",
                                              "PushI32 5",
                                              "AddI32",
                                              "StoreIndirect",
                                              "Pop",
                                              "ReturnVoid",
                                          }),
                                          1));
    checkDirectSsaParity(module);
  }

  SUBCASE("indirect call and fault parity") {
    checkDirectSsaParity(indirectCallModule(assemble({
        "FunctionAddress 1",
        "PushI32 21",
        "CallIndirect 1",
        "ReturnI32",
    })));
    checkDirectSsaParity(indirectCallModule(assemble({
        "PushI64 0",
        "PushI32 5",
        "CallIndirect 1",
        "ReturnI32",
    })));
  }

  SUBCASE("trap and division-by-zero fault parity") {
    checkDirectSsaParity(moduleOf(assemble({"Trap 42", "PushI32 0", "ReturnI32"})));
    checkDirectSsaParity(moduleOf(assemble({"PushI32 10", "PushI32 0", "DivI32", "ReturnI32"})));
  }

  SUBCASE("flipped immediate comparison branch") {
    checkDirectSsaParity(moduleOf(assemble({
        "PushI32 5",
        "StoreLocal 0",
        "PushI32 3",
        "LoadLocal 0",
        "CmpLtI32",
        "JumpIfZero 8",
        "PushI32 11",
        "ReturnI32",
        "PushI32 22",
        "ReturnI32",
    })));
  }
}
