#include "primec/support/Options.h"
#include "primec/support/OptionsParser.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.options.optimization");

namespace {

bool parseWith(primec::OptionsParserMode mode,
               std::vector<std::string> args,
               primec::Options &options,
               std::string &error) {
  std::vector<char *> argv;
  argv.reserve(args.size());
  for (std::string &arg : args) {
    argv.push_back(arg.data());
  }
  return primec::parseOptions(static_cast<int>(argv.size()), argv.data(), mode, options, error);
}

bool parsePrimec(std::vector<std::string> args, primec::Options &options, std::string &error) {
  return parseWith(primec::OptionsParserMode::Primec, std::move(args), options, error);
}

bool parsePrimevm(std::vector<std::string> args, primec::Options &options, std::string &error) {
  return parseWith(primec::OptionsParserMode::Primevm, std::move(args), options, error);
}

} // namespace

TEST_CASE("optimization options have no passes or reports set by default") {
  primec::Options options;
  std::string error;
  REQUIRE(parsePrimec({"primec", "--emit=ir", "/tmp/input.prime"}, options, error));
  CHECK(error.empty());
  CHECK(options.optimization.level == 0);
  CHECK_FALSE(options.optimization.levelSpecified);
  CHECK(options.optimization.enabledPasses.empty());
  CHECK(options.optimization.disabledPasses.empty());
  CHECK_FALSE(options.optimization.verifyEachPass);
  CHECK_FALSE(options.optimization.report);
  CHECK_FALSE(options.optimization.eraseProvedChecks);
}

TEST_CASE("runs and executables default to -O2, everything else to -O0") {
  const auto levelFor = [](std::vector<std::string> args, bool primevm) {
    primec::Options options;
    std::string error;
    const bool ok = primevm ? parsePrimevm(std::move(args), options, error)
                            : parsePrimec(std::move(args), options, error);
    REQUIRE_MESSAGE(ok, error);
    return options.optimization.level;
  };
  // Optimized by default.
  CHECK(levelFor({"primevm", "/tmp/input.prime"}, true) == 2);
  CHECK(levelFor({"primec", "/tmp/input.prime"}, false) == 2); // native by default
  for (const char *kind : {"native", "vm", "optexe", "optexe-ir", "optcpp", "optcpp-ir"}) {
    CAPTURE(kind);
    CHECK(levelFor({"primec", std::string("--emit=") + kind, "/tmp/input.prime"}, false) == 2);
  }
  // Not optimized by default.
  for (const char *kind :
       {"ir", "wasm", "glsl", "glsl-ir", "spirv", "cpp", "cpp-ir", "exe", "exe-ir"}) {
    CAPTURE(kind);
    CHECK(levelFor({"primec", std::string("--emit=") + kind, "/tmp/input.prime"}, false) == 0);
  }
  // Dumps show the stage the flags select, and debug sessions need every instruction.
  CHECK(levelFor({"primec", "--dump-stage", "ir-optimized", "/tmp/input.prime"}, false) == 0);
  CHECK(levelFor({"primevm", "--dump-stage", "ir-optimized", "/tmp/input.prime"}, true) == 0);
  CHECK(levelFor({"primevm", "--debug-json", "/tmp/input.prime"}, true) == 0);
  CHECK(levelFor({"primevm", "--debug-dap", "/tmp/input.prime"}, true) == 0);
  CHECK(levelFor({"primevm", "--debug-trace", "/tmp/trace.json", "/tmp/input.prime"}, true) == 0);
  // An explicit level always wins, including -O0.
  CHECK(levelFor({"primevm", "-O0", "/tmp/input.prime"}, true) == 0);
  CHECK(levelFor({"primec", "--emit=ir", "-O3", "/tmp/input.prime"}, false) == 3);
}

TEST_CASE("optimization level flags select the level and the last one wins") {
  for (int level = 0; level <= 3; ++level) {
    CAPTURE(level);
    primec::Options options;
    std::string error;
    REQUIRE(
        parsePrimec({"primec", "-O" + std::to_string(level), "/tmp/input.prime"}, options, error));
    CHECK(options.optimization.level == level);
    CHECK(options.optimization.levelSpecified);
  }

  primec::Options options;
  std::string error;
  REQUIRE(parsePrimec({"primec", "-O3", "/tmp/input.prime", "-O1"}, options, error));
  CHECK(options.optimization.level == 1);

  primec::Options explicitZero;
  REQUIRE(parsePrimevm({"primevm", "-O2", "-O0", "/tmp/input.prime"}, explicitZero, error));
  CHECK(explicitZero.optimization.level == 0);
  CHECK(explicitZero.optimization.levelSpecified);
}

