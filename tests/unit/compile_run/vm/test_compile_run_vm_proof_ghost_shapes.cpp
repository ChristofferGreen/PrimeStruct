#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.proof_ghost_shapes");

// Ghost parameters and fields (docs/spec/host-and-core-library.md, "Proof constructs"): a ghost parameter of a struct
// method, a template or a lambda and a ghost struct field are checked by semantics and erased before codegen.

namespace {

std::string shapesFixture() {
  return (std::filesystem::path(__FILE__).parent_path() /
          "../../../fixtures/proof_constructs/erased_shapes.prime")
      .lexically_normal()
      .string();
}

int compileOnVm(const std::string &name, const std::string &source, std::string &errors) {
  const std::string srcPath = writeTemp("ghost_shapes_" + name + ".prime", source);
  const std::string errPath =
      (testScratchPath("") / ("ghost_shapes_" + name + ".err.txt")).string();
  const int code = runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " > /dev/null 2> " +
                              quoteShellArg(errPath));
  errors = readFile(errPath);
  return code;
}

// The lowered IR of `source` as text (`--dump-stage ir-lowered`): what every backend consumes.
std::string irOf(const std::string &name, const std::string &source) {
  const std::string srcPath = writeTemp("ghost_shapes_ir_" + name + ".prime", source);
  const std::string irPath = (testScratchPath("") / ("ghost_shapes_ir_" + name + ".txt")).string();
  REQUIRE(runCommand("./primec --emit=vm --dump-stage ir-lowered " + quoteShellArg(srcPath) +
                     " > " + quoteShellArg(irPath)) == 0);
  return readFile(irPath);
}

void checkRejected(const std::string &name,
                   const std::string &source,
                   const std::string &expected) {
  std::string errors;
  CHECK_MESSAGE(compileOnVm(name, source, errors) != 0, name);
  CHECK_MESSAGE(errors.find(expected) != std::string::npos, name, ": ", errors);
}

// A program with ghost parameters or fields and the same program without them must lower to the same IR.
void checkSameIr(const std::string &name, const std::string &plain, const std::string &ghost) {
  const std::string plainIr = irOf(name + "_plain", plain);
  CHECK(!plainIr.empty());
  CHECK_MESSAGE(plainIr == irOf(name + "_ghost", ghost), name);
}

const char *MethodPlain = R"(
[struct]
Counter() {
  [i32 mut] total{0}
  [return<void> mut]
  bump([i32] amount) { this.total = this.total + amount }
  [return<i32>]
  current() { return(this.total) }
}
[return<int>]
main() {
  [Counter mut] counter{Counter{}}
  counter.bump(3)
  counter.bump(4)
  return(counter.current())
}
)";

const char *MethodGhost = R"(
[struct]
Counter() {
  [i32 mut] total{0}
  [return<void> mut]
  bump([i32] amount, [ghost i32] bound) {
    assert(bound >= 0)
    this.total = this.total + amount
  }
  [return<i32>]
  current() { return(this.total) }
}
[return<int>]
main() {
  [Counter mut] counter{Counter{}}
  [ghost i32] bound{9}
  counter.bump(3, bound)
  counter.bump(4, 8)
  return(counter.current())
}
)";

} // namespace

TEST_CASE("ghost parameters and fields run on the VM like the program without them") {
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(shapesFixture())) == 0);
}

