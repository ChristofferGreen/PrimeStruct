#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrOptimizer.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/backend/ExternalTooling.h"
#include "primec/support/ProcessRunner.h"
#include "tests/support/TestScratch.h"

#include "test_ir_optimizer_helpers.h"
#include "test_ir_random_programs.h"
#include "test_ir_runtime_programs.h"
#include "test_ir_vm_run.h"

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.optexe");

// The optexe emitter turns IR into structured C++ that the host compiler
// optimizes. Every test here checks the same contract: the compiled program
// behaves exactly like the VM running the same module (output, exit code, and
// fault message), at the host optimization levels the test names. Compiling
// costs about a second per program, so the tests batch many cases into one
// module (one function per case, called from a driver) wherever the cases
// cannot fault.

namespace {

using optimizer_test::Outcome;

struct ProgramRun {
  bool built = false;
  int exitCode = -1;
  std::string out;
  std::string err;
  std::string buildError;
};

std::string readText(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

std::filesystem::path scratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("optexe/" + name);
  std::filesystem::create_directories(path.parent_path());
  return path;
}

// Emits, compiles at host level `hostLevel` and runs a module.
ProgramRun compileAndRun(const primec::IrModule &module,
                         const std::string &name,
                         int hostLevel,
                         const std::vector<std::string> &args = {}) {
  ProgramRun run;
  std::string source;
  if (!primec::IrToOptCppEmitter().emitSource(module, source, run.buildError)) {
    return run;
  }
  const std::filesystem::path cppPath = scratch(name + ".cpp");
  const std::filesystem::path binary = scratch(name + ".bin");
  std::ofstream(cppPath) << source;
  if (!primec::compileCppExecutableOptimized(
          primec::systemProcessRunner(), cppPath, binary, hostLevel)) {
    run.buildError = "host compiler failed on " + cppPath.string();
    return run;
  }
  run.built = true;
  const std::filesystem::path outPath = scratch(name + ".stdout");
  const std::filesystem::path errPath = scratch(name + ".stderr");
  std::string command = "'" + binary.string() + "'";
  for (const std::string &arg : args) {
    command += " '" + arg + "'";
  }
  const int status = std::system(
      (command + " > '" + outPath.string() + "' 2> '" + errPath.string() + "'").c_str());
#if defined(__unix__) || defined(__APPLE__)
  run.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  run.exitCode = status;
#endif
  run.out = readText(outPath);
  run.err = readText(errPath);
  return run;
}

// Checks that the compiled program matches the VM, including the fault text.
void expectMatchesVm(const primec::IrModule &module,
                     const std::string &name,
                     int hostLevel,
                     const std::vector<std::string> &args = {}) {
  std::vector<std::string_view> vmArgs = {"program"};
  for (const std::string &arg : args) {
    vmArgs.push_back(arg);
  }
  const Outcome expected = optimizer_test::run(module, vmArgs);
  const ProgramRun actual = compileAndRun(module, name, hostLevel, args);
  INFO(name << " at host -O" << hostLevel);
  REQUIRE_MESSAGE(actual.built, actual.buildError);
  CHECK(actual.out == expected.output);
  if (expected.ok) {
    CHECK(actual.exitCode ==
          static_cast<int>(static_cast<uint8_t>(static_cast<int32_t>(expected.result))));
    CHECK(actual.err.empty());
  } else {
    CHECK(actual.exitCode == 3);
    CHECK(actual.err == "VM error: " + expected.error + "\n");
  }
}

std::string diagnosticFor(const primec::IrModule &module) {
  std::string source;
  std::string error;
  CHECK_FALSE(primec::IrToOptCppEmitter().emitSource(module, source, error));
  return error;
}

bool contains(const std::string &text, const std::string &needle) {
  return text.find(needle) != std::string::npos;
}

std::string emitted(const primec::IrModule &module) {
  std::string source;
  std::string error;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSource(module, source, error), error);
  return source;
}