TEST_CASE("unsupported optimization levels fail with a precise message") {
  for (const char *flag : {"-O", "-O4", "-O9", "-O2x", "-Os", "-O-1", "-OO"}) {
    CAPTURE(flag);
    primec::Options options;
    std::string error;
    CHECK_FALSE(parsePrimec({"primec", flag, "/tmp/input.prime"}, options, error));
    CHECK(error ==
          std::string("unsupported optimization level: ") + flag + " (expected -O0|-O1|-O2|-O3)");

    primec::Options vmOptions;
    std::string vmError;
    CHECK_FALSE(parsePrimevm({"primevm", flag, "/tmp/input.prime"}, vmOptions, vmError));
    CHECK(vmError == error);
  }
}

TEST_CASE("optimization pass flags accumulate in command-line order in both spellings") {
  primec::Options options;
  std::string error;
  REQUIRE(parsePrimec({"primec",
                       "--opt-pass=const-fold",
                       "--no-opt-pass",
                       "peephole",
                       "--opt-pass",
                       "dce",
                       "--no-opt-pass=inline_leaf",
                       "/tmp/input.prime"},
                      options,
                      error));
  CHECK(error.empty());
  CHECK(options.optimization.enabledPasses == std::vector<std::string>{"const-fold", "dce"});
  CHECK(options.optimization.disabledPasses == std::vector<std::string>{"peephole", "inline_leaf"});
}

TEST_CASE("optimization pass flags reject missing and malformed names") {
  struct Bad {
    std::vector<std::string> args;
    std::string expected;
  };
  const std::vector<Bad> cases = {
      {{"primec", "/tmp/input.prime", "--opt-pass"}, "--opt-pass requires a value"},
      {{"primec", "/tmp/input.prime", "--no-opt-pass"}, "--no-opt-pass requires a value"},
      {{"primec", "--opt-pass=", "/tmp/input.prime"}, "invalid --opt-pass value: "},
      {{"primec", "--no-opt-pass=", "/tmp/input.prime"}, "invalid --no-opt-pass value: "},
      {{"primec", "--opt-pass=Const-Fold", "/tmp/input.prime"},
       "invalid --opt-pass value: Const-Fold"},
      {{"primec", "--no-opt-pass=a b", "/tmp/input.prime"}, "invalid --no-opt-pass value: a b"},
      {{"primec", "--opt-pass", "../x", "/tmp/input.prime"}, "invalid --opt-pass value: ../x"},
  };
  for (const Bad &bad : cases) {
    CAPTURE(bad.expected);
    primec::Options options;
    std::string error;
    CHECK_FALSE(parsePrimec(bad.args, options, error));
    CHECK(error == bad.expected);
  }
}

TEST_CASE("optimization report and verify flags work for primec and primevm") {
  primec::Options options;
  std::string error;
  REQUIRE(parsePrimec(
      {"primec", "--opt-report", "--opt-verify-each", "/tmp/input.prime"}, options, error));
  CHECK(options.optimization.report);
  CHECK(options.optimization.verifyEachPass);

  primec::Options vmOptions;
  REQUIRE(parsePrimevm(
      {"primevm", "-O2", "--opt-report", "--opt-pass=cse", "--ir-inline", "/tmp/input.prime"},
      vmOptions,
      error));
  CHECK(vmOptions.optimization.level == 2);
  CHECK(vmOptions.optimization.report);
  CHECK_FALSE(vmOptions.optimization.verifyEachPass);
  CHECK(vmOptions.optimization.enabledPasses == std::vector<std::string>{"cse"});
  CHECK(vmOptions.inlineIrCalls);
}

TEST_CASE("erase-proved-checks flag is opt-in for primec and primevm") {
  primec::Options options;
  std::string error;
  REQUIRE(parsePrimec({"primec", "--erase-proved-checks", "/tmp/input.prime"}, options, error));
  CHECK(error.empty());
  CHECK(options.optimization.eraseProvedChecks);

  primec::Options vmOptions;
  REQUIRE(parsePrimevm({"primevm", "--erase-proved-checks", "/tmp/input.prime"}, vmOptions, error));
  CHECK(error.empty());
  CHECK(vmOptions.optimization.eraseProvedChecks);

  primec::Options afterSep;
  REQUIRE(parsePrimevm(
      {"primevm", "/tmp/input.prime", "--", "--erase-proved-checks"}, afterSep, error));
  CHECK_FALSE(afterSep.optimization.eraseProvedChecks);
  CHECK(afterSep.programArgs == std::vector<std::string>{"--erase-proved-checks"});
}

