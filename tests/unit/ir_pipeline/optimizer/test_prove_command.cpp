#include "ProveTestSupport.h"

#include "third_party/doctest.h"

#include <string>

TEST_SUITE_BEGIN("primestruct.ir.prove_command");

// `primec --prove`: the SMT-LIB2 verification conditions of the `[pure prove]` functions and the command that runs a
// solver on them. Nothing here needs a solver: the goldens are text, and the solver runs are a stand-in
// (tests/fixtures/prove/fake_solver.sh). The tests that need z3 or cvc5 are in test_prove_solver.cpp.

using namespace prove_test;

TEST_CASE("--emit-smt of index_of_max is the golden script") {
  const RunResult result = prove("index_of_max.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(result.out == readFile(fixture("index_of_max.smt2")));
}

TEST_CASE("--emit-smt of binary_search is the golden script") {
  const RunResult result = prove("binary_search.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(result.out == readFile(fixture("binary_search.smt2")));
}

TEST_CASE("the script is the same on every run") {
  const RunResult first = prove("binary_search.prime", "--emit-smt");
  const RunResult second = prove("binary_search.prime", "--emit-smt");
  CHECK(first.out == second.out);
  CHECK(has(first.out, "(set-option :rlimit 10000000)\n"));
}

TEST_CASE("--prove-rlimit sets the step budget and nothing else") {
  const RunResult result = prove("index_of_max.prime", "--emit-smt --prove-rlimit 1234");
  CHECK(has(result.out, "(set-option :rlimit 1234)\n"));
  CHECK_FALSE(has(result.out, "10000000"));
  CHECK_FALSE(has(result.out, "timeout"));
}

TEST_CASE("an off-by-one start index fails the invariant on entry") {
  const std::string good = readFile(fixture("binary_search.smt2"));
  const RunResult result = prove("binary_search_off_by_one.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(result.out != good);
  // `hi` is the length: the invariant `hi < count(values)` is `len < len`, which no state satisfies.
  CHECK(has(result.out, "(assert (not (bvslt values_len values_len)))\n"));
  CHECK_FALSE(has(good, "(assert (not (bvslt values_len values_len)))\n"));
  CHECK_FALSE(has(result.out, "(define-fun hi () (_ BitVec 32) (bvsub values_len (_ bv1 32)))"));
}

TEST_CASE("a midpoint of (lo + hi) / 2 adds the operands before halving them") {
  const std::string good = readFile(fixture("binary_search.smt2"));
  const RunResult result = prove("binary_search_midpoint_overflow.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  // The sum wraps (bit-vectors): `mid` can be negative, and the bounds check of `values[mid]` has to hold for that.
  CHECK(has(result.out, "(define-fun mid () (_ BitVec 32) (bvsdiv (bvadd lo hi_1) (_ bv2 32)))\n"));
  CHECK(has(good,
            "(define-fun mid () (_ BitVec 32) (bvadd lo (bvsdiv (bvsub hi_1 lo) (_ bv2 32))))\n"));
  CHECK(has(result.out, "(bounds): index of at(values, mid) is in bounds\n"));
}

TEST_CASE("a loop without a decreases clause has an obligation no solver can prove") {
  const std::string good = readFile(fixture("binary_search.smt2"));
  const RunResult result = prove("binary_search_no_decreases.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out,
            "(termination): the loop has no decreases clause, so its termination is not proved\n"));
  CHECK(has(result.out, "(assert (not false))\n"));
  CHECK_FALSE(has(result.out, "(decreases-bounded)"));
  CHECK_FALSE(has(result.out, "(decreases): "));
  CHECK_FALSE(has(good, "(termination)"));
}

TEST_CASE("a bounded proof unrolls the loop and says so") {
  const RunResult result = proveSource("bounded/app.prime",
                                       R"([i32 pure prove(bounded(3)) ensure(result == n)]
count_up([i32] n) {
  [i32 mut] i{0}
  while(i < n) {
    i = i + 1
  }
  return(i)
}

[i32]
main() {
  return(0)
}
)",
                                       fakeSolverFlags());
  CHECK(result.exitCode == 0);
  CHECK(
      has(result.out,
          "bounded /count_up: loops are unrolled 3 times; longer executions are not considered\n"));
  CHECK(has(result.out, "1 obligations: 1 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("--emit-smt of extended_constructs is the golden script") {
  const RunResult result = prove("extended_constructs.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(result.out == readFile(fixture("extended_constructs.smt2")));
}

TEST_CASE("--emit-smt of reverse_in_place is the golden script") {
  const RunResult result = prove("reverse_in_place.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(result.out == readFile(fixture("reverse_in_place.smt2")));
}

TEST_CASE("--emit-smt of fill_range is the golden script") {
  const RunResult result = prove("fill_range.prime", "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(result.out == readFile(fixture("fill_range.smt2")));
}

TEST_CASE("modifies frames unmodified exclusive reference parameters") {
  const RunResult result = proveSource("frame_unmodified/app.prime",
                                       R"([void prove effects(none)
 modifies(a)
 ensure(dereference(a) == old(dereference(a)) + 1)]
bump_only_a([Reference<i32> mut] a, [Reference<i32> mut] b) {
  dereference(a) = dereference(a) + 1
}

[i32]
main() {
  return(0)
}
)",
                                       "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out,
            "(frame): modifies frame for /bump_only_a: b outside modifies(...) is unchanged"));
}

TEST_CASE("extended_constructs runs through the fake solver with zero unsupported obligations") {
  const RunResult result = prove("extended_constructs.prime", fakeSolverFlags());
  CHECK(result.exitCode == 0);
  CHECK(has(result.out, "proved /Point/total: ensure:"));
  CHECK(has(result.out, "proved /add_three_loop: ensure:"));
  CHECK(has(result.out, "proved /sum_to: decreases:"));
  CHECK(has(result.out, "proved /unwrap_nonneg: ensure:"));
  CHECK(has(result.out, "proved /wrap_i32: ensure:"));
  CHECK(has(result.out, "10 obligations: 10 proved, 0 failed, 0 unknown, 0 unsupported\n"));
}

TEST_CASE("symbolic loop(n) emits a cut-point loop and calling a struct method passes this") {
  const RunResult loopResult = proveSource("symbolic_loop/app.prime",
                                           R"([i32 pure prove require(n >= 0) ensure(result >= 0)]
spin([i32] n) {
  [i32 mut] t{0}
  loop(n) {
    t = t + 1
  }
  return(t)
}

[i32]
main() {
  return(0)
}
)",
                                           "--emit-smt");
  CHECK(loopResult.exitCode == 0);
  CHECK(has(loopResult.out, "(declare-const loop_i (_ BitVec 32))\n"));
  CHECK_FALSE(has(loopResult.out, "not supported"));

  const RunResult methodResult = proveSource("struct_method_call/app.prime",
                                             R"([struct]
Point {
  [i32] x{0}
  [i32] y{0}

  [i32 pure prove ensure(result == this.x + this.y)]
  total() {
    return(this.x + this.y)
  }
}

[i32 pure prove ensure(result == p.x + p.y)]
sum_point([Point] p) {
  return(p.total())
}

[i32]
main() {
  return(0)
}
)",
                                             "--emit-smt");
  CHECK(methodResult.exitCode == 0);
  CHECK(has(methodResult.out, "(declare-const result_total (_ BitVec 32))\n"));
  CHECK_FALSE(has(methodResult.out, "not supported"));
}

TEST_CASE("a recursive function without decreases has an obligation no solver can prove") {
  const RunResult result = proveSource("recursive_no_decreases/app.prime",
                                       R"([i32 pure prove require(n >= 0) ensure(result >= 0)]
countdown([i32] n) {
  if(n == 0) {
    return(0)
  }
  return(countdown(n - 1))
}

[i32]
main() {
  return(0)
}
)",
                                       "--emit-smt");
  CHECK(result.exitCode == 0);
  CHECK(has(result.out,
            "(termination): the recursive function has no decreases clause, so its termination is "
            "not proved\n"));
  CHECK(has(result.out, "(assert (not false))\n"));
}

TEST_CASE("a function the prover cannot express is reported and not proved") {
  const RunResult result = proveSource("unsupported/app.prime",
                                       R"([f64 pure prove]
half([f64] x) {
  return(x / 2.0)
}

[i32 pure prove]
str_len([string] s) {
  return(0)
}

[i32]
main() {
  return(0)
}
)",
                                       fakeSolverFlags());
  CHECK(result.exitCode == 1);
  CHECK(has(result.out,
            "unsupported /half: unsupported: the type of parameter x is not supported in a proof"));
  CHECK(has(
      result.out,
      "unsupported /str_len: unsupported: the type of parameter s is not supported in a proof"));
  CHECK(has(result.out, "2 obligations: 0 proved, 0 failed, 0 unknown, 2 unsupported\n"));
}

TEST_CASE("a program without a [prove] function says so") {
  const RunResult result = proveSource("none/app.prime", R"([i32]
main() {
  return(0)
}
)");
  CHECK(result.exitCode == 0);
  CHECK(result.out == "no [prove] functions\n");
}

TEST_CASE("--prove needs a pure function and reports the compile error") {
  const RunResult result = proveSource("impure/app.prime", R"([i32 prove]
f([i32] x) {
  return(x)
}

[i32]
main() {
  return(0)
}
)");
  CHECK(result.exitCode == 2);
  CHECK(has(result.err, "prove requires a pure definition: add [pure] to /f"));
}

TEST_SUITE_END();