// The sign and payload of a NaN produced by arithmetic is unspecified: x86 hardware
// yields the negative default NaN at run time while a host compiler folding the
// same expression yields the positive one. Results are compared as "a NaN".
std::string canonicalResult(std::string_view opName, const std::string &line) {
  const bool producesF32 =
      opName.ends_with("F32") &&
      (opName.starts_with("Add") || opName.starts_with("Sub") || opName.starts_with("Mul") ||
       opName.starts_with("Div") || opName.starts_with("Neg"));
  const bool producesF64 =
      opName.ends_with("F64") &&
      (opName.starts_with("Add") || opName.starts_with("Sub") || opName.starts_with("Mul") ||
       opName.starts_with("Div") || opName.starts_with("Neg"));
  const bool convertsToF32 = opName.starts_with("Convert") && opName.ends_with("ToF32");
  const bool convertsToF64 = opName.starts_with("Convert") && opName.ends_with("ToF64");
  const uint64_t value = std::stoull(line);
  if ((producesF32 || convertsToF32) && (value & 0x7FFFFFFFull) > 0x7F800000ull) {
    return "nan32";
  }
  if ((producesF64 || convertsToF64) && (value & 0x7FFFFFFFFFFFFFFFull) > 0x7FF0000000000000ull) {
    return "nan64";
  }
  return line;
}

uint64_t f32Bits(float value) {
  return static_cast<uint64_t>(std::bit_cast<uint32_t>(value));
}
uint64_t f64Bits(double value) {
  return std::bit_cast<uint64_t>(value);
}

} // namespace

TEST_CASE("optexe rejects modules it cannot compile with a precise diagnostic") {
  using primec::IrOpcode;
  SUBCASE("host call without an import") {
    const primec::IrModule module =
        optimizer_test::moduleOf(optimizer_test::assemble({"CallHost 0", "ReturnVoid"}));
    const std::string error = diagnosticFor(module);
    CHECK(contains(error, "host import"));
    CHECK(contains(error, "/main"));
  }
  SUBCASE("host call to a function that returns a string view") {
    primec::IrModule module =
        optimizer_test::moduleOf(optimizer_test::assemble({"CallHost 0", "Pop", "ReturnVoid"}));
    module.hostImports.push_back({"host_name", {}, primec::IrHostValueKind::String});
    const std::string error = diagnosticFor(module);
    CHECK(contains(error, "host_name"));
    CHECK(contains(error, "returns a `string`"));
  }
  SUBCASE("host function whose name is not a C identifier") {
    primec::IrModule module =
        optimizer_test::moduleOf(optimizer_test::assemble({"CallHost 0", "ReturnVoid"}));
    module.hostImports.push_back({"not-a-c-name", {}, primec::IrHostValueKind::Void});
    CHECK(contains(diagnosticFor(module), "not a C identifier"));
  }
  SUBCASE("entry with parameters") {
    primec::IrModule module = optimizer_test::moduleOf(optimizer_test::assemble({"ReturnVoid"}), 1);
    CHECK(contains(diagnosticFor(module), "entry function"));
  }
  SUBCASE("invalid entry index") {
    primec::IrModule module = optimizer_test::moduleOf(optimizer_test::assemble({"ReturnVoid"}));
    module.entryIndex = 4;
    CHECK(contains(diagnosticFor(module), "entry"));
  }
  SUBCASE("unbalanced stack") {
    const primec::IrModule module =
        optimizer_test::moduleOf(optimizer_test::assemble({"AddI64", "ReturnVoid"}));
    CHECK(contains(diagnosticFor(module), "operand stack"));
  }
}

TEST_CASE("optexe maps stack slots and locals to variables, and only addressed frames to memory") {
  const primec::IrModule scalar = optimizer_test::moduleOf(optimizer_test::assemble({"PushI32 5",
                                                                                     "StoreLocal 0",
                                                                                     "LoadLocal 0",
                                                                                     "JumpIfZero 5",
                                                                                     "Jump 5",
                                                                                     "PushI32 0",
                                                                                     "ReturnI32"}));
  const std::string scalarSource = emitted(scalar);
  CHECK(contains(scalarSource, "uint64_t l0 = 0"));
  CHECK_FALSE(contains(scalarSource, "uint64_t frame["));
  CHECK(contains(scalarSource, "goto L"));

  const primec::IrModule addressed = optimizer_test::moduleOf(optimizer_test::assemble(
      {"PushI32 5", "StoreLocal 0", "AddressOfLocal 0", "LoadIndirect", "ReturnI32"}));
  const std::string addressedSource = emitted(addressed);
  CHECK(contains(addressedSource, "uint64_t frame[1]"));
  CHECK_FALSE(contains(addressedSource, "uint64_t l0"));

  // The VM resolves indirect accesses against the current frame, even when the
  // address came from the caller, so an indirect access alone needs a frame.
  const primec::IrModule indirectOnly = optimizer_test::moduleOf(
      optimizer_test::assemble({"PushI32 16", "LoadIndirect", "ReturnI32"}));
  CHECK(contains(emitted(indirectOnly), "uint64_t frame["));
}