TEST_CASE("optimization flags after the program-args separator belong to the program") {
  primec::Options options;
  std::string error;
  REQUIRE(
      parsePrimevm({"primevm", "/tmp/input.prime", "--", "-O3", "--opt-report"}, options, error));
  CHECK_FALSE(options.optimization.levelSpecified);
  CHECK_FALSE(options.optimization.report);
  CHECK(options.programArgs == std::vector<std::string>{"-O3", "--opt-report"});
}

TEST_CASE("vm-threads is a flag of primec and primevm and is off by default") {
  primec::Options defaults;
  std::string error;
  REQUIRE(parsePrimec({"primec", "--emit=vm", "/tmp/input.prime"}, defaults, error));
  CHECK_FALSE(defaults.vmThreads);
  primec::Options options;
  REQUIRE(parsePrimec({"primec", "--emit=vm", "--vm-threads", "/tmp/input.prime"}, options, error));
  CHECK(options.vmThreads);
  primec::Options vmOptions;
  REQUIRE(parsePrimevm({"primevm", "--vm-threads", "/tmp/input.prime"}, vmOptions, error));
  CHECK(vmOptions.vmThreads);
}

TEST_CASE("the vm schedule seed takes a number for primec and primevm") {
  primec::Options options;
  std::string error;
  REQUIRE(parsePrimec(
      {"primec", "--emit=vm", "--vm-schedule-seed", "7", "/tmp/input.prime"}, options, error));
  CHECK(options.vmScheduleSeed == std::optional<uint64_t>{7});
  primec::Options vmOptions;
  REQUIRE(parsePrimevm({"primevm", "--vm-schedule-seed=0", "/tmp/input.prime"}, vmOptions, error));
  CHECK(vmOptions.vmScheduleSeed == std::optional<uint64_t>{0});

  struct Bad {
    std::vector<std::string> args;
    std::string expected;
  };
  const std::vector<Bad> cases = {
      {{"primec", "/tmp/input.prime", "--vm-schedule-seed"},
       "--vm-schedule-seed requires a number"},
      {{"primec", "--vm-schedule-seed=", "/tmp/input.prime"},
       "--vm-schedule-seed requires a number"},
      {{"primec", "--vm-schedule-seed", "/tmp/input.prime"},
       "invalid --vm-schedule-seed value: /tmp/input.prime"},
      {{"primec", "--vm-schedule-seed=-1", "/tmp/input.prime"},
       "invalid --vm-schedule-seed value: -1"},
      {{"primec", "--vm-schedule-seed=99999999999999999999", "/tmp/input.prime"},
       "invalid --vm-schedule-seed value: 99999999999999999999"},
  };
  for (const Bad &bad : cases) {
    CAPTURE(bad.expected);
    primec::Options badOptions;
    std::string badError;
    CHECK_FALSE(parsePrimec(bad.args, badOptions, badError));
    CHECK(badError == bad.expected);
  }
}

TEST_CASE("the vm sync record and replay flags take a path and keep to their modes") {
  std::string error;
  primec::Options record;
  REQUIRE(parsePrimec({"primec",
                       "--emit=vm",
                       "--vm-threads",
                       "--vm-record-sync",
                       "/tmp/run.sync",
                       "/tmp/input.prime"},
                      record,
                      error));
  CHECK(record.vmRecordSyncPath == "/tmp/run.sync");
  CHECK(record.vmReplaySyncPath.empty());
  primec::Options replay;
  REQUIRE(parsePrimevm(
      {"primevm", "--vm-replay-sync=/tmp/run.sync", "/tmp/input.prime"}, replay, error));
  CHECK(replay.vmReplaySyncPath == "/tmp/run.sync");
  primec::Options defaults;
  REQUIRE(parsePrimevm({"primevm", "/tmp/input.prime"}, defaults, error));
  CHECK(defaults.vmRecordSyncPath.empty());
  CHECK(defaults.vmReplaySyncPath.empty());

  struct Bad {
    std::vector<std::string> args;
    std::string expected;
  };
  const std::vector<Bad> cases = {
      {{"primevm", "/tmp/input.prime", "--vm-record-sync"},
       "--vm-record-sync requires a file path"},
      {{"primevm", "/tmp/input.prime", "--vm-replay-sync"},
       "--vm-replay-sync requires a file path"},
      {{"primevm", "--vm-record-sync=/tmp/run.sync", "/tmp/input.prime"},
       "--vm-record-sync records a --vm-threads run and needs --vm-threads"},
      {{"primevm", "--vm-threads", "--vm-replay-sync=/tmp/run.sync", "/tmp/input.prime"},
       "--vm-replay-sync runs on the deterministic scheduler and cannot be combined with "
       "--vm-threads or "
       "--vm-record-sync"},
  };
  for (const Bad &bad : cases) {
    CAPTURE(bad.expected);
    primec::Options badOptions;
    std::string badError;
    CHECK_FALSE(parsePrimevm(bad.args, badOptions, badError));
    CHECK(badError == bad.expected);
  }
}

