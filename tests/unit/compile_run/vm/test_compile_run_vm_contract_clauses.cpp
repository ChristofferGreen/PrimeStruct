#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.contract_clauses");

namespace {

// A function whose `require` holds a quantifier and an implication, and whose `ensure` holds a quantifier.
const char *ContractProgram = R"(
[require(n > 0 -> forall(k in 0..n) { k < n }), ensure(forall(k in 0..3) { k < result }), return<int>]
checked([i32] n) {
  return(n)
}

[return<int>]
main() {
  return(checked(MAIN_ARGUMENT))
}
)";

std::string contractProgram(const std::string &argument) {
  std::string text = ContractProgram;
  text.replace(text.find("MAIN_ARGUMENT"), 13, argument);
  return text;
}

struct RunOutcome {
  int code = 0;
  std::string errors;
};

RunOutcome runOn(const std::string &backend, const std::string &name, const std::string &source) {
  const std::string srcPath = writeTemp("contract_clause_" + name + ".prime", source);
  const std::string errPath =
      (testScratchPath("") / ("contract_clause_" + name + "_" + backend + ".err.txt")).string();
  RunOutcome outcome;
  if (backend == "vm") {
    outcome.code = runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " 2> " +
                              quoteShellArg(errPath));
  } else {
    const std::string exePath =
        (testScratchPath("") / ("contract_clause_" + name + "_" + backend)).string();
    REQUIRE(runCommand("./primec --emit=" + backend + " " + quoteShellArg(srcPath) + " -o " +
                       quoteShellArg(exePath)) == 0);
    outcome.code = runCommand(quoteShellArg(exePath) + " 2> " + quoteShellArg(errPath));
  }
  outcome.errors = readFile(errPath);
  return outcome;
}

void expectContractBehavior(const std::string &backend) {
  const RunOutcome holds = runOn(backend, "holds", contractProgram("4"));
  CHECK_MESSAGE(holds.code == 4, holds.errors);
  // 2 is not above every k below 3: the ensure clause fails; the require clause holds.
  const RunOutcome ensureFails = runOn(backend, "ensure_fails", contractProgram("2"));
  CHECK(ensureFails.code == 3);
  CHECK(ensureFails.errors.find("ensure contract failed on /checked: ") != std::string::npos);
  CHECK(ensureFails.errors.find("forall") != std::string::npos);
}

const char *CombinationProgram = R"(
[require(n > 0 && n < 10 && !(n == 7)), ensure(result == n || result == 0), return<int>]
bounded([i32] n) {
  return(n)
}

[ensure(result == n || result == 0), return<int>]
off_by_one([i32] n) {
  return(n + 1)
}

[return<int>]
main() {
  return(CALL)
}
)";

void expectCombination(const std::string &backend) {
  auto program = [](const std::string &call) {
    std::string text = CombinationProgram;
    text.replace(text.find("CALL"), 4, call);
    return text;
  };
  CHECK(runOn(backend, "combination_holds", program("bounded(4)")).code == 4);
  for (const std::string &argument : {std::string("12"), std::string("0"), std::string("7")}) {
    const RunOutcome outcome =
        runOn(backend, "combination_require_" + argument, program("bounded(" + argument + ")"));
    CHECK(outcome.code == 3);
    CHECK(outcome.errors.find("requirement contract failed on /bounded: ") != std::string::npos);
  }
  const RunOutcome ensureFails = runOn(backend, "combination_ensure", program("off_by_one(2)"));
  CHECK(ensureFails.code == 3);
  CHECK(ensureFails.errors.find("ensure contract failed on /off_by_one: ") != std::string::npos);
}

} // namespace

TEST_CASE("quantifier and implication contract clauses are checked on the VM") {
  expectContractBehavior("vm");
}