// Runtime note: this case compiles ~6000 constant-operand cases and takes several
// seconds; the compile is the cost, and the constants are the point (the host
// compiler folds them, which is what the NaN canonicalization below is about).
TEST_CASE("optexe pure opcodes match the VM over edge-case operands") {
  using primec::IrOpcode;
  // Each opcode runs over the operand grid of its own kind: integers (including
  // the 32-bit boundaries and INT64_MIN), f32 or f64 bit patterns with signed
  // zeros, NaN, infinities and subnormals. Cases the VM faults on, or whose
  // result is host-defined (float to integer conversions out of range), are
  // excluded as in the optimizer's constant folder.
  const std::vector<uint64_t> intGrid = {
      0,
      1,
      2,
      static_cast<uint64_t>(-1),
      static_cast<uint64_t>(-2),
      7,
      0x7FFFFFFFull,
      0x80000000ull,
      0x100000000ull,
      0x8000000000000000ull,
      0x7FFFFFFFFFFFFFFFull,
      0xDEADBEEFCAFEF00Dull,
  };
  const std::vector<uint64_t> f64Grid = {
      f64Bits(0.0),
      f64Bits(-0.0),
      f64Bits(1.5),
      f64Bits(-2.25),
      f64Bits(1e300),
      f64Bits(std::numeric_limits<double>::quiet_NaN()),
      f64Bits(std::numeric_limits<double>::infinity()),
      f64Bits(std::numeric_limits<double>::denorm_min()),
  };
  const std::vector<uint64_t> f32Grid = {
      f32Bits(0.0f),
      f32Bits(-0.0f),
      f32Bits(1.5f),
      f32Bits(-2.25f),
      f32Bits(3e38f),
      f32Bits(std::numeric_limits<float>::quiet_NaN()),
      f32Bits(std::numeric_limits<float>::infinity()),
      f32Bits(std::numeric_limits<float>::denorm_min()),
  };
  const auto gridFor = [&](std::string_view name) -> const std::vector<uint64_t> & {
    const bool fromInteger = name.starts_with("ConvertI") || name.starts_with("ConvertU");
    if (fromInteger) {
      return intGrid;
    }
    if (name.find("F32") != std::string_view::npos) {
      return f32Grid;
    }
    if (name.find("F64") != std::string_view::npos) {
      return f64Grid;
    }
    return intGrid;
  };
  std::vector<primec::IrFunction> bodies;
  std::vector<std::string> descriptions; // one per printed line, for readable failures
  std::vector<std::string_view> opNames; // aligned with descriptions
  size_t cases = 0;
  for (const primec::IrOpcodeInfo &info : primec::IrOpcodeTable) {
    if (!primec::isIrPureOpcode(info.op)) {
      continue;
    }
    const bool binary = primec::irPureOpcodeArity(info.op) == 2;
    std::vector<primec::IrInstruction> code;
    const std::vector<uint64_t> &grid = gridFor(info.name);
    for (const uint64_t lhs : grid) {
      for (const uint64_t rhs : grid) {
        if (!binary && rhs != grid.front()) {
          continue;
        }
        if (!primec::irPureEvalIsPortable(info.op, lhs, rhs)) {
          continue;
        }
        code.push_back({IrOpcode::PushI64, lhs});
        if (binary) {
          code.push_back({IrOpcode::PushI64, rhs});
        }
        code.push_back({info.op, 0});
        code.push_back({IrOpcode::PrintU64, primec::PrintFlagNewline});
        std::ostringstream description;
        description << info.name << " 0x" << std::hex << lhs;
        if (binary) {
          description << " 0x" << rhs;
        }
        descriptions.push_back(description.str());
        opNames.push_back(info.name);
        ++cases;
      }
    }
    code.push_back({IrOpcode::ReturnVoid, 0});
    bodies.push_back(optimizer_test::functionOf(std::string("/") + info.name, std::move(code)));
  }
  CHECK(cases > 3000);
  const primec::IrModule module = optimizer_test::driverModule(std::move(bodies));
  const Outcome expected = optimizer_test::run(module);
  REQUIRE(expected.ok);
  const ProgramRun actual = compileAndRun(module, "pure_ops", 1);
  REQUIRE_MESSAGE(actual.built, actual.buildError);
  CHECK(actual.exitCode == 0);
  std::istringstream expectedLines(expected.output);
  std::istringstream actualLines(actual.out);
  std::string expectedLine;
  std::string actualLine;
  size_t mismatches = 0;
  for (size_t i = 0; i < descriptions.size(); ++i) {
    REQUIRE(std::getline(expectedLines, expectedLine));
    REQUIRE(std::getline(actualLines, actualLine));
    if (canonicalResult(opNames[i], expectedLine) != canonicalResult(opNames[i], actualLine) &&
        mismatches++ < 8) {
      FAIL_CHECK(descriptions[i] << ": VM " << expectedLine << ", optexe " << actualLine);
    }
  }
  CHECK(mismatches == 0);
}

