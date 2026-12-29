#include "ProveTestSupport.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.prove_vacuity");

// `primec --prove`: the vacuity checks, `--prove-strict` and the proof cache, against the stand-in solver
// (tests/fixtures/prove/fake_solver.sh answers a vacuity check `unsat` only when its query is trivially false).

using namespace prove_test;

namespace {

const char *const ContradictoryProgram = R"([i32 pure prove require(x > 0, x < 0) ensure(result > 0)]
never([i32] x) {
  return(x)
}

[i32]
main() {
  return(0)
}
)";

const char *const TautologyProgram = R"([i32 pure prove ensure(true)]
anything([i32] x) {
  return(x)
}

[i32]
main() {
  return(0)
}
)";

// A caller and the helper it calls; `helperBody` and `helperEnsure` are what the tests edit.
std::string helperProgram(const std::string &helperBody, const std::string &helperEnsure) {
  return "[i32 pure prove require(a >= 0, a < 1000) ensure(" + helperEnsure + ")]\ntwice([i32] a) {\n  return(" +
         helperBody + ")\n}\n\n[i32 pure prove require(x >= 0, x < 100) ensure(result >= 0)]\nquad([i32] x) {\n" +
         "  return(twice(twice(x)))\n}\n\n[i32]\nmain() {\n  return(0)\n}\n";
}

std::vector<std::filesystem::path> cacheFiles(const std::string &relative) {
  std::vector<std::filesystem::path> files;
  std::error_code ec;
  for (const auto &entry : std::filesystem::directory_iterator(proofCacheDir(relative), ec)) {
    files.push_back(entry.path());
  }
  return files;
}

} // namespace

TEST_CASE("a require that no input satisfies fails the vacuity check") {
  // `require(false)` itself is a compile error (a require predicate that is a false constant); a contradiction between
  // clauses is what the solver finds. The stand-in does not decide one, so it is told to answer `unsat`.
  const RunResult result =
      runCommand("PROVE_FAKE_VACUITY=unsat-require ./primec --prove --prove-no-cache " + fakeSolverFlagsCached() + " '" +
                 writeSource("prove/vacuity/contradictory/app.prime", ContradictoryProgram) + "'");
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "vacuous /never: vacuity-require: no input satisfies the require clauses of /never: "
                        "contradictory precondition"));
  CHECK(has(result.out, "vacuity: 1 contradictory preconditions, 0 tautological postconditions\n"));
  // The `ensure` of a contradictory `require` is not a tautology on top of it.
  CHECK_FALSE(has(result.out, "warning "));
  // The obligations of the body are proved as usual: nothing is wrong with them, they hold for no input.
  CHECK(has(result.out, "obligations: 1 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("an ensure that cannot fail is a warning and not a failure") {
  const RunResult result = proveSource("vacuity/tautology/app.prime", TautologyProgram, fakeSolverFlags());
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "warning /anything: vacuity-ensure: ensure(true) cannot fail: tautological postcondition"));
  CHECK(has(result.out, "vacuity: 0 contradictory preconditions, 1 tautological postconditions\n"));
  CHECK_FALSE(has(result.out, "vacuous "));
}

TEST_CASE("the vacuity findings are diagnostics with their own severity") {
  const RunResult contradictory =
      runCommand("PROVE_FAKE_VACUITY=unsat-require ./primec --prove --prove-no-cache --emit-diagnostics " +
                 fakeSolverFlagsCached() + " '" + writeSource("prove/vacuity/diagnostics_a/app.prime", ContradictoryProgram) + "'");
  CHECK(has(contradictory.err, "\"severity\":\"error\""));
  CHECK(has(contradictory.err, "\"obligation: vacuity-require\""));
  const RunResult tautology =
      proveSource("vacuity/diagnostics_b/app.prime", TautologyProgram, "--emit-diagnostics " + fakeSolverFlags());
  CHECK(has(tautology.err, "\"severity\":\"warning\""));
  CHECK(has(tautology.err, "\"obligation: vacuity-ensure\""));
}

TEST_CASE("a vacuity check the solver cannot decide is a warning") {
  const RunResult result =
      runCommand("PROVE_FAKE_VACUITY=unknown ./primec --prove --prove-no-cache " + fakeSolverFlagsCached() + " '" +
                 writeSource("prove/vacuity/undecided/app.prime", ContradictoryProgram) + "'");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "warning /never: vacuity-require: could not decide whether require clauses of /never can hold"));
  CHECK_FALSE(has(result.out, "vacuous "));
}

