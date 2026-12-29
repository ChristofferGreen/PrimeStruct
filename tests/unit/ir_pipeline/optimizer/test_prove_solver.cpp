#include "ProveTestSupport.h"

#include "third_party/doctest.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.ir.prove_solver");

// `primec --prove` with a real SMT solver (z3, or cvc5, on PATH). CTest runs this suite through
// scripts/dev/run_with_smt_solver.sh, which ends the entry as skipped, with the reason, when no solver is installed; a
// run of the doctest binary itself skips each case with the same message.

using namespace prove_test;

namespace {

bool solverMissing() {
  const RunResult probe = prove("index_of_max.prime");
  return probe.exitCode == 2 && has(probe.err, "no SMT solver found");
}

#define REQUIRE_SOLVER_OR_SKIP()                                                                   \
  if (solverMissing()) {                                                                           \
    MESSAGE("skipped: no SMT solver (z3 or cvc5) on PATH; install one to run the proofs of "       \
            "primec --prove");                                                                     \
    return;                                                                                        \
  }

} // namespace

TEST_CASE("the solver discharges index_of_max") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("index_of_max.prime");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "15 obligations: 15 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("the solver discharges binary_search") {
  REQUIRE_SOLVER_OR_SKIP();
  // z3 5.3.3 leaves the `decreases` obligation unknown at the default rlimit 5000000, so raise the budget here.
  const RunResult result = prove("binary_search.prime", "--prove-rlimit 20000000");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "22 obligations: 22 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("the solver discharges extended_constructs") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("extended_constructs.prime");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "10 obligations: 10 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("the solver discharges reverse_in_place and reverse_is_involution") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("reverse_in_place.prime", "--prove-rlimit 20000000");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "proved /reverse_is_involution: check:"));
  CHECK(has(result.out, "20 obligations: 20 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("the solver discharges fill_range with modifies range framing") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("fill_range.prime");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "proved /fill_range: frame: modifies frame for /fill_range: values"));
  CHECK(has(result.out, "20 obligations: 20 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("the solver rejects a broken reverse contract and involution check") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("reverse_broken.prime");
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "failed /broken_involution: check:"));
  CHECK(has(result.out, "failed /broken_reverse: ensure:"));
}

TEST_CASE("the solver rejects the off-by-one binary search") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("binary_search_off_by_one.prime");
  CHECK(result.exitCode == 1);
  const std::string line = lineContaining(result.out, "invariant(less_than(hi, count(values)))");
  CHECK_FALSE(line.empty());
  CHECK_FALSE(has(line, "proved /binary_search: invariant-entry"));
}

TEST_CASE("the solver rejects the (lo + hi) / 2 midpoint") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("binary_search_midpoint_overflow.prime");
  CHECK(result.exitCode == 1);
  const std::string line = lineContaining(result.out, "index of at(values, mid) is in bounds");
  CHECK_FALSE(has(line, "proved /binary_search: bounds"));
}

TEST_CASE("the solver rejects a loop without a decreases clause") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("binary_search_no_decreases.prime");
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "failed /binary_search: termination: the loop has no decreases clause"));
}

TEST_CASE("the solver finds a contradictory require and a tautological ensure") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult contradictory =
      proveSource("vacuity_real/contradictory/app.prime",
                  R"([i32 pure prove require(x > 0, x < 0) ensure(result > 0)]
never([i32] x) {
  return(x)
}

[i32]
main() {
  return(0)
}
)");
  CHECK(contradictory.exitCode == 1);
  CHECK(has(contradictory.out, "vacuous /never: vacuity-require:"));
  const RunResult tautology =
      proveSource("vacuity_real/tautology/app.prime", R"([i32 pure prove ensure(true)]
anything([i32] x) {
  return(x)
}

[i32]
main() {
  return(0)
}
)");
  CHECK(tautology.exitCode == 0);
  CHECK(has(tautology.out, "warning /anything: vacuity-ensure:"));
}

TEST_CASE("the solver finds no vacuity in the fixtures") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult result = prove("binary_search.prime");
  CHECK_FALSE(has(result.out, "vacuous "));
  CHECK_FALSE(has(result.out, "warning "));
}