TEST_CASE("quantifier and implication contract clauses are checked on optexe") {
  expectContractBehavior("optexe");
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
TEST_CASE("quantifier and implication contract clauses are checked on arm64 native") {
  expectContractBehavior("native");
}
#endif

TEST_CASE("&&, || and ! in require and ensure clauses are checked on the VM") {
  expectCombination("vm");
}

TEST_CASE("&&, || and ! in require and ensure clauses are checked on optexe") {
  expectCombination("optexe");
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
TEST_CASE("&&, || and ! in require and ensure clauses are checked on arm64 native") {
  expectCombination("native");
}
#endif

TEST_CASE("a failed require clause with a quantifier names the clause and exits with 3") {
  const std::string source = R"(
import /std/collections/*

[require(forall(k in 0..count(values)) { values[k] > 0 }), effects(heap_alloc), return<int>]
first([vector<i32>] values) {
  return(values[0])
}

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] values{vector<i32>(1, 2)}
  values.push(0)
  return(first(values))
}
)";
  for (const std::string &backend : {std::string("vm"), std::string("optexe")}) {
    const RunOutcome outcome = runOn(backend, "require_fails_" + backend, source);
    CHECK(outcome.code == 3);
    CHECK(outcome.errors.find("requirement contract failed on /first: ") != std::string::npos);
  }
}

TEST_CASE("a quantifier clause on a template is checked for each instance") {
  const std::string source = R"(
import /std/collections/*

[require(forall(k in 0..count(xs)) { xs[k] > 0 }), effects(heap_alloc), return<int>]
first_positive<T>([vector<T>] xs) {
  return(1)
}

[effects(heap_alloc), return<int>]
main() {
  [vector<i32> mut] narrow{vector<i32>(1, 2)}
  [vector<i64> mut] wide{vector<i64>(1i64, 2i64)}
  PUSH
  return(first_positive<i32>(narrow) + first_positive<i64>(wide))
}
)";
  for (const std::string &backend : {std::string("vm"), std::string("optexe")}) {
    std::string holds = source;
    holds.replace(holds.find("PUSH"), 4, "narrow.push(3)");
    CHECK(runOn(backend, "template_holds_" + backend, holds).code == 2);
    std::string fails = source;
    fails.replace(fails.find("PUSH"), 4, "wide.push(0i64)");
    const RunOutcome outcome = runOn(backend, "template_fails_" + backend, fails);
    CHECK(outcome.code == 3);
    CHECK(outcome.errors.find("requirement contract failed on /first_positive__t") !=
          std::string::npos);
  }
}

TEST_CASE("an implication clause holds when its premise is false") {
  const std::string source = R"(
[require(n > 0 -> false), return<int>]
unused_guard([i32] n) {
  return(n)
}

[return<int>]
main() {
  return(unused_guard(0))
}
)";
  const RunOutcome outcome = runOn("vm", "vacuous", source);
  CHECK(outcome.code == 0);
}

TEST_CASE("a contract clause that is not a bool is a semantic error") {
  const std::string source =
      "[require(forall(k in 0..n) { k }), return<int>]\nf([i32] n) { return(n) }\n"
      "[return<int>]\nmain() { return(f(1)) }\n";
  const RunOutcome outcome = runOn("vm", "not_bool", source);
  CHECK(outcome.code != 0);
  CHECK(outcome.errors.find("/f__require_clause_0") != std::string::npos);
}

TEST_CASE("a contract clause that calls an impure function is a semantic error") {
  const std::string source = R"(
[effects(io_out), return<bool>]
noisy([i32] k) {
  print_line(k)
  return(true)
}

[require(forall(k in 0..n) { noisy(k) }), return<int>]
f([i32] n) {
  return(n)
}

[return<int>]
main() {
  return(f(1))
}
)";
  const RunOutcome outcome = runOn("vm", "impure", source);
  CHECK(outcome.code != 0);
  CHECK(outcome.errors.find("/f__require_clause_0") != std::string::npos);
}

TEST_CASE("an ensure clause with a quantifier reads the single-type return spelling") {
  const std::string source = R"(
[ensure(forall(k in 0..3) { k < result }), i32]
checked([i32] n) {
  return(n)
}

[i32]
main() {
  return(checked(MAIN_ARGUMENT))
}
)";
  for (const std::string &backend : {std::string("vm"), std::string("optexe")}) {
    std::string holds = source;
    holds.replace(holds.find("MAIN_ARGUMENT"), 13, "4");
    CHECK(runOn(backend, "short_holds_" + backend, holds).code == 4);
    std::string fails = source;
    fails.replace(fails.find("MAIN_ARGUMENT"), 13, "2");
    const RunOutcome outcome = runOn(backend, "short_fails_" + backend, fails);
    CHECK(outcome.code == 3);
    CHECK(outcome.errors.find("ensure contract failed on /checked: ") != std::string::npos);
  }
}

TEST_CASE("an ensure clause with a quantifier on a template reads the single-type spelling") {
  const std::string source = R"(
[ensure(forall(k in 0..3) { k < result }), i32]
widen<T>([T] value) {
  return(ARGUMENT)
}

[i32]
main() {
  return(widen<i32>(1))
}
)";
  for (const std::string &backend : {std::string("vm"), std::string("optexe")}) {
    std::string holds = source;
    holds.replace(holds.find("ARGUMENT"), 8, "4");
    CHECK(runOn(backend, "short_template_holds_" + backend, holds).code == 4);
    std::string fails = source;
    fails.replace(fails.find("ARGUMENT"), 8, "2");
    const RunOutcome outcome = runOn(backend, "short_template_fails_" + backend, fails);
    CHECK(outcome.code == 3);
  }
}

TEST_CASE("an ensure clause with a quantifier and no return type is still the named error") {
  const std::string source = R"(
[ensure(forall(k in 0..3) { k < 5 })]
f() {
  return(1)
}

[i32]
main() {
  return(f())
}
)";
  const RunOutcome outcome = runOn("vm", "no_return_type", source);
  CHECK(outcome.code != 0);
  CHECK(outcome.errors.find("needs a return type on /f") != std::string::npos);
}

TEST_SUITE_END();
