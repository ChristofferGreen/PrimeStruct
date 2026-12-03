// /std/http/sessions (docs/spec/stdlib-reference.md): the session store on the VM and optexe. The fixture
// tests/fixtures/http/sessions.prime passes the time to every check that depends on it. On the VM the random source
// and the clock are scripted host bindings (the VM has no entropy or clock of its own); through optexe the program
// links the /std/os shim, so the ids come from the operating system.
#include "primec/ir/Ir.h"
#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/runtime/Vm.h"
#include "primec/runtime/VmHost.h"
#include "primec/support/Options.h"
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace primec;

TEST_SUITE_BEGIN("primestruct.backend.sessions");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;
const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Fixture = SourceDir + "/tests/fixtures/http/sessions.prime";

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("sessions");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string shellQuote(const std::string &text) { return "'" + text + "'"; }

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

bool compileFixtureForVm(IrModule &module, std::string &error) {
  Options options;
  options.emitKind = "vm";
  options.inputPath = Fixture;
  options.entryPath = "/main";
  options.importPaths = {SourceDir + "/stdlib"};
  CompilePipelineOutput output;
  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  if (!runCompilePipeline(options, output, stage, error)) {
    return false;
  }
  IrPreparationFailure failure;
  const SemanticProgram *semanticProgram =
      output.hasSemanticProgram ? &output.semanticProgram : nullptr;
  if (!prepareIrModule(output.program, semanticProgram, options, IrValidationTarget::Vm, module,
                       failure, &output.expandedSource)) {
    error = failure.message;
    return false;
  }
  return true;
}

// The clock stands still at this time.
constexpr int64_t ClockMs = 5000;

// The random source: every call writes bytes that differ from the call before, the same on every run.
VmHostFunctions scriptedHosts() {
  VmHostFunctions hosts;
  VmHostBinding random;
  random.parameters = {IrHostValueKind::BytePointer, IrHostValueKind::U64};
  random.returnKind = IrHostValueKind::I32;
  random.invoke = [calls = uint64_t{0}](const uint64_t *args, uint64_t &result,
                                        std::string &) mutable {
    uint8_t *buffer = reinterpret_cast<uint8_t *>(static_cast<uintptr_t>(args[0]));
    ++calls;
    for (uint64_t index = 0; index < args[1]; ++index) {
      buffer[index] = static_cast<uint8_t>(calls * 37 + index * 11 + (calls >> 3));
    }
    result = 0;
    return true;
  };
  hosts.bind("ps_os_random_bytes", std::move(random));
  VmHostBinding clock;
  clock.returnKind = IrHostValueKind::I64;
  clock.invoke = [](const uint64_t *, uint64_t &result, std::string &) {
    result = static_cast<uint64_t>(ClockMs);
    return true;
  };
  hosts.bind("ps_os_monotonic_ms", std::move(clock));
  return hosts;
}
} // namespace

TEST_CASE("the session store keeps data by id and drops idle sessions on the VM") {
  IrModule module;
  std::string error;
  REQUIRE_MESSAGE(compileFixtureForVm(module, error), error);
  Vm vm;
  uint64_t code = 0;
  const VmHostFunctions hosts = scriptedHosts();
  const bool ok = vm.execute(module, code, error, std::vector<std::string_view>{"prog"}, hosts);
  REQUIRE_MESSAGE(ok, error);
  CHECK_MESSAGE(code == 0, "sessions case " << code << " failed (tests/fixtures/http/sessions.prime)");
}

TEST_CASE("the session store keeps data by id and drops idle sessions through optexe") {
  const std::string exe = scratch("sessions");
  const std::string log = exe + ".log";
  const std::string osShim = SourceDir + "/stdlib/std/os/os_posix.cpp";
  const int status = run(shellQuote(Primec) + " --emit=optexe " + shellQuote(Fixture) + " -o " +
                         shellQuote(exe) + " --link-arg " + shellQuote(osShim) + " > " +
                         shellQuote(log) + " 2>&1");
  REQUIRE_MESSAGE(status == 0, readFile(log));
  const int failed = run(shellQuote(exe));
  CHECK_MESSAGE(failed == 0,
                "sessions case " << failed << " failed (tests/fixtures/http/sessions.prime)");
}

TEST_SUITE_END();