TEST_CASE("the solver's models are replayed and classified under --emit-diagnostics") {
  // Exercise Z3's `push canceled` response form without requiring a live solver, and verify genuine SMT errors still
  // fail with exit 2.
  const RunResult fakePushCanceled =
      runCommand("PROVE_FAKE_ANSWER=push-canceled PROVE_FAKE_REASON=canceled ./primec --prove "
                 "--prove-no-cache "
                 "--emit-diagnostics " +
                 fakeSolverFlags() + " '" + fixture("index_of_max.prime") + "'");
  CHECK(fakePushCanceled.exitCode == 1);
  CHECK_FALSE(has(fakePushCanceled.err, "rejected the script"));
  CHECK(
      has(fakePushCanceled.out, "15 obligations: 0 proved, 0 failed, 15 unknown, 0 unsupported\n"));
  CHECK(has(fakePushCanceled.err, "\"class\":\"solver_timeout\""));
  CHECK(has(fakePushCanceled.err, "\"reason\":\"canceled\""));

  const RunResult fakeSyntaxError =
      runCommand("PROVE_FAKE_ANSWER=syntax-error ./primec --prove --prove-no-cache " +
                 fakeSolverFlags() + " '" + fixture("index_of_max.prime") + "'");
  CHECK(fakeSyntaxError.exitCode == 2);
  CHECK(has(fakeSyntaxError.err, "rejected the script"));
  CHECK(has(fakeSyntaxError.err, "unexpected token"));

  REQUIRE_SOLVER_OR_SKIP();
  // TODO-7726: the models of a real z3 or cvc5 (the parser was written against the documented forms, never run on one).
  const RunResult midpoint = prove("midpoint_i8.prime", "--emit-diagnostics");
  CHECK(midpoint.exitCode == 1);
  CHECK(has(midpoint.err, "\"class\":\"counterexample_confirmed\""));
  CHECK(has(midpoint.err, "\"vm_verified\":true"));
  CHECK_FALSE(has(midpoint.err, "model_problem"));
  const RunResult weak = prove("index_of_max_weak.prime", "--emit-diagnostics");
  CHECK(weak.exitCode == 1);
  CHECK(has(weak.err, "\"class\":\"invariant_too_weak\""));
  CHECK(has(weak.err, "\"unconstrained_locals\":[\"best\"]"));
  CHECK_FALSE(has(weak.err, "model_problem"));
  const RunResult callee = prove("callee_underspecified.prime", "--emit-diagnostics");
  CHECK(has(callee.err, "\"class\":\"callee_contract_insufficient\""));
  CHECK(has(callee.err, "\"callee\":\"/clamp_positive\""));
  // A small budget makes the quantified obligations of binary_search `unknown`.
  const RunResult timeout = prove("binary_search.prime", "--emit-diagnostics --prove-rlimit 100");
  CHECK(has(timeout.err, "\"class\":\"solver_timeout\""));
  // z3 5.3.3 cancels inside `(push 1)` for tiny budgets (e.g. rlimit 1); treat that as `unknown` / `solver_timeout`.
  const RunResult tinyBudget = prove("binary_search.prime", "--emit-diagnostics --prove-rlimit 1");
  CHECK(tinyBudget.exitCode == 1);
  CHECK_FALSE(has(tinyBudget.err, "rejected the script"));
  CHECK(has(tinyBudget.err, "\"class\":\"solver_timeout\""));
  CHECK(has(tinyBudget.err, "\"reason\":\"canceled\""));
}

TEST_CASE("parallel --prove-jobs 4 matches --prove-jobs 1 with real solver and populates cache") {
  REQUIRE_SOLVER_OR_SKIP();
  const std::string source = R"([i32 pure prove require(x >= 0, x < 100) ensure(result >= 0)]
id_bounded([i32] x) {
  return(x)
}

[i32 pure prove require(x >= 0, x < 100) ensure(result == x + 1)]
inc_bounded([i32] x) {
  return(x + 1)
}

[i32 pure prove require(x > 0, x < 100) ensure(result == x - 1)]
dec_bounded([i32] x) {
  return(x - 1)
}

[i32 pure prove require(x >= 0, x < 50) ensure(result >= x)]
double_bounded([i32] x) {
  return(x + x)
}

[i32]
main() {
  return(0)
}
)";
  const std::string path = writeSource("prove/parallel_real/app.prime", source);
  const std::filesystem::path dir = std::filesystem::path(path).parent_path();
  const std::filesystem::path cacheDir = dir / ".ps" / "proof-cache";

  std::error_code ec;
  std::filesystem::remove_all(dir / ".ps", ec);
  const RunResult serial = runCommand("./primec --prove --prove-jobs 1 '" + path + "'");
  CHECK(serial.exitCode == 0);
  CHECK(has(serial.out, "0 failed, 0 unknown, 0 unsupported\n"));

  std::filesystem::remove_all(dir / ".ps", ec);
  const RunResult parallel = runCommand("./primec --prove --prove-jobs 4 '" + path + "'");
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

TEST_CASE("the solver discharges RingHeader struct invariants and rejects violations") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult good = prove("ring_header.prime");
  CHECK_MESSAGE(good.exitCode == 0, good.out, "\n", good.err);
  CHECK(has(good.out, "0 failed, 0 unknown, 0 unsupported\n"));
  CHECK(has(good.out, "proved /RingHeader/wrap_index: divisor:"));
  CHECK(has(good.out, "proved /RingHeader/advance: invariant:"));
  CHECK(has(good.out, "proved /make_ring: invariant:"));

  const RunResult bad = prove("ring_header_broken.prime");
  CHECK(bad.exitCode == 1);
  CHECK(has(bad.out, "failed /bad_ring: invariant:"));
  CHECK(has(bad.out, "failed /RingHeader/overflow_len: invariant:"));
}

TEST_CASE("the solver verifies refinement type aliases and rejects violations") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult good = prove("refinement_positive.prime");
  CHECK_MESSAGE(good.exitCode == 0, good.out, "\n", good.err);
  CHECK(has(good.out, "0 failed, 0 unknown, 0 unsupported\n"));
  CHECK(has(good.out, "proved /inc_positive: refinement:"));
  CHECK(has(good.out, "proved /inc_positive: ensure:"));

  const RunResult bad = prove("refinement_positive_broken.prime");
  CHECK(bad.exitCode == 1);
  CHECK(has(bad.out, "failed /bad_positive: refinement:"));
}

TEST_CASE("the solver verifies inductive lemmas and rejects false lemmas") {
  REQUIRE_SOLVER_OR_SKIP();
  const RunResult good = prove("lemma_example.prime");
  CHECK_MESSAGE(good.exitCode == 0, good.out, "\n", good.err);
  CHECK(has(good.out, "0 failed, 0 unknown, 0 unsupported\n"));
  CHECK(has(good.out, "proved /non_neg_lemma: ensure:"));
  CHECK(has(good.out, "proved /use_lemma: ensure:"));

  const RunResult bad = prove("lemma_broken.prime");
  CHECK(bad.exitCode == 1);
  CHECK(has(bad.out, "failed /false_lemma: ensure:"));
}

TEST_SUITE_END();