TEST_CASE("a sound contract has no vacuity finding") {
  const RunResult result = prove("index_of_max.prime", fakeSolverFlags());
  CHECK(result.exitCode == 0);
  CHECK_FALSE(has(result.out, "vacuous "));
  CHECK_FALSE(has(result.out, "warning "));
  CHECK_FALSE(has(result.out, "vacuity:"));
}

TEST_CASE("the vacuity queries are in the script after the obligations of the body") {
  const RunResult result = proveSource("vacuity/golden/app.prime", TautologyProgram, "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(result.out == readFile(fixture("vacuity_tautology.smt2")));
  const RunResult contradictory = proveSource("vacuity/golden_b/app.prime", ContradictoryProgram, "--emit-smt");
  CHECK(contradictory.out == readFile(fixture("vacuity_contradictory.smt2")));
}

TEST_CASE("--prove-strict rejects every assume") {
  const RunResult result = proveSource("strict/assume/app.prime", R"([i32 pure prove ensure(result > 0)]
positive([i32] x) {
  assume("the caller passes a positive number", x > 0)
  return(x)
}

[i32]
main() {
  return(0)
}
)", "--prove-strict " + fakeSolverFlags());
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "rejected /positive: assume(\"the caller passes a positive number\") is not allowed with --prove-strict\n"));
  CHECK(has(result.out, "1 rejected by --prove-strict\n"));
  CHECK_FALSE(has(result.out, "proved "));
}

TEST_CASE("--prove-strict rejects a bounded proof") {
  const RunResult result = proveSource("strict/bounded/app.prime", R"([i32 pure prove(bounded(4)) ensure(result >= 0)]
count_up([i32] n) {
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  while(i < 3i32) {
    increment(i)
    assign(total, total + 1i32)
  }
  return(total)
}

[i32]
main() {
  return(0)
}
)", "--prove-strict " + fakeSolverFlags());
  CHECK(result.exitCode == 1);
  CHECK(has(result.out, "rejected /count_up: [prove(bounded(4))] is not allowed with --prove-strict\n"));
}

