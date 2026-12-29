#include "ProveTestSupport.h"

#include "third_party/doctest.h"

#include <regex>
#include <string>

TEST_SUITE_BEGIN("primestruct.ir.prove_diagnose");

// `primec --prove --emit-diagnostics`: the four classes of proof diagnostic (counterexample_confirmed,
// invariant_too_weak, callee_contract_insufficient, solver_timeout). No SMT solver is needed: the stand-in solver
// (tests/fixtures/prove/fake_solver.sh) answers `sat` or `unknown` for the checks PROVE_FAKE_SAT and PROVE_FAKE_UNKNOWN
// name, and prints the canned model tests/fixtures/prove/models/<set>/<N>.model for `(get-model)`. The models are written
// the way z3 and cvc5 print them; the VM replay is real. The real-solver confirmation is part of TODO-8009.

using namespace prove_test;

namespace {

// The `N` of the first `; obligation N (kind): ...description...` line of the script of a fixture.
int obligationNumber(const std::string &fixtureName, const std::string &needle) {
  const RunResult result = runCommand("./primec --prove --emit-smt '" + fixture(fixtureName) + "'");
  const std::regex line("; obligation ([0-9]+) \\([a-z-]+\\): [^\n]*");
  for (std::sregex_iterator it(result.out.begin(), result.out.end(), line), end; it != end; ++it) {
    if (it->str().find(needle) != std::string::npos) {
      return std::stoi((*it)[1].str());
    }
  }
  return -1;
}

// `--prove --emit-diagnostics` on a fixture with the stand-in solver; `env` is its knobs. The JSON is on `err`.
RunResult diagnose(const std::string &fixtureName, const std::string &env, const std::string &flags = "") {
  return runCommand(env + " ./primec --prove --emit-diagnostics " + flags + " " + fakeSolverFlags() + " '" +
                    fixture(fixtureName) + "'");
}

std::string answers(int sat, const std::string &modelSet) {
  return "PROVE_FAKE_SAT=" + std::to_string(sat) + " PROVE_FAKE_MODELS='" + fixture("models/" + modelSet) + "'";
}

} // namespace

TEST_CASE("an i8 midpoint overflow is a confirmed counterexample with concrete inputs") {
  const int ensure = obligationNumber("midpoint_i8.prime", "ensure(greater_equal(result, 0i8))");
  REQUIRE(ensure > 0);
  const RunResult result = diagnose("midpoint_i8.prime", answers(ensure, "midpoint_i8"));
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"proof\":{\"class\":\"counterexample_confirmed\",\"function\":\"/midpoint\""));
  CHECK(has(result.err, "\"vm_verified\":true"));
  CHECK(has(result.err, "\"inputs\":[{\"name\":\"lo\",\"type\":\"i8\",\"value\":100},"
                        "{\"name\":\"hi\",\"type\":\"i8\",\"value\":100}]"));
  CHECK(has(result.err, "\"vm\":{\"status\":\"failed\",\"message\":\"ensure contract failed on /midpoint"));
  // The execution trace: the places of the source the run went through, ending at the return that broke the contract.
  CHECK(has(result.err, "\"trace\":[{\"line\":"));
  CHECK(has(result.err, "\"message\":\"not proved: ensure(greater_equal(result, 0i8))\""));
  CHECK(has(result.err, "\"diagnosis: counterexample_confirmed: ensure(greater_equal(result, 0i8)) fails for lo = 100, hi = 100"));
  // The text output is the one it always was.
  CHECK(has(result.out, "failed /midpoint: ensure: ensure(greater_equal(result, 0i8))"));
  CHECK_FALSE(has(result.out, "counterexample"));
}

TEST_CASE("a missing invariant is invariant_too_weak and lists the free local") {
  const int bounds = obligationNumber("index_of_max_weak.prime", "index of at(values, best) is in bounds");
  REQUIRE(bounds > 0);
  const RunResult result = diagnose("index_of_max_weak.prime", answers(bounds, "index_of_max_weak"));
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"proof\":{\"class\":\"invariant_too_weak\",\"function\":\"/index_of_max\""));
  CHECK(has(result.err, "\"vm_verified\":false"));
  CHECK(has(result.err, "\"unconstrained_locals\":[\"best\"]"));
  // The inductive state the solver found: best is -1 although the invariants hold.
  CHECK(has(result.err, "{\"name\":\"best\",\"symbol\":\"best\",\"value\":-1,\"bits\":\"0xffffffff\"}"));
  // The VM ran the function on the parameters of the model and found nothing: the program is right, the proof is weak.
  CHECK(has(result.err, "\"vm\":{\"status\":\"passed\""));
  CHECK(has(result.err, "\"inputs\":[{\"name\":\"values\",\"type\":\"vector<i32>\",\"value\":[0,0]}]"));
}

TEST_CASE("an under-specified callee is callee_contract_insufficient and is named") {
  const int ensure = obligationNumber("callee_underspecified.prime", "ensure(equal(result, x))");
  REQUIRE(ensure > 0);
  const RunResult result = diagnose("callee_underspecified.prime", answers(ensure, "callee_underspecified"));
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"proof\":{\"class\":\"callee_contract_insufficient\",\"function\":\"/bump\""));
  CHECK(has(result.err, "\"callee\":\"/clamp_positive\",\"callees\":[\"/clamp_positive\"]"));
  CHECK(has(result.err, "\"missing_ensure\":\"ensure(equal(result, x))\""));
  // The real callee returns x, so the VM does not fail: the contract of the callee is what falls short.
  CHECK(has(result.err, "\"vm\":{\"status\":\"passed\""));
  CHECK(has(result.err, "add an ensure to /clamp_positive"));
}

