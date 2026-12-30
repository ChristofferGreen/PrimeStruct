#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/backend/IrToOptCppShards.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/support/ProcessRunner.h"
#include "tests/support/TestScratch.h"
#include "third_party/doctest.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.optexe");

namespace {

struct EnvGuard {
  std::string name;
  bool hadValue = false;
  std::string oldValue;

  EnvGuard(const std::string &varName, const char *newValue) : name(varName) {
    const char *prev = std::getenv(name.c_str());
    if (prev != nullptr) {
      hadValue = true;
      oldValue = prev;
    }
    if (newValue != nullptr) {
      setenv(name.c_str(), newValue, 1);
    } else {
      unsetenv(name.c_str());
    }
  }

  ~EnvGuard() {
    if (hadValue) {
      setenv(name.c_str(), oldValue.c_str(), 1);
    } else {
      unsetenv(name.c_str());
    }
  }
};

primec::SsaFunction makeDummySsaFunction(const std::string &name, size_t instructionCount) {
  primec::SsaFunction fn;
  fn.name = name;
  fn.returnType = primec::SsaType::I32;
  primec::SsaBlock block;
  for (size_t i = 0; i < instructionCount; ++i) {
    primec::SsaInstruction inst;
    inst.kind = primec::SsaInstructionKind::Op;
    inst.op = primec::IrOpcode::PushI32;
    block.instructions.push_back(inst);
  }
  fn.blocks.push_back(block);
  return fn;
}

std::string readTextFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

int shellExitCode(int status) {
#if defined(__unix__) || defined(__APPLE__)
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  return status;
#endif
}

struct CliRunResult {
  int exitCode = -1;
  std::string out;
  std::string err;
};

CliRunResult runShellCommand(const std::string &cmd, const std::filesystem::path &stem) {
  const std::filesystem::path outPath = stem.string() + ".stdout";
  const std::filesystem::path errPath = stem.string() + ".stderr";
  const int status =
      std::system((cmd + " > '" + outPath.string() + "' 2> '" + errPath.string() + "'").c_str());
  return {shellExitCode(status), readTextFile(outPath), readTextFile(errPath)};
}

std::filesystem::path shardScratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("optexe_sharded/" + name);
  std::filesystem::create_directories(path.parent_path());
  return path;
}

} // namespace

TEST_CASE("optexe shard partition balances instruction counts") {
  primec::SsaModule module;
  module.entryIndex = 0;
  const std::vector<size_t> counts = {100, 10, 50, 20, 30, 10};
  for (size_t i = 0; i < counts.size(); ++i) {
    module.functions.push_back(makeDummySsaFunction("f" + std::to_string(i), counts[i]));
  }

  const auto buckets = primec::partitionFunctionsForShards(module, 3);
  REQUIRE(buckets.size() == 3);

  std::set<size_t> seen;
  size_t maxLoad = 0;
  for (const auto &bucket : buckets) {
    CHECK(!bucket.empty());
    size_t load = 0;
    for (const size_t fnIndex : bucket) {
      CHECK(seen.insert(fnIndex).second);
      load += primec::ssaFunctionInstructionCount(module.functions[fnIndex]);
    }
    maxLoad = std::max(maxLoad, load);
  }
  CHECK(seen.size() == counts.size());
  // Greedy LPT places 100 alone, 50+10+10=70, 30+20=50 => maxLoad == 100.
  CHECK(maxLoad == 100);

  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", nullptr);
    CHECK(primec::resolveOptExeShardCount(module) == 1);
  }
  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", "1");
    CHECK(primec::resolveOptExeShardCount(module) == 1);
  }
  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", "4");
    CHECK(primec::resolveOptExeShardCount(module) == 4);
  }
  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", "99");
    CHECK(primec::resolveOptExeShardCount(module) == counts.size());
  }
}

TEST_CASE("optexe sharded emission matches single-TU across calls, strings, and structs") {
  const std::filesystem::path srcPath = shardScratch("multi_fn.prime");
  {
    std::ofstream out(srcPath);
    out << R"(import /std/math/*

[struct]
Pair() {
  [i32] a{0}
  [i32] b{0}
}

[return<i32>]
fn_a([i32] x) {
  return(plus(multiply(x, 3), 1))
}

[return<i32>]
fn_b([i32] x) {
  return(minus(fn_a(x), 2))
}

[return<i32>]
fn_c([i32] x) {
  return(plus(fn_b(x), fn_a(plus(x, 1))))
}

[return<i32>]
fn_d([i32] x) {
  [Pair] p{Pair(x, fn_c(x))}
  return(plus(p.a, p.b))
}

[return<i32>]
fn_e([i32] x) {
  [i32 mut] acc{0}
  for([i32 mut] i{0}; less_than(i, x); assign(i, plus(i, 1))) {
    assign(acc, plus(acc, fn_d(i)))
  }
  return(acc)
}

[return<i32>]
fn_f([i32] x) {
  return(plus(fn_e(x), 7))
}

[return<i32> effects(io_out)]
main() {
  print_line("sharded-start"utf8)
  [i32] r{fn_f(5)}
  print_line(r)
  print_line("sharded-end"utf8)
  return(0)
}
)";
  }

  const std::filesystem::path primecBin = "./primec";
  for (const int optLevel : {0, 2}) {
    const std::string tag = "O" + std::to_string(optLevel);
    const std::filesystem::path singleBin = shardScratch("single_" + tag + ".bin");
    const std::filesystem::path shardBin = shardScratch("sharded_" + tag + ".bin");

    const std::string singleCmd = "PRIMESTRUCT_OPTEXE_SHARDS=1 '" + primecBin.string() +
                                  "' --emit=optexe -O" + std::to_string(optLevel) + " '" +
                                  srcPath.string() + "' -o '" + singleBin.string() + "'";
    const CliRunResult singleBuild = runShellCommand(singleCmd, shardScratch("build_single_" + tag));
    INFO("single build err: " << singleBuild.err);
    REQUIRE(singleBuild.exitCode == 0);

    const std::string shardCmd = "PRIMESTRUCT_OPTEXE_SHARDS=4 '" + primecBin.string() +
                                 "' --emit=optexe -O" + std::to_string(optLevel) + " '" +
                                 srcPath.string() + "' -o '" + shardBin.string() + "'";
    const CliRunResult shardBuild = runShellCommand(shardCmd, shardScratch("build_shard_" + tag));
    INFO("sharded build err: " << shardBuild.err);
    REQUIRE(shardBuild.exitCode == 0);

    const CliRunResult singleRun =
        runShellCommand("'" + singleBin.string() + "'", shardScratch("run_single_" + tag));
    const CliRunResult shardRun =
        runShellCommand("'" + shardBin.string() + "'", shardScratch("run_shard_" + tag));
    CHECK(shardRun.exitCode == singleRun.exitCode);
    CHECK(shardRun.out == singleRun.out);
    CHECK(shardRun.out.find("sharded-start\n") != std::string::npos);
    CHECK(shardRun.out.find("sharded-end\n") != std::string::npos);
  }
}

TEST_SUITE_END();