TEST_CASE("optexe matches the VM on random programs, optimized or not") {
  constexpr uint64_t Programs = 60;
  std::vector<primec::IrFunction> bodies;
  for (uint64_t seed = 0; seed < Programs; ++seed) {
    bodies.push_back(optimizer_test::makeModule(seed + 31000).functions[0]);
    bodies.back().name = "/program" + std::to_string(seed);
  }
  const primec::IrModule module = optimizer_test::driverModule(std::move(bodies));
  expectMatchesVm(module, "random_plain", 1);

  primec::IrModule optimized = module;
  primec::OptimizationOptions options;
  options.level = 2;
  options.verifyEachPass = true;
  primec::IrOptimizationReport report;
  std::string error;
  REQUIRE_MESSAGE(
      primec::optimizeIrModule(optimized, options, primec::IrValidationTarget::Any, report, error),
      error);
  CHECK(report.instructionsAfter < report.instructionsBefore);
  expectMatchesVm(optimized, "random_optimized", 2);
}

TEST_CASE("optexe calls pass arguments as the callee's initial stack and return values") {
  expectMatchesVm(optimizer_test::callsProgram(), "calls", 2);
}

TEST_CASE("optexe heap, indirect addressing and frame addresses match the VM") {
  expectMatchesVm(optimizer_test::heapProgram(), "heap", 1);
  expectMatchesVm(optimizer_test::heapReuseProgram(), "heap_reuse", 1);
}

TEST_CASE("optexe string, argv and file opcodes match the VM") {
  const std::filesystem::path file = scratch("io_roundtrip.txt");
  expectMatchesVm(optimizer_test::ioProgram(file.string()), "io", 1, {"first", "se cond"});
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
}

// Each fault program is an optexe build of its own, so the programs are two cases (TODO-6027: one case took 11 s).
static void expectFaultsMatchVm(bool secondHalf) {
  const std::vector<optimizer_test::FaultProgram> faults = optimizer_test::faultPrograms();
  const size_t middle = faults.size() / 2;
  const size_t begin = secondHalf ? middle : 0;
  const size_t end = secondHalf ? faults.size() : middle;
  for (size_t index = begin; index < end; ++index) {
    CAPTURE(faults[index].name);
    expectMatchesVm(faults[index].module, "fault_" + faults[index].name, 0);
  }
}

TEST_CASE("optexe faults carry the VM's message and exit code 3") {
  expectFaultsMatchVm(false);
}

TEST_CASE("optexe faults of the later programs carry the VM's message and exit code 3") {
  expectFaultsMatchVm(true);
}

