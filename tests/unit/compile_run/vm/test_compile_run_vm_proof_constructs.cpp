#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.proof_constructs");

// Proof constructs (docs/spec/host-and-core-library.md, "Proof constructs"): [prove], loop [invariant] and
// [decreases], assert, assume and [ghost] are checked by semantics and erased before codegen.

namespace {

std::string proofFixture() {
  return (std::filesystem::path(__FILE__).parent_path() / "../../../fixtures/proof_constructs/erased.prime")
      .lexically_normal()
      .string();
}

// Compiles `source` for the VM and returns the exit code; the diagnostics land in `errors`.
int compileOnVm(const std::string &name, const std::string &source, std::string &errors) {
  const std::string srcPath = writeTemp("proof_" + name + ".prime", source);
  const std::string errPath = (testScratchPath("") / ("proof_" + name + ".err.txt")).string();
  const int code = runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " > /dev/null 2> " +
                              quoteShellArg(errPath));
  errors = readFile(errPath);
  return code;
}

// The lowered IR of `source` as text (`--dump-stage ir-lowered`): what every backend consumes.
std::string irOf(const std::string &source) {
  const std::string srcPath = writeTemp("proof_ir.prime", source);
  const std::string irPath = (testScratchPath("") / "proof_ir.txt").string();
  REQUIRE(runCommand("./primec --emit=vm --dump-stage ir-lowered " + quoteShellArg(srcPath) + " > " +
                     quoteShellArg(irPath)) == 0);
  return readFile(irPath);
}

void checkRejected(const std::string &name, const std::string &source, const std::string &expected) {
  std::string errors;
  CHECK_MESSAGE(compileOnVm(name, source, errors) != 0, name);
  CHECK_MESSAGE(errors.find(expected) != std::string::npos, name, ": ", errors);
}

std::string mainWith(const std::string &body) {
  return "[return<int>]\nmain() {\n" + body + "  return(0)\n}\n";
}

} // namespace

TEST_CASE("proof constructs run on the VM like the program without them") {
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(proofFixture())) == 0);
}

TEST_CASE("proof constructs run on optexe like the program without them") {
  const std::string output = (testScratchPath("") / "proof_constructs_optexe").string();
  REQUIRE(runCommand("./primec --emit=optexe " + quoteShellArg(proofFixture()) + " -o " + quoteShellArg(output)) == 0);
  CHECK(runCommand(quoteShellArg(output)) == 0);
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
TEST_CASE("proof constructs run on arm64 native like the program without them") {
  const std::string output = (testScratchPath("") / "proof_constructs_native").string();
  REQUIRE(runCommand("./primec --emit=native " + quoteShellArg(proofFixture()) + " -o " + quoteShellArg(output)) == 0);
  CHECK(runCommand(quoteShellArg(output)) == 0);
}
#endif

TEST_CASE("proof constructs compile to the same IR as the program without them") {
  const std::string plain = R"(
[return<i32> pure]
sum_to([i32] n) {
  [i32 mut] total{0}
  [i32 mut] i{0}
  while(i < n) {
    total = total + i
    i = i + 1
  }
  return(total)
}

[return<int>]
main() {
  return(sum_to(5))
}
)";
  const std::string proved = R"(
[return<i32> pure prove]
sum_to([i32] n, [ghost i32] limit) {
  [i32 mut] total{0}
  [i32 mut] i{0}
  [ghost i32 mut] steps{0}
  while(i < n) [invariant(0 <= i, i <= n, steps == i) decreases(n - i)] {
    total = total + i
    i = i + 1
    ++steps
  }
  assert(steps == n)
  assume("the caller passes a limit of at least n", limit >= n)
  return(total)
}

[return<int>]
main() {
  return(sum_to(5, 9))
}
)";
  const std::string plainIr = irOf(plain);
  const std::string provedIr = irOf(proved);
  CHECK(!plainIr.empty());
  CHECK(plainIr == provedIr);
  std::string errors;
  CHECK(compileOnVm("same_exit", proved, errors) == 10);
}

TEST_CASE("a ghost value in a run-time expression is rejected") {
  checkRejected("leak_return", mainWith("  [ghost i32] g{3}\n  return(g)\n"), "ghost value g is used in a run-time expression");
  checkRejected("leak_local",
                mainWith("  [ghost i32] g{3}\n  [i32] x{g + 1}\n"),
                "ghost value g is used in a run-time expression");
  checkRejected("leak_assign",
                mainWith("  [i32 mut] r{0}\n  [ghost i32 mut] g{1}\n  ++g\n  r = g\n"),
                "ghost value g is used in a run-time expression");
  checkRejected("leak_clause",
                "[return<int> require(g > 0)]\nf([i32] a, [ghost i32] g) { return(a) }\n"
                "[return<int>]\nmain() { return(f(1, 2)) }\n",
                "ghost parameter g cannot appear in a require clause");
}

TEST_CASE("a ghost value may be read by ghost code only") {
  std::string errors;
  CHECK(compileOnVm("ghost_reads",
                    "[return<int>]\nf([i32] a, [ghost i32] g) {\n  [ghost i32] twice{g + g}\n  assert(twice >= g)\n"
                    "  return(a)\n}\n[return<int>]\nmain() {\n  [ghost i32] z{4}\n  return(f(1, z) + f(3, [g] 5))\n}\n",
                    errors) == 4);
  CHECK_MESSAGE(errors.empty(), errors);
}