TEST_CASE("an unknown answer is solver_timeout and names the vc and its hotspots") {
  const int preserved = obligationNumber("binary_search.prime", "invariant-preserved): invariant(forall(k, 0i32, lo)");
  REQUIRE(preserved > 0);
  const RunResult result = diagnose("binary_search.prime", "PROVE_FAKE_UNKNOWN=" + std::to_string(preserved) +
                                                             " PROVE_FAKE_REASON=canceled");
  CHECK(result.exitCode == 1);
  CHECK(has(result.err, "\"proof\":{\"class\":\"solver_timeout\",\"function\":\"/binary_search\",\"obligation\":{\"number\":" +
                            std::to_string(preserved) + ",\"kind\":\"invariant-preserved\""));
  CHECK(has(result.err, "\"rlimit\":10000000,\"reason\":\"canceled\",\"budget_exhausted\":true"));
  CHECK(has(result.err, "\"hotspots\":[{\"kind\":\"quantifier\",\"term\":\"(forall ((q_k_"));
  // The quantifier of the failed check is listed first, and the ones of the contract before it follow.
  CHECK(has(result.err, "\"in_check\":true},{\"kind\":\"quantifier\""));
  CHECK(has(result.err, "(forall ((q_a (_ BitVec 32)))"));
  CHECK_FALSE(has(result.err, "\"vm_verified\""));
  // A solver that gives up for another reason did not run out of budget.
  const RunResult incomplete = diagnose("binary_search.prime", "PROVE_FAKE_UNKNOWN=" + std::to_string(preserved) +
                                                                  " PROVE_FAKE_REASON='(incomplete quantifiers)'");
  CHECK(has(incomplete.err, "\"reason\":\"incomplete quantifiers\",\"budget_exhausted\":false"));
}

TEST_CASE("a model is read in the forms z3 and cvc5 print arrays") {
  const int ensure = obligationNumber("first_element.prime", "ensure(greater_equal(result, 0i32))");
  REQUIRE(ensure > 0);
  for (const char *form : {"cvc5", "z3_lambda", "z3_asarray"}) {
    CAPTURE(form);
    const RunResult result = diagnose("first_element.prime", answers(ensure, std::string("first_element_") + form));
    CHECK(has(result.err, "\"class\":\"counterexample_confirmed\""));
    CHECK(has(result.err, "\"vm_verified\":true"));
    CHECK(has(result.err, "\"inputs\":[{\"name\":\"values\",\"type\":\"vector<i32>\",\"value\":[-5,9]}]"));
    CHECK_FALSE(has(result.err, "model_problem"));
  }
}

TEST_CASE("a model form that is not understood is reported and not guessed") {
  const int ensure = obligationNumber("first_element.prime", "ensure(greater_equal(result, 0i32))");
  REQUIRE(ensure > 0);
  const RunResult result = diagnose("first_element.prime", answers(ensure, "first_element_unreadable"));
  CHECK(result.exitCode == 1);
  // The array counts as all zeros, the VM does not fail on it, and the diagnostic says what it could not read.
  CHECK(has(result.err, "\"vm_verified\":false"));
  CHECK(has(result.err, "\"model_problem\":\"values = (bvmul x!1 #x00000003)\""));
}

TEST_CASE("a model too large to replay is a diagnosis without a VM run") {
  // Check 12 is the `bounds` check of `values[mid]` in the loop body (check 7 is the one before the loop).
  const int inLoop = 12;
  const RunResult result = diagnose("binary_search_midpoint_overflow.prime", answers(inLoop, "binary_search_overflow"));
  CHECK(has(result.err, "\"obligation\":{\"number\":12,\"kind\":\"bounds\""));
  CHECK(has(result.err, "\"class\":\"invariant_too_weak\""));
  CHECK(has(result.err, "\"unconstrained_locals\":[\"hi\",\"lo\"]"));
  CHECK(has(result.err, "\"vm\":{\"status\":\"not_run\",\"message\":\"the model has a sequence of 1073741826 elements; "
                        "a replay takes at most 6\""));
  CHECK(has(result.err, "a real defect is not ruled out"));
}

TEST_CASE("the diagnostics are valid JSON and the same on every run") {
  const int ensure = obligationNumber("midpoint_i8.prime", "ensure(greater_equal(result, 0i8))");
  REQUIRE(ensure > 0);
  const RunResult first = diagnose("midpoint_i8.prime", answers(ensure, "midpoint_i8"));
  const RunResult second = diagnose("midpoint_i8.prime", answers(ensure, "midpoint_i8"));
  CHECK(first.err == second.err);
  const std::string path = writeSource("prove/diagnose/midpoint.json", first.err);
  const RunResult parsed = runCommand("python3 -c \"import json,sys; d=json.load(open(sys.argv[1])); "
                                      "assert d['diagnostics'][0]['proof']['class']=='counterexample_confirmed'\" '" + path + "'");
  CHECK(parsed.exitCode == 0);
}

TEST_CASE("without --emit-diagnostics the solver is not asked again") {
  const int ensure = obligationNumber("midpoint_i8.prime", "ensure(greater_equal(result, 0i8))");
  REQUIRE(ensure > 0);
  const std::string log = writeSource("prove/diagnose/solver.log", "");
  const RunResult result = runCommand("PROVE_FAKE_LOG='" + log + "' " + answers(ensure, "midpoint_i8") + " ./primec --prove " +
                                      fakeSolverFlags() + " '" + fixture("midpoint_i8.prime") + "'");
  CHECK(result.exitCode == 1);
  CHECK(result.err.empty());
  CHECK(countOf(readFile(log), "run") == 1);
}