// Function addresses (docs/spec/vm-design.md, Function addresses): the address of function i is i + 1, and an indirect
// call enters the function its address names, which the compiled program picks with a switch over the functions of
// that parameter count.
namespace {

primec::IrFunction indirectFunction(std::string name,
                                    uint32_t parameterCount,
                                    std::vector<primec::IrInstruction> instructions) {
  primec::IrFunction function;
  function.name = std::move(name);
  function.parameterCount = parameterCount;
  function.instructions = std::move(instructions);
  return function;
}

// Function 1 doubles its parameter, function 2 adds a hundred, function 3 prints 7 and function 4 returns 9; the
// entry is the given code.
primec::IrModule indirectCallsModule(std::vector<primec::IrInstruction> mainInstructions) {
  using primec::IrOpcode;
  primec::IrModule module;
  module.entryIndex = 0;
  module.functions.push_back(indirectFunction("/main", 0, std::move(mainInstructions)));
  module.functions.push_back(indirectFunction("/double",
                                              1,
                                              {{IrOpcode::StoreLocal, 0},
                                               {IrOpcode::LoadLocal, 0},
                                               {IrOpcode::LoadLocal, 0},
                                               {IrOpcode::AddI32, 0},
                                               {IrOpcode::ReturnI32, 0}}));
  module.functions.push_back(indirectFunction("/add_hundred",
                                              1,
                                              {{IrOpcode::StoreLocal, 0},
                                               {IrOpcode::LoadLocal, 0},
                                               {IrOpcode::PushI32, 100},
                                               {IrOpcode::AddI32, 0},
                                               {IrOpcode::ReturnI32, 0}}));
  module.functions.push_back(indirectFunction("/say",
                                              0,
                                              {{IrOpcode::PushI32, 7},
                                               {IrOpcode::PrintI32, primec::PrintFlagNewline},
                                               {IrOpcode::ReturnVoid, 0}}));
  module.functions.push_back(
      indirectFunction("/nine", 0, {{IrOpcode::PushI32, 9}, {IrOpcode::ReturnI32, 0}}));
  return module;
}

} // namespace

TEST_CASE("optexe indirect calls match the VM") {
  using primec::IrOpcode;
  // The argument count (1 under the test's run) picks /double; the sum is 10 + 105 + 9 = 124.
  expectMatchesVm(indirectCallsModule({{IrOpcode::PushArgc, 0},
                                       {IrOpcode::JumpIfZero, 4},
                                       {IrOpcode::FunctionAddress, 1},
                                       {IrOpcode::Jump, 5},
                                       {IrOpcode::FunctionAddress, 2},
                                       {IrOpcode::PushI32, 5},
                                       {IrOpcode::CallIndirect, 1},
                                       {IrOpcode::FunctionAddress, 2},
                                       {IrOpcode::PushI32, 5},
                                       {IrOpcode::CallIndirect, 1},
                                       {IrOpcode::AddI32, 0},
                                       {IrOpcode::FunctionAddress, 3},
                                       {IrOpcode::CallIndirectVoid, 0},
                                       {IrOpcode::FunctionAddress, 4},
                                       {IrOpcode::CallIndirect, 0},
                                       {IrOpcode::AddI32, 0},
                                       {IrOpcode::ReturnI32, 0}}),
                  "indirect_calls",
                  2);
}

TEST_CASE("optexe indirect call faults carry the VM's message and exit code 3") {
  using primec::IrOpcode;
  expectMatchesVm(indirectCallsModule({{IrOpcode::PushI64, 0},
                                       {IrOpcode::PushI32, 5},
                                       {IrOpcode::CallIndirect, 1},
                                       {IrOpcode::ReturnI32, 0}}),
                  "indirect_null",
                  0);
  expectMatchesVm(indirectCallsModule({{IrOpcode::PushI64, 9},
                                       {IrOpcode::PushI32, 5},
                                       {IrOpcode::CallIndirect, 1},
                                       {IrOpcode::ReturnI32, 0}}),
                  "indirect_invalid",
                  0);
}

TEST_CASE("optexe indirect call with the wrong parameter count faults like the VM") {
  using primec::IrOpcode;
  expectMatchesVm(indirectCallsModule({{IrOpcode::FunctionAddress, 1},
                                       {IrOpcode::PushI32, 5},
                                       {IrOpcode::PushI32, 6},
                                       {IrOpcode::CallIndirect, 2},
                                       {IrOpcode::ReturnI32, 0}}),
                  "indirect_arity",
                  0);
}

// The stack temporaries of a straight-line run are folded into the statement that uses them: a field copy (the address
// of the target field, the address of the source field, a load and a store) is one statement instead of eight.
TEST_CASE("optexe writes a field copy as one statement") {
  const primec::IrModule module =
      optimizer_test::moduleOf(optimizer_test::assemble({"PushI32 7",
                                                         "StoreLocal 1",
                                                         "AddressOfLocal 2",
                                                         "PushI64 8",
                                                         "AddI64",
                                                         "AddressOfLocal 0",
                                                         "PushI64 8",
                                                         "AddI64",
                                                         "LoadIndirect",
                                                         "StoreIndirect",
                                                         "Pop",
                                                         "LoadLocal 3",
                                                         "ReturnI32"}));
  const std::string source = emitted(module);
  CHECK(contains(source, "#define PS_R(address) ps_resolve(rt, frame, psBase, 4, (address))\n"));
  CHECK(contains(source, "  *PS_R((PS_L(3) + 8u)) = *PS_R((PS_L(1) + 8u));\n"));
  CHECK(contains(source, "  frame[1] = 7u;\n"));
  // No temporary is written: every value of the copy is part of the statement.
  CHECK_FALSE(contains(source, "\n  v"));
  expectMatchesVm(module, "folded_field_copy", 1);
}