TEST_CASE("the vm repeat flag is a primevm flag that repeats a vm-threads run") {
  std::string error;
  primec::Options repeat;
  REQUIRE(parsePrimevm(
      {"primevm", "--vm-threads", "--vm-repeat", "20", "/tmp/input.prime"}, repeat, error));
  CHECK(repeat.vmRepeat == 20);
  primec::Options defaults;
  REQUIRE(parsePrimevm({"primevm", "/tmp/input.prime"}, defaults, error));
  CHECK(defaults.vmRepeat == 0);

  struct Bad {
    std::vector<std::string> args;
    std::string expected;
  };
  const std::vector<Bad> cases = {
      {{"primevm", "--vm-threads", "/tmp/input.prime", "--vm-repeat"},
       "--vm-repeat requires a number"},
      {{"primevm", "--vm-threads", "--vm-repeat=x", "/tmp/input.prime"},
       "invalid --vm-repeat value: x"},
      {{"primevm", "--vm-threads", "--vm-repeat=0", "/tmp/input.prime"},
       "--vm-repeat requires a number from 1 to 1000"},
      {{"primevm", "--vm-repeat=3", "/tmp/input.prime"},
       "--vm-repeat repeats a --vm-threads run and needs --vm-threads"},
      {{"primevm",
        "--vm-threads",
        "--vm-repeat=3",
        "--vm-record-sync=/tmp/run.sync",
        "/tmp/input.prime"},
       "--vm-repeat cannot be combined with --vm-record-sync or --vm-replay-sync"},
  };
  for (const Bad &bad : cases) {
    CAPTURE(bad.expected);
    primec::Options badOptions;
    std::string badError;
    CHECK_FALSE(parsePrimevm(bad.args, badOptions, badError));
    CHECK(badError == bad.expected);
  }
  primec::Options primecRepeat;
  CHECK_FALSE(
      parsePrimec({"primec", "--emit=vm", "--vm-threads", "--vm-repeat=3", "/tmp/input.prime"},
                  primecRepeat,
                  error));
  CHECK(error == "--vm-repeat is a primevm flag");
}

TEST_CASE("--prove-jobs parses non-negative integers and rejects invalid values") {
  primec::Options defaults;
  std::string error;
  REQUIRE(parsePrimec({"primec", "--prove", "/tmp/input.prime"}, defaults, error));
  CHECK(defaults.proveJobs == 0);

  primec::Options explicitZero;
  REQUIRE(parsePrimec(
      {"primec", "--prove", "--prove-jobs", "0", "/tmp/input.prime"}, explicitZero, error));
  CHECK(explicitZero.proveJobs == 0);

  primec::Options spaceForm;
  REQUIRE(parsePrimec(
      {"primec", "--prove", "--prove-jobs", "4", "/tmp/input.prime"}, spaceForm, error));
  CHECK(spaceForm.proveJobs == 4);

  primec::Options equalsForm;
  REQUIRE(
      parsePrimec({"primec", "--prove", "--prove-jobs=8", "/tmp/input.prime"}, equalsForm, error));
  CHECK(equalsForm.proveJobs == 8);

  for (const std::vector<std::string> &badArgs : std::vector<std::vector<std::string>>{
           {"primec", "--prove", "--prove-jobs", "-1", "/tmp/input.prime"},
           {"primec", "--prove", "--prove-jobs=-1", "/tmp/input.prime"},
           {"primec", "--prove", "--prove-jobs", "abc", "/tmp/input.prime"},
           {"primec", "--prove", "--prove-jobs=4x", "/tmp/input.prime"},
           {"primec", "--prove", "--prove-jobs=", "/tmp/input.prime"},
           {"primec", "--prove", "--prove-jobs", "+2", "/tmp/input.prime"},
           {"primec", "--prove", "--prove-jobs", "4294967296", "/tmp/input.prime"},
           {"primec", "--prove", "/tmp/input.prime", "--prove-jobs"},
       }) {
    primec::Options badOptions;
    std::string badError;
    CHECK_FALSE(parsePrimec(badArgs, badOptions, badError));
    CHECK_FALSE(badError.empty());
  }
}