TEST_CASE("ghost parameters and fields run on optexe like the program without them") {
  const std::string output = (testScratchPath("") / "proof_ghost_shapes_optexe").string();
  REQUIRE(runCommand("./primec --emit=optexe " + quoteShellArg(shapesFixture()) + " -o " +
                     quoteShellArg(output)) == 0);
  CHECK(runCommand(quoteShellArg(output)) == 0);
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
TEST_CASE("ghost parameters and fields run on arm64 native like the program without them") {
  const std::string output = (testScratchPath("") / "proof_ghost_shapes_native").string();
  REQUIRE(runCommand("./primec --emit=native " + quoteShellArg(shapesFixture()) + " -o " +
                     quoteShellArg(output)) == 0);
  CHECK(runCommand(quoteShellArg(output)) == 0);
}
#endif

TEST_CASE("a ghost parameter of a method compiles to the same IR as the method without it") {
  checkSameIr("method", MethodPlain, MethodGhost);
  std::string errors;
  CHECK(compileOnVm("method_exit", MethodGhost, errors) == 7);
}

TEST_CASE("a ghost parameter of a template compiles to the same IR as the template without it") {
  const std::string plain = "[return<T>]\nkeep<T>([T] value) { return(value) }\n"
                            "[return<int>]\nmain() { return(keep<i32>(5) + keep<i32>(6)) }\n";
  const std::string ghost = "[return<T>]\nkeep<T>([T] value, [ghost T] bound) {\n  assert(bound == "
                            "bound)\n  return(value)\n}\n"
                            "[return<int>]\nmain() {\n  [ghost i32] bound{9}\n  "
                            "return(keep<i32>(5, bound) + keep<i32>(6, 1))\n}\n";
  checkSameIr("template", plain, ghost);
  std::string errors;
  CHECK(compileOnVm("template_exit", ghost, errors) == 11);
}

TEST_CASE("a ghost parameter of a lambda compiles to the same IR as the lambda without it") {
  const std::string plain = "[return<int>]\nmain() {\n  [auto] add{[]([i32] left, [i32] right) { "
                            "return(left + right) }}\n"
                            "  return(add(2, 3))\n}\n";
  const std::string ghost =
      "[return<int>]\nmain() {\n  [ghost i32] limit{9}\n"
      "  [auto] add{[]([i32] left, [ghost i32] bound, [i32] right) {\n    assert(bound >= 0)\n"
      "    return(left + right)\n  }}\n  return(add(2, limit, 3))\n}\n";
  checkSameIr("lambda", plain, ghost);
  std::string errors;
  CHECK(compileOnVm("lambda_exit", ghost, errors) == 5);
}

TEST_CASE("a ghost field is left out of the layout, the construction and the copy") {
  const std::string plain =
      "[struct]\nPair() {\n  [i32] first{1}\n  [i32] second{2}\n}\n"
      "[return<int>]\nmain() {\n  [Pair] made{Pair{7, 8}}\n  [Pair mut] copy{made}\n"
      "  [Pair] labeled{Pair{[second] 5}}\n  copy.first = 3\n"
      "  return(copy.first + copy.second + labeled.first + labeled.second)\n}\n";
  const std::string ghost =
      "[struct]\nPair() {\n  [i32] first{1}\n  [ghost i32] note{0}\n  [i32] second{2}\n}\n"
      "[return<int>]\nmain() {\n  [Pair] made{Pair{7, 100, 8}}\n  [Pair mut] copy{made}\n"
      "  [Pair] labeled{Pair{[second] 5}}\n  copy.first = 3\n  copy.note = 4\n"
      "  return(copy.first + copy.second + labeled.first + labeled.second)\n}\n";
  checkSameIr("field", plain, ghost);
  const std::string ir = irOf("field_layout", ghost);
  CHECK_MESSAGE(ir.find("/Pair size=8 align=4 fields=2") != std::string::npos, ir);
  CHECK(ir.find("fields=3") == std::string::npos);
  std::string errors;
  CHECK(compileOnVm("field_exit", ghost, errors) == 17);
}

TEST_CASE("a ghost field is left out of the generated helpers of its struct") {
  const std::string source =
      "[struct generate(Equal, Clone)]\nPair() {\n  [i32] first{1}\n  [ghost i32] note{0}\n}\n"
      "[return<int>]\nmain() {\n  [Pair] left{Pair{1, 5}}\n  [Pair] right{Pair{1, 6}}\n"
      "  if(left == right) { return(0) }\n  return(1)\n}\n";
  std::string errors;
  CHECK_MESSAGE(compileOnVm("generated", source, errors) == 0, errors);
}

TEST_CASE("a ghost field may be read by ghost code only") {
  const std::string pair = "[struct]\nPair() {\n  [i32] first{1}\n  [ghost i32] note{0}\n"
                           "  [return<i32>]\n  seen() { return(this.note) }\n}\n";
  checkRejected("field_read_main",
                "[struct]\nPair() {\n  [i32] first{1}\n  [ghost i32] note{0}\n}\n"
                "[return<int>]\nmain() {\n  [Pair] p{Pair{}}\n  return(p.note)\n}\n",
                "ghost field note is used in a run-time expression");
  checkRejected("field_read_method",
                pair + "[return<int>]\nmain() { return(0) }\n",
                "ghost field note is used in a run-time expression");
  checkRejected(
      "field_read_local",
      "[struct]\nPair() {\n  [i32] first{1}\n  [ghost i32] note{0}\n}\n"
      "[return<int>]\nmain() {\n  [Pair] p{Pair{}}\n  [i32] copy{p.note}\n  return(copy)\n}\n",
      "ghost field note is used in a run-time expression");
  checkRejected(
      "field_ghost_write_impure",
      "[return<int> effects(io_out)]\nnoisy() { print_line(\"x\"utf8)\n  return(1) }\n"
      "[struct]\nPair() {\n  [i32] first{1}\n  [ghost i32] note{0}\n}\n"
      "[return<int>]\nmain() {\n  [Pair mut] p{Pair{}}\n  p.note = noisy()\n  return(0)\n}\n",
      "a ghost expression calls /noisy, which is not pure");
  std::string errors;
  CHECK_MESSAGE(
      compileOnVm(
          "field_ghost_code",
          "[struct]\nPair() {\n  [i32] first{1}\n  [ghost i32] note{0}\n}\n"
          "[return<int>]\nmain() {\n  [Pair mut] p{Pair{}}\n  p.note = 3\n  assert(p.note == 3)\n"
          "  [ghost i32] seen{p.note}\n  return(p.first)\n}\n",
          errors) == 1,
      errors);
}

TEST_CASE("a ghost parameter of a method, template or lambda may be read by ghost code only") {
  checkRejected("method_leak",
                "[struct]\nCounter() {\n  [i32] total{0}\n  [return<i32>]\n  plus_bound([ghost "
                "i32] bound) { return(this.total + bound) }\n}\n"
                "[return<int>]\nmain() { return(0) }\n",
                "ghost value bound is used in a run-time expression");
  checkRejected("template_leak",
                "[return<T>]\nleaky<T>([T] value, [ghost T] bound) { return(value + bound) }\n"
                "[return<int>]\nmain() { return(leaky<i32>(1, 2)) }\n",
                "ghost value bound is used in a run-time expression");
  checkRejected("lambda_leak",
                "[return<int>]\nmain() {\n  [auto] f{[]([i32] a, [ghost i32] g) { return(a + g) "
                "}}\n  return(f(1, 2))\n}\n",
                "ghost value g is used in a run-time expression");
  checkRejected("method_argument_leak",
                "[struct]\nCounter() {\n  [i32 mut] total{0}\n  [return<void> mut]\n  bump([i32] "
                "amount, [ghost i32] bound) { this.total = this.total + amount }\n}\n"
                "[return<int>]\nmain() {\n  [Counter mut] counter{Counter{}}\n  [ghost i32] "
                "bound{1}\n  counter.bump(bound, bound)\n  return(0)\n}\n",
                "ghost value bound is used in a run-time expression");
  checkRejected(
      "method_clause",
      "[struct]\nCounter() {\n  [i32 mut] total{0}\n  [return<void> mut require(bound > 0)]\n  "
      "bump([i32] amount, [ghost i32] bound) { this.total = this.total + amount }\n}\n"
      "[return<int>]\nmain() { return(0) }\n",
      "ghost parameter bound cannot appear in a require clause");
}

TEST_CASE("an extern declaration keeps its ghost parameter rejection") {
  checkRejected("extern_ghost",
                "[extern return<int>]\nforeign_add([i32] left, [ghost i32] bound) "
                "{}\n[return<int>]\nmain() { return(0) }\n",
                "ghost parameters are not supported on extern declarations");
}