namespace {

// Copies fields of local `from` to local `to` through addresses held in locals 0 and 1 (`fromOffsets` and `toOffsets`
// are byte offsets), then returns the local at slot `returnLocal`.
std::vector<primec::IrInstruction> fieldCopyProgram(const std::vector<int> &toOffsets,
                                                    const std::vector<int> &fromOffsets,
                                                    int returnLocal) {
  std::vector<std::string> lines = {
      "AddressOfLocal 6", "StoreLocal 0", "AddressOfLocal 2", "StoreLocal 1"};
  for (int i = 0; i < 3; ++i) {
    lines.push_back("PushI32 " + std::to_string(11 + i));
    lines.push_back("StoreLocal " + std::to_string(3 + i));
  }
  for (size_t i = 0; i < toOffsets.size(); ++i) {
    lines.push_back("LoadLocal 0");
    lines.push_back("PushI64 " + std::to_string(toOffsets[i]));
    lines.push_back("AddI64");
    lines.push_back("LoadLocal 1");
    lines.push_back("PushI64 " + std::to_string(fromOffsets[i]));
    lines.push_back("AddI64");
    lines.push_back("LoadIndirect");
    lines.push_back("StoreIndirect");
    lines.push_back("Pop");
  }
  lines.push_back("LoadLocal " + std::to_string(returnLocal));
  lines.push_back("ReturnI32");
  std::vector<primec::IrInstruction> instructions;
  for (const std::string &line : lines) {
    instructions.push_back(optimizer_test::assembleOne(line));
  }
  return instructions;
}

} // namespace

// The field-wise copy of a struct is a run of statements over the same two address variables with one step; it is
// written as one PS_COPY_FIELDS statement instead of one statement per field.
TEST_CASE("optexe writes a run of field copies as one statement") {
  const primec::IrModule module =
      optimizer_test::moduleOf(fieldCopyProgram({8, 16, 24}, {8, 16, 24}, 9));
  const std::string source = emitted(module);
  CHECK(contains(source, "#define PS_COPY_FIELDS(dst, src, dstFirst, srcFirst, step, count)"));
  CHECK(contains(source, "  PS_COPY_FIELDS(frame[0], frame[1], 8u, 8u, 8u, 3u);\n"));
  CHECK_FALSE(contains(source, "  *PS_R((frame[0] + 16u))"));
  // The copies run in one out-of-line function, so the C++ compiler does not inline two resolves per copy.
  CHECK(contains(source, "ps_copy_fields(rt, PS_FRAME_ARGS, (dst), (src)"));
  CHECK(contains(source, "#define PS_FRAME_ARGS frame, "));
  expectMatchesVm(module, "field_copy_run", 13);
}

// A run ends where the two sides stop growing by the same step: the copy that breaks it stays a statement.
TEST_CASE("optexe keeps a field copy that breaks the step as a statement") {
  const primec::IrModule module =
      optimizer_test::moduleOf(fieldCopyProgram({8, 16, 24}, {8, 16, 16}, 9));
  const std::string source = emitted(module);
  CHECK(contains(source, "  PS_COPY_FIELDS(frame[0], frame[1], 8u, 8u, 8u, 2u);\n"));
  CHECK(contains(source, "  *PS_R((frame[0] + 24u)) = *PS_R((frame[1] + 16u));\n"));
  expectMatchesVm(module, "field_copy_step_break", 12);
}