TEST_CASE("assume needs a non-empty reason string") {
  const std::string expected = "assume requires a non-empty reason string";
  checkRejected("assume_empty", mainWith("  assume(\"\", true)\n"), expected);
  checkRejected("assume_blank", mainWith("  assume(\"   \", true)\n"), expected);
  checkRejected("assume_not_literal", mainWith("  [string] why{\"x\"utf8}\n  assume(why, true)\n"), expected);
  checkRejected("assume_one_argument", mainWith("  assume(true)\n"), "assume takes a reason and a predicate");
  checkRejected("assert_two_arguments", mainWith("  assert(true, true)\n"), "assert takes one predicate");
  std::string errors;
  CHECK(compileOnVm("assume_ok", mainWith("  assume(\"the table is sorted\", true)\n"), errors) == 0);
}

TEST_CASE("prove needs a pure definition and well-formed arguments") {
  checkRejected("prove_impure", "[return<int> prove]\nmain() { return(0) }\n", "prove requires a pure definition");
  checkRejected("prove_argument",
                "[return<int> pure prove(3)]\nmain() { return(0) }\n",
                "prove accepts no arguments or bounded(N)");
  checkRejected("prove_bound_zero",
                "[return<int> pure prove(bounded(0))]\nmain() { return(0) }\n",
                "prove accepts no arguments or bounded(N)");
  checkRejected("prove_struct", "[struct prove]\nPoint() { [i32] x{1} }\n[return<int>]\nmain() { return(0) }\n",
                "prove is only valid on functions and namespaces");
  std::string errors;
  CHECK(compileOnVm("prove_bounded", "[return<int> pure prove(bounded(8))]\nmain() { return(0) }\n", errors) == 0);
}

TEST_CASE("a namespace with prove puts prove and pure on its functions") {
  const std::string space = "[namespace pure prove]\nmath {\n  [return<int>]\n  twice([i32] x) { return(x + x) }\n"
                            "  [return<int> effects(io_out)]\n  noisy([i32] x) { print_line(\"x\"utf8)\n  return(x) }\n}\n"
                            "[return<int>]\nmain() { return(/math/twice(2)) }\n";
  checkRejected("namespace_impure", space, "pure conflicts with effects(io_out) on /math/noisy");
  checkRejected("namespace_pure_alone",
                "[namespace pure]\nmath {\n  [return<int>]\n  twice([i32] x) { return(x + x) }\n}\n"
                "[return<int>]\nmain() { return(/math/twice(2)) }\n",
                "pure is not supported on a namespace yet");
}

TEST_CASE("invariant and decreases belong to for and while loops") {
  checkRejected("invariant_definition",
                "[return<int> invariant(true)]\nmain() { return(0) }\n",
                "invariant is only valid on a for or while loop");
  checkRejected("decreases_loop",
                mainWith("  [i32 mut] i{0}\n  loop(2) [decreases(i)] { i = i + 1 }\n"),
                "decreases is only valid on a for or while loop");
  checkRejected("decreases_twice",
                mainWith("  [i32 mut] i{0}\n  while(i < 3) [decreases(3 - i) decreases(3 - i)] { i = i + 1 }\n"),
                "duplicate decreases on one loop");
  checkRejected("invariant_unknown_name",
                mainWith("  [i32 mut] i{0}\n  while(i < 3) [invariant(missing > 0)] { i = i + 1 }\n"),
                "unknown identifier: missing");
  checkRejected("invariant_not_bool",
                mainWith("  [i32 mut] i{0}\n  while(i < 3) [invariant(i + 1)] { i = i + 1 }\n"),
                "binding initializer type mismatch: expected bool got i32");
  checkRejected("decreases_float",
                mainWith("  [i32 mut] i{0}\n  while(i < 3) [decreases(1.5f32)] { i = i + 1 }\n"),
                "comparisons do not support mixed int/float operands");
}

TEST_CASE("a proof predicate must type-check and have no effects") {
  checkRejected("assert_not_bool", mainWith("  assert(3)\n"), "binding initializer type mismatch: expected bool got i32");
  checkRejected("assert_impure",
                "[return<int> effects(io_out)]\nnoisy() { print_line(\"x\"utf8)\n  return(1) }\n"
                "[return<int>]\nmain() {\n  assert(noisy() == 1)\n  return(0)\n}\n",
                "a ghost expression calls /noisy, which is not pure");
  checkRejected("ghost_impure_initializer",
                "[return<int> effects(io_out)]\nnoisy() { print_line(\"x\"utf8)\n  return(1) }\n"
                "[return<int>]\nmain() {\n  [ghost i32] g{noisy()}\n  return(0)\n}\n",
                "a ghost expression calls /noisy, which is not pure");
}

TEST_CASE("ghost is limited to locals and parameters of plain functions") {
  checkRejected("ghost_definition", "[return<int> ghost]\nmain() { return(0) }\n", "ghost is only valid on a local or a parameter");
  checkRejected("ghost_argument", mainWith("  [ghost<i32>] g{1}\n"), "ghost does not accept arguments");
  checkRejected("ghost_field",
                "[struct]\nPair() {\n  [ghost i32] a{1}\n}\n[return<int>]\nmain() { return(0) }\n",
                "ghost fields are not supported yet");
  checkRejected("ghost_method",
                "[struct]\nCounter() {\n  [i32 mut] n{0}\n  [return<void> mut]\n  bump([ghost i32] amount) { n = n + 1 }\n}\n"
                "[return<int>]\nmain() { return(0) }\n",
                "ghost parameters are only supported on functions");
  checkRejected("ghost_lambda",
                mainWith("  [auto] f{[]([ghost i32] x) { return(1) }}\n"),
                "ghost parameters are not supported on lambdas");
}