TEST_CASE("--prove-strict needs no solver to reject, and accepts a plain proof") {
  const RunResult rejected = runCommand("PATH=/nonexistent ./primec --prove --prove-strict '" +
                                        writeSource("strict/nosolver/app.prime", R"([i32 pure prove(bounded(2)) ensure(true)]
f([i32] x) {
  return(x)
}

[i32]
main() {
  return(0)
}
)") + "'");
  CHECK(rejected.exitCode == 1);
  CHECK(has(rejected.out, "is not allowed with --prove-strict"));
  const RunResult standalone = proveSource("strict/standalone_bounded/app.prime",
                                           R"([i32 pure effects(none) prove bounded(4)]
f([i32] x) {
  return(x)
}

[i32]
main() {
  return(0)
}
)",
                                           "--prove-strict " + fakeSolverFlags());
  CHECK(standalone.exitCode != 0);
  CHECK(has(standalone.err, "bounded is only valid as prove(bounded(N)), not standalone on /f"));
  const RunResult accepted = prove("index_of_max.prime", "--prove-strict " + fakeSolverFlags());
  CHECK(accepted.exitCode == 0);
  CHECK(has(accepted.out, "15 obligations: 15 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("a second run of an unchanged program is answered from .ps/proof-cache") {
  const std::string program = helperProgram("a + a", "result == a + a");
  const RunResult first = proveCached("cache/hit/app.prime", program);
  CHECK(first.exitCode == 0);
  CHECK(solverRuns("cache/hit/app.prime") == 2);
  CHECK(cacheFiles("cache/hit/app.prime").size() == 2);
  const RunResult second = proveCached("cache/hit/app.prime", program, "", false);
  CHECK(second.exitCode == 0);
  CHECK(solverRuns("cache/hit/app.prime") == 2);
  // A cached verdict reads exactly like a computed one.
  CHECK(second.out == first.out);
}

TEST_CASE("editing a helper body without changing its ensure leaves its callers cached") {
  CHECK(proveCached("cache/body/app.prime", helperProgram("a + a", "result == a + a")).exitCode == 0);
  CHECK(solverRuns("cache/body/app.prime") == 2);
  // Only the helper's own script changes: the caller is proved against `ensure(...)`, never against the body.
  CHECK(proveCached("cache/body/app.prime", helperProgram("2i32 * a", "result == a + a"), "", false).exitCode == 0);
  CHECK(solverRuns("cache/body/app.prime") == 3);
}

TEST_CASE("changing a helper's ensure is a miss for its callers") {
  CHECK(proveCached("cache/ensure/app.prime", helperProgram("a + a", "result == a + a")).exitCode == 0);
  CHECK(solverRuns("cache/ensure/app.prime") == 2);
  CHECK(proveCached("cache/ensure/app.prime", helperProgram("a + a", "result == a + a, result >= a"), "", false).exitCode == 0);
  CHECK(solverRuns("cache/ensure/app.prime") == 4);
}

TEST_CASE("a different step budget or solver version is a different cache entry") {
  const std::string program = helperProgram("a + a", "result == a + a");
  CHECK(proveCached("cache/key/app.prime", program).exitCode == 0);
  CHECK(solverRuns("cache/key/app.prime") == 2);
  const std::string path = writeSource("prove/cache/key/app.prime", program);
  const std::string log = (std::filesystem::path(path).parent_path() / "solver.log").string();
  const std::string common = "PROVE_FAKE_LOG='" + log + "' ";
  CHECK(runCommand(common + "./primec --prove --prove-rlimit 777 " + fakeSolverFlagsCached() + " '" + path + "'").exitCode == 0);
  CHECK(solverRuns("cache/key/app.prime") == 4);
  CHECK(runCommand(common + "PROVE_FAKE_VERSION=2 ./primec --prove " + fakeSolverFlagsCached() + " '" + path + "'").exitCode == 0);
  CHECK(solverRuns("cache/key/app.prime") == 6);
  // Both earlier entries are still there.
  CHECK(runCommand(common + "./primec --prove " + fakeSolverFlagsCached() + " '" + path + "'").exitCode == 0);
  CHECK(solverRuns("cache/key/app.prime") == 6);
  CHECK(cacheFiles("cache/key/app.prime").size() == 6);
}

TEST_CASE("a damaged cache entry is ignored and rewritten") {
  const std::string program = helperProgram("a + a", "result == a + a");
  const RunResult first = proveCached("cache/damaged/app.prime", program);
  CHECK(solverRuns("cache/damaged/app.prime") == 2);
  for (const std::filesystem::path &entry : cacheFiles("cache/damaged/app.prime")) {
    std::ofstream(entry, std::ios::trunc) << "primec-proof-cache 1\nkey nonsense\nunsat\n";
  }
  const RunResult second = proveCached("cache/damaged/app.prime", program, "", false);
  CHECK(second.exitCode == 0);
  CHECK(second.out == first.out);
  CHECK(solverRuns("cache/damaged/app.prime") == 4);
  // The rewrite is whole, and no temporary file stays behind.
  const RunResult third = proveCached("cache/damaged/app.prime", program, "", false);
  CHECK(solverRuns("cache/damaged/app.prime") == 4);
  CHECK(third.out == first.out);
  for (const std::filesystem::path &entry : cacheFiles("cache/damaged/app.prime")) {
    CHECK(entry.extension() == ".answers");
  }
}

TEST_CASE("--prove-no-cache neither reads nor writes the cache") {
  const std::string program = helperProgram("a + a", "result == a + a");
  CHECK(proveCached("cache/off/app.prime", program).exitCode == 0);
  const std::string path = writeSource("prove/cache/off/app.prime", program);
  const std::string log = (std::filesystem::path(path).parent_path() / "solver.log").string();
  CHECK(runCommand("PROVE_FAKE_LOG='" + log + "' ./primec --prove --prove-no-cache " + fakeSolverFlagsCached() + " '" +
                   path + "'").exitCode == 0);
  CHECK(solverRuns("cache/off/app.prime") == 4);
  std::error_code ec;
  std::filesystem::remove_all(proofCacheDir("cache/off/app.prime"), ec);
  CHECK(runCommand("PROVE_FAKE_LOG='" + log + "' ./primec --prove --prove-no-cache " + fakeSolverFlagsCached() + " '" +
                   path + "'").exitCode == 0);
  CHECK(cacheFiles("cache/off/app.prime").empty());
}

TEST_CASE("the vacuity findings are cached with the rest of the answers") {
  CHECK(proveCached("cache/vacuity/app.prime", ContradictoryProgram, "PROVE_FAKE_VACUITY=unsat-require").exitCode == 1);
  CHECK(solverRuns("cache/vacuity/app.prime") == 1);
  const RunResult again = proveCached("cache/vacuity/app.prime", ContradictoryProgram, "PROVE_FAKE_VACUITY=unsat-require", false);
  CHECK(again.exitCode == 1);
  CHECK(solverRuns("cache/vacuity/app.prime") == 1);
  CHECK(has(again.out, "vacuous /never: vacuity-require:"));
}

TEST_SUITE_END();