// A label is written only for a block that a jump names: the entry block and the block after a branch are reached by
// falling through, so the C++ compiler has no label to carry for them.
TEST_CASE("optexe writes only the labels that a jump names") {
  const primec::IrModule module = optimizer_test::moduleOf(optimizer_test::assemble(
      {"PushI32 1", "JumpIfZero 5", "PushI32 7", "Jump 6", "PushI32 9", "PushI32 3", "ReturnI32"}));
  const std::string source = emitted(module);
  // Every label is the target of a goto and every goto names a label that is written; a block entered by falling
  // through (the entry block, the block after a branch) has no label.
  std::set<std::string> jumped;
  for (size_t at = source.find("goto L"); at != std::string::npos;
       at = source.find("goto L", at + 1)) {
    jumped.insert(source.substr(at + 5, source.find(';', at) - at - 5));
  }
  std::set<std::string> labels;
  for (size_t at = source.find("\nL"); at != std::string::npos; at = source.find("\nL", at + 1)) {
    const size_t end = source.find(":;\n", at);
    if (end != std::string::npos && end - at < 12) {
      labels.insert(source.substr(at + 1, end - at - 1));
    }
  }
  CHECK_FALSE(jumped.empty());
  CHECK(labels == jumped);
  CHECK_FALSE(contains(source, "\nL0:;\n"));
  expectMatchesVm(module, "jump_target_labels", 7);
}

// A folded value reads what the stack machine read: a load of a local or of an address is written to its slot before
// a store that may change what it reads, a duplicated value is computed once, and of two operands that may fault the
// first faults first.
TEST_CASE("optexe folding keeps reads before stores and the first fault first") {
  // 5 is read before local 0 becomes 9, through the local and through its address: (5 + 5 + 9) * 2.
  expectMatchesVm(optimizer_test::moduleOf(optimizer_test::assemble({"PushI32 5",
                                                                     "StoreLocal 0",
                                                                     "LoadLocal 0",
                                                                     "AddressOfLocal 0",
                                                                     "LoadIndirect",
                                                                     "AddressOfLocal 0",
                                                                     "PushI32 9",
                                                                     "StoreIndirect",
                                                                     "Pop",
                                                                     "AddI32",
                                                                     "LoadLocal 0",
                                                                     "AddI32",
                                                                     "Dup",
                                                                     "AddI32",
                                                                     "ReturnI32"})),
                  "folded_reads_before_stores",
                  0);
  // The division by zero comes first, then the load of a bad address: the VM faults on the division.
  expectMatchesVm(optimizer_test::moduleOf(optimizer_test::assemble({"PushI32 7",
                                                                     "PushI32 0",
                                                                     "DivI32",
                                                                     "PushI64 4096",
                                                                     "LoadIndirect",
                                                                     "AddI64",
                                                                     "ReturnI32"})),
                  "folded_first_fault_division",
                  0);
  // Two loads of bad addresses: the VM names the first address.
  expectMatchesVm(
      optimizer_test::moduleOf(optimizer_test::assemble(
          {"PushI64 8192", "LoadIndirect", "PushI64 4096", "LoadIndirect", "AddI64", "ReturnI32"})),
      "folded_first_fault_load",
      0);
}

TEST_CASE("optcpp emits source-mapped #line directives when debugId resolves") {
  primec::IrModule module = optimizer_test::moduleOf(
      optimizer_test::assemble({"PushI32 10", "StoreLocal 0", "LoadLocal 0", "ReturnI32"}));
  REQUIRE(module.functions[0].instructions.size() == 4);
  module.functions[0].instructions[0].debugId = 1;
  module.functions[0].instructions[1].debugId = 1;
  module.functions[0].instructions[2].debugId = 2;
  module.functions[0].instructions[3].debugId = 2;
  module.instructionSourceMap = {
      {1, 12, 3, primec::IrSourceMapProvenance::CanonicalAst, "dir\\my\"file.prime"},
      {2, 15, 5, primec::IrSourceMapProvenance::CanonicalAst, "dir\\my\"file.prime"},
  };
  std::string source;
  std::string error;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSource(module, source, error), error);
  CHECK(source.find("#line 12 \"dir\\\\my\\\"file.prime\"\n") != std::string::npos);
  CHECK(source.find("#line 15 \"dir\\\\my\\\"file.prime\"\n") != std::string::npos);

  // Without source map entries, no #line directives are emitted.
  primec::IrModule unmapped =
      optimizer_test::moduleOf(optimizer_test::assemble({"PushI32 7", "ReturnI32"}));
  std::string unmappedSource;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSource(unmapped, unmappedSource, error), error);
  CHECK(unmappedSource.find("#line ") == std::string::npos);
}
