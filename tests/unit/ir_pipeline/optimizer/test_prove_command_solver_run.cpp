#include "ProveTestSupport.h"

#include "third_party/doctest.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.ir.prove_command_run");

// The solver half of `primec --prove` against the stand-in solver: how answers become lines, the exit status and the
// diagnostics. The real solver tests are in test_prove_solver.cpp.

using namespace prove_test;

TEST_CASE("--prove without a solver says how to get the verification conditions") {
  const RunResult result =
      runCommand("PATH=/nonexistent ./primec --prove '" + fixture("index_of_max.prime") + "'");
  CHECK(result.exitCode == 2);
  CHECK(has(result.err, "primec --prove: no SMT solver found on PATH (looked for z3 and cvc5)"));
  CHECK(has(result.err, "--emit-smt"));
}

TEST_CASE("--prove-solver names the solver, and a missing one is reported") {
  const RunResult result = prove("index_of_max.prime", "--prove-solver /nonexistent/solver");
  CHECK(result.exitCode == 2);
  CHECK(has(result.err, "no SMT solver found for /nonexistent/solver"));
}

TEST_CASE("every obligation the solver proves is a proved line") {
  const RunResult result = prove("index_of_max.prime", fakeSolverFlags());
  CHECK(result.exitCode == 0);
  CHECK(
      has(result.out, "proved /index_of_max: invariant-entry: invariant(less_equal(0i32, best))"));
  CHECK(has(result.out, "proved /index_of_max: ensure: ensure(less_than(result, count(values)))"));
  CHECK(has(result.out, "15 obligations: 15 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("a sat answer is a failed obligation and the exit status 1") {
  const RunResult result =
      runCommand("PROVE_FAKE_ANSWER=sat ./primec --prove " + fakeSolverFlags() + " '" +
                 fixture("index_of_max.prime") + "'");
  CHECK(result.exitCode == 1);
  CHECK(
      has(result.out, "failed /index_of_max: invariant-entry: invariant(less_equal(0i32, best))"));
  CHECK(has(result.out, "15 obligations: 14 proved, 1 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("an unknown answer is its own status") {
  const RunResult result =
      runCommand("PROVE_FAKE_ANSWER=unknown ./primec --prove " + fakeSolverFlags() + " '" +
                 fixture("index_of_max.prime") + "'");
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "unknown /index_of_max: invariant-entry:"));
  CHECK(has(result.out, "14 proved, 0 failed, 1 unknown, 0 unsupported\n"));
}

TEST_CASE("a solver that answers too little is a tool error") {
  const RunResult result =
      runCommand("PROVE_FAKE_ANSWER=silent ./primec --prove " + fakeSolverFlags() + " '" +
                 fixture("index_of_max.prime") + "'");
  CHECK(result.exitCode == 2);
  CHECK(has(result.err, "gave 0 answers for 19 obligations of /index_of_max"));
}

TEST_CASE("the failed obligation is a diagnostic that points at its source") {
  const RunResult result =
      runCommand("PROVE_FAKE_ANSWER=sat ./primec --prove --emit-diagnostics " + fakeSolverFlags() +
                 " '" + fixture("index_of_max.prime") + "'");
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"message\":\"not proved: invariant(less_equal(0i32, best))\""));
  CHECK(has(result.err, "\"function: /index_of_max\""));
  CHECK(has(result.err, "\"obligation: invariant-entry\""));
  CHECK(has(result.err,
            "\"primary_span\":{\"file\":\"" + fixture("index_of_max.prime") +
                "\",\"line\":12,\"column\":8"));
}

TEST_CASE("an assume is listed as a reason the proof relies on") {
  const RunResult result = proveSource("assume/app.prime",
                                       R"([i32 pure prove ensure(result > 0)]
positive([i32] x) {
  assume("the caller passes a positive number", x > 0)
  return(x)
}

[i32]
main() {
  return(0)
}
)",
                                       fakeSolverFlags());
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "assumed /positive: the caller passes a positive number\n"));
}

TEST_CASE("a call is proved against the contract of the function it calls") {
  const RunResult result =
      proveSource("callee/app.prime",
                  R"([i32 pure prove require(a >= 0, a < 1000) ensure(result == a + a)]
twice([i32] a) {
  return(a + a)
}

[i32 pure prove ensure(result >= 0)]
quad([i32] x) {
  return(twice(twice(x)))
}

[i32]
main() {
  return(0)
}
)",
                  "--emit-smt");
  CHECK(result.exitCode == 0);
  // The caller owes the callee's precondition, and gets its postcondition for the value it returns.
  CHECK(has(result.out, "(require): precondition of /twice: greater_equal(a, 0i32)\n"));
  CHECK(has(result.out, "(require): precondition of /twice: less_than(a, 1000i32)\n"));
  CHECK(has(result.out, "(declare-const result_twice (_ BitVec 32))\n"));
  CHECK(has(result.out, "(declare-const result_twice_1 (_ BitVec 32))\n"));
}

TEST_CASE("structs, enums, arrays, calls and quantifiers are all read by the prover") {
  const RunResult result = prove("data_types.prime", fakeSolverFlags());
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "proved /swapped: ensure: ensure(equal(result.x(), p.y()))"));
  CHECK(has(result.out, "0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("--prove-jobs produces deterministic output and populates proof cache") {
  const std::string source = R"([i32 pure prove require(x >= 0) ensure(result >= 0)]
f_a([i32] x) {
  return(x)
}

[i32 pure prove require(x >= 0, x < 100) ensure(result >= 1)]
f_b([i32] x) {
  return(x + 1)
}

[i32 pure prove require(x > 0, x < 50) ensure(result > 1)]
f_c([i32] x) {
  return(x + 1)
}

[i32 pure prove require(x >= 0, x < 20) ensure(result >= 2)]
f_d([i32] x) {
  return(x + 2)
}

[i32]
main() {
  return(0)
}
)";
  const std::string path = writeSource("prove/parallel_fake/app.prime", source);
  const std::filesystem::path dir = std::filesystem::path(path).parent_path();
  const std::filesystem::path cacheDir = dir / ".ps" / "proof-cache";

  std::error_code ec;
  std::filesystem::remove_all(dir / ".ps", ec);
  const RunResult serial =
      runCommand("./primec --prove --prove-jobs 1 " + fakeSolverFlagsCached() + " '" + path + "'");
  CHECK(serial.exitCode == 0);

  std::filesystem::remove_all(dir / ".ps", ec);
  const RunResult parallel =
      runCommand("./primec --prove --prove-jobs 4 " + fakeSolverFlagsCached() + " '" + path + "'");
  CHECK(parallel.exitCode == serial.exitCode);
  CHECK(parallel.out == serial.out);
  CHECK(parallel.err == serial.err);

  size_t answerFiles = 0;
  size_t tempFiles = 0;
  if (std::filesystem::is_directory(cacheDir, ec)) {
    for (const auto &entry : std::filesystem::directory_iterator(cacheDir)) {
      const std::string name = entry.path().filename().string();
      if (name.find(".tmp") != std::string::npos) {
        ++tempFiles;
      } else if (entry.path().extension() == ".answers") {
        ++answerFiles;
      }
    }
  }
  CHECK(answerFiles == 4);
  CHECK(tempFiles == 0);
}

TEST_SUITE_END();
