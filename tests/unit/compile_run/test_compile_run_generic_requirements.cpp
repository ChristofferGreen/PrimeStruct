#include "test_compile_run_helpers.h"

#include <string>
#include <string_view>
#include <vector>

TEST_SUITE_BEGIN("primestruct.compile.run.generic_requirements");

namespace {

void expectBackendsExit(std::string_view nameStem,
                        const std::string &source,
                        int expectedExit) {
  const std::string stem{nameStem};
  const std::string srcPath = writeTemp(stem + ".prime", source);
  const std::string nativePath =
      (testScratchPath("") / ("primec_" + stem + "_native")).string();

  const std::string vmCmd =
      "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == expectedExit);

  const std::string nativeCmd = "./primec --emit=native " + quoteShellArg(srcPath) + " -o " +
                                quoteShellArg(nativePath) + " --entry /main";
  CHECK(runCommand(nativeCmd) == 0);
  CHECK(runCommand(quoteShellArg(nativePath)) == expectedExit);
}

void expectVmOptexeNativeExit(std::string_view nameStem,
                              const std::string &source,
                              int expectedExit) {
  const std::string stem{nameStem};
  const std::string srcPath = writeTemp(stem + ".prime", source);
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main") ==
        expectedExit);
  for (const char *kind : {"optexe", "native"}) {
    const std::string outPath = (testScratchPath("") / ("primec_" + stem + "_" + kind)).string();
    CHECK(runCommand("./primec --emit=" + std::string(kind) + " " + quoteShellArg(srcPath) +
                     " -o " + quoteShellArg(outPath) + " --entry /main") == 0);
    CHECK(runCommand(quoteShellArg(outPath)) == expectedExit);
  }
}

void expectPrimecDiagnostic(std::string_view nameStem,
                            const std::string &source,
                            const std::vector<std::string> &needles) {
  const std::string stem{nameStem};
  const std::string srcPath = writeTemp(stem + ".prime", source);
  const std::string errPath =
      (testScratchPath("") / ("primec_" + stem + "_err.txt")).string();

  const std::string compileCmd =
      "./primec --emit=ir " + quoteShellArg(srcPath) + " --entry /main"
      " > /dev/null 2> " +
      quoteShellArg(errPath);
  CHECK(runCommand(compileCmd) == 2);
  const std::string error = readFile(errPath);
  INFO(error);
  for (const std::string &needle : needles) {
    CHECK(error.find(needle) != std::string::npos);
  }
}

} // namespace

TEST_CASE("generic same-type and value requirements execute across backends") {
  const std::string source = R"(
[return<T> require(typeof<left> == typeof<right>, N > 0)]
checked_sum<N,T>([T] left, [T] right) {
  return(plus(left, right))
}

[return<int>]
main() {
  return(checked_sum<3,i32>(6i32, 7i32))
}
)";

  expectBackendsExit("generic_requirements_same_type_value", source, 13);
}

TEST_CASE("constrained overload selection executes the only viable candidate") {
  const std::string source = R"(
[return<i32> require(type_equals<typeof<value>, i64>())]
classify<T>([T] value) {
  return(1i32)
}

[return<i32> require(type_equals<typeof<value>, i32>())]
classify<T>([T] value) {
  return(plus(value, 1i32))
}

[return<int>]
main() {
  return(classify(40i32))
}
)";

  expectBackendsExit("generic_requirements_overload_selection", source, 41);
}

TEST_CASE("selected ct_if branches execute and discarded branches stay inert") {
  const std::string source = R"(
[return<i32>]
pick_then<T>([T] value) {
  [i32 mut] result{0i32}
  ct_if(type_equals<typeof<value>, i32>()) {
    assign(result, plus(value, 2i32))
  } else {
    missing_runtime_or_lowering_path(value)
  }
  return(result)
}

[return<i32>]
pick_else<T>([T] value) {
  [i32] result{ct_if(type_equals<typeof<value>, i32>()) {
    missing_runtime_or_lowering_path(value)
  } else {
    5i32
  }}
  return(result)
}

[return<int>]
main() {
  return(plus(pick_then(15i32), pick_else(1.5f32)))
}
)";

  expectBackendsExit("generic_requirements_ct_if_selected", source, 22);
}

TEST_CASE("direct requirement failures include call and predicate provenance") {
  const std::string source = R"(
[return<T> require(typeof<value> == i32)]
only_i32<T>([T] value) {
  return(value)
}

[return<int>]
main() {
  [f32] bad{only_i32<f32>(4.0f32)}
  return(0i32)
}
)";

  expectPrimecDiagnostic(
      "generic_requirements_direct_failure",
      source,
      {"direct requirement check failed on /only_i32",
       "category: unsatisfied requirement predicate",
       "require transform: /only_i32",
       "predicate source: /std/meta/type_equals<typeof<value>, i32>()",
       "concrete facts:",
       "type_fact:typeof<value>",
       "type equality failed: f32 != i32",
       "hint: pass values or types that satisfy the require(...) predicate"});
}

TEST_CASE("requirement diagnostics improve unconstrained generic failures") {
  const std::string unconstrainedSource = R"(
[return<T>]
only_i32_unconstrained<T>([T] value) {
  [i32] narrowed{value}
  return(narrowed)
}

[return<int>]
main() {
  [f32] bad{only_i32_unconstrained<f32>(4.0f32)}
  return(0i32)
}
)";

  expectPrimecDiagnostic(
      "generic_requirements_unconstrained_failure",
      unconstrainedSource,
      {"only_i32_unconstrained",
       "binding initializer type mismatch",
       "PSC1005"});

  const std::string constrainedSource = R"(
[return<T> require(typeof<value> == i32)]
only_i32<T>([T] value) {
  return(value)
}

[return<int>]
main() {
  [f32] bad{only_i32<f32>(4.0f32)}
  return(0i32)
}
)";

  expectPrimecDiagnostic(
      "generic_requirements_constrained_failure",
      constrainedSource,
      {"direct requirement check failed on /only_i32",
       "predicate source: /std/meta/type_equals<typeof<value>, i32>()",
       "type equality failed: f32 != i32",
       "hint: pass values or types that satisfy the require(...) predicate"});
}

TEST_CASE("constrained overload diagnostics cover ambiguity and value failures") {
  const std::string ambiguousSource = R"(
[return<T> require(type_equals<typeof<value>, i32>())]
choose<T>([T] value) {
  return(value)
}

[return<T> require(is_type<i32>())]
choose<T>([T] value) {
  return(value)
}

[return<int>]
main() {
  return(choose(4i32))
}
)";

  expectPrimecDiagnostic(
      "generic_requirements_overload_ambiguous",
      ambiguousSource,
      {"call site:",
       "ambiguous requirement overload for /choose",
       "viable candidates:",
       "requirements satisfied:",
       "concrete inferred argument facts:",
       "arg0 type=i32",
       "hint: make the overload requirements mutually exclusive"});

  const std::string valueFailureSource = R"(
[return<i32> require(N > 0)]
positive_index<N>() {
  return(1i32)
}

[return<int>]
main() {
  return(positive_index<0>())
}
)";

  expectPrimecDiagnostic(
      "generic_requirements_value_failure",
      valueFailureSource,
      {"requirement predicate not satisfied: /std/meta/value_greater",
       "category: unsatisfied requirement predicate",
       "require transform: /positive_index",
       "literal_compile_time_argument:0",
       "value predicate failed: 0 > 0",
       "hint: pass values or types that satisfy the require(...) predicate"});
}

TEST_CASE("compile-time effect rejections surface through primec diagnostics") {
  const std::string source = R"(
[effects(file_read), return<bool>]
needs_file() {
  return(true)
}

[return<int> require(needs_file())]
identity([int] value) {
  return(value)
}

[return<int>]
main() {
  return(identity(4i32))
}
)";

  expectPrimecDiagnostic(
      "generic_requirements_compile_time_effect",
      source,
      {"compile-time effect opt-in rejected: /needs_file",
       "category: denied compile-time effect",
       "denied compile-time effect in user requirement predicate "
       "/needs_file: file_read",
       "missing effects<compiletime>(file_read)",
       "hint: add effects<compiletime>(...) for the required "
       "compile-time host effect"});
}

namespace {

// Runtime contracts execute on the exe and vm paths on every platform; the
// native backend consumes the same lowered IR but only builds on macOS.
void expectExeAndVmExit(std::string_view nameStem,
                        const std::string &source,
                        int expectedExit) {
  const std::string stem{nameStem};
  const std::string srcPath = writeTemp(stem + ".prime", source);

  const std::string vmCmd =
      "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main";
  CHECK(runCommand(vmCmd) == expectedExit);
}

void expectVmRuntimeContractFailure(std::string_view nameStem,
                                    const std::string &source,
                                    const std::string &messageNeedle) {
  const std::string stem{nameStem};
  const std::string srcPath = writeTemp(stem + ".prime", source);
  const std::string errPath =
      (testScratchPath("") / ("primec_" + stem + "_err.txt")).string();
  const std::string vmCmd = "./primec --emit=vm " + quoteShellArg(srcPath) +
                            " --entry /main 2> " + quoteShellArg(errPath);
  CHECK(runCommand(vmCmd) == 3);
  const std::string error = readFile(errPath);
  INFO(error);
  CHECK(error.find(messageNeedle) != std::string::npos);
}

} // namespace

TEST_CASE("runtime count contract admits callers it cannot prove statically") {
  const std::string source = R"(
import /std/collections/vector

[return<int> require(count(values) > 0) effects(none)]
first_value([vector<int>] values) {
  return(at(values, 0))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<int> mut] values{}
  push(values, 41)
  push(values, 7)
  return(minus(first_value(values), 34))
}
)";

  expectExeAndVmExit("runtime_contract_count_pass", source, 7);
}

TEST_CASE("runtime count contract failure exits with the contract message") {
  const std::string source = R"(
import /std/collections/vector

[return<int> require(count(values) > 0) effects(none)]
first_value([vector<int>] values) {
  return(at(values, 0))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<int> mut] values{}
  return(first_value(values))
}
)";

  expectExeAndVmExit("runtime_contract_count_fail", source, 3);
  expectVmRuntimeContractFailure(
      "runtime_contract_count_fail_message",
      source,
      "requirement contract failed on /first_value: "
      "greater_than(count(values), 0i32)");
}

TEST_CASE("runtime integer parameter contracts check each call boundary") {
  const std::string passSource = R"(
[return<int> require(n > 0)]
checked_div([int] total, [int] n) {
  return(divide(total, n))
}

[return<int>]
main() {
  return(checked_div(12, 3))
}
)";

  expectExeAndVmExit("runtime_contract_int_param_pass", passSource, 4);

  const std::string failSource = R"(
[return<int> require(n > 0)]
checked_div([int] total, [int] n) {
  return(divide(total, n))
}

[return<int>]
main() {
  return(checked_div(12, 0))
}
)";

  expectExeAndVmExit("runtime_contract_int_param_fail", failSource, 3);
  expectVmRuntimeContractFailure(
      "runtime_contract_int_param_fail_message",
      failSource,
      "requirement contract failed on /checked_div: "
      "greater_than(n, 0i32)");
}

TEST_CASE("runtime contracts stay rejected on the program entry definition") {
  const std::string source = R"(
[return<int> require(count(values) > 0)]
main([array<string>] values) {
  return(0)
}
)";

  expectPrimecDiagnostic(
      "runtime_contract_entry_rejected",
      source,
      {"runtime require(...) contracts are not supported on the program "
       "entry definition: /main",
       "greater_than(count(values), 0i32)"});
}

TEST_CASE("non-checkable runtime require operands stay compile-time errors") {
  const std::string source = R"(
[return<f32> require(scale > 0)]
scaled([f32] scale) {
  return(scale)
}

[return<int>]
main() {
  [f32] value{scaled(2.0f32)}
  return(0i32)
}
)";

  expectPrimecDiagnostic(
      "runtime_contract_unsupported_operand",
      source,
      {"direct requirement check failed on /scaled",
       "invalid requirement predicate /std/meta/value_greater",
       "non-constant value operand for requirement predicate "
       "/std/meta/value_greater: scale",
       "hint: make the require(...) predicate a supported compile-time "
       "predicate with available concrete facts."});
}

// TODO-4747 Phase 1: self- and mutually-recursive definitions with scalar
// parameters/return now lower to real Call/CallVoid instead of being
// rejected at compile time. These exercise that path end to end across the
// vm and cpp backends (not just compile success - the actual numeric
// result), including the mutual-recursion forward-reference case that
// depends on the placeholder-imm fixup pass.

TEST_CASE("self-recursive scalar function computes factorial across backends") {
  const std::string source = R"(
[return<i32>]
fact([i32] n) {
  if(less_than(n, 2i32)) {
    return(1i32)
  }
  return(multiply(n, fact(minus(n, 1i32))))
}

[return<int>]
main() {
  return(fact(5i32))
}
)";

  expectBackendsExit("recursion_factorial_self_recursive", source, 120);
}

TEST_CASE("self-recursive scalar function with two recursive calls computes fibonacci") {
  const std::string source = R"(
[return<i32>]
fib([i32] n) {
  if(less_than(n, 2i32)) {
    return(n)
  }
  return(plus(fib(minus(n, 1i32)), fib(minus(n, 2i32))))
}

[return<int>]
main() {
  return(fib(10i32))
}
)";

  expectBackendsExit("recursion_fibonacci_self_recursive", source, 55);
}

TEST_CASE("mutually recursive scalar functions resolve forward call references across backends") {
  const std::string source = R"(
[return<bool>]
isEven([i32] n) {
  if(equal(n, 0i32)) {
    return(true)
  }
  return(isOdd(minus(n, 1i32)))
}

[return<bool>]
isOdd([i32] n) {
  if(equal(n, 0i32)) {
    return(false)
  }
  return(isEven(minus(n, 1i32)))
}

[return<int>]
main() {
  if(isEven(10i32)) {
    return(1i32)
  }
  return(0i32)
}
)";

  expectBackendsExit("recursion_mutual_is_even_odd", source, 1);
}

TEST_CASE("an overload on a generic struct runs instead of the bare template overload") {
  const std::string source = R"(
[struct]
App<S>() {
  [S mut] state{}
}

[return<i32>]
mode<S>([App<S>] h) {
  return(10i32)
}

[return<i32>]
mode<H>([H] h) {
  return(1i32)
}

[return<int>]
main() {
  [App<i32>] app{App<i32>{3i32}}
  return(plus(mode(app), mode(5i32)))
}
)";

  expectBackendsExit("generic_struct_overload_specificity", source, 11);
}

TEST_CASE("a Reference parameter picks the more specific generic overload on every backend") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

namespace lib {
  [struct]
  Response() {
    [public i32 mut] status{200i32}
  }

  [return<i32>]
  mode<H>([H] h, [Reference<Response> mut] out) {
    return(0i32)
  }

  [return<i32>]
  mode<S>([Box<S>] h, [Reference<Response> mut] out) {
    return(1i32)
  }

  [return<i32>]
  run<H>([H] h, [Reference<Response> mut] out) {
    return(/lib/mode(h, out))
  }
}

[return<int>]
main() {
  [/lib/Response mut] v{/lib/Response{}}
  [Box<i32>] b{Box<i32>{3i32}}
  return(/lib/run(b, location(v)))
}
)";

  expectBackendsExit("generic_overload_reference_parameter", source, 1);
}

TEST_CASE("a ref-captured variable picks the more specific generic overload on every backend") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h, [i32] n) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h, [i32] n) {
  return(1i32)
}

[return<int>]
main() {
  [i32 mut] n{5i32}
  [Box<i32>] b{Box<i32>{3i32}}
  [auto] f{[ref n]([Box<i32>] h) { return(/mode(h, n)) }}
  return(f(b))
}
)";

  expectBackendsExit("generic_overload_ref_captured_value", source, 1);
}

TEST_CASE("an unqualified generic overload call in a struct method picks the specific one") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(1i32)
}

[struct]
Wrap<N>() {
  [public N mut] next

  [return<i32>]
  ask() {
    return(mode(this.next))
  }
}

[return<int>]
main() {
  [Wrap<Box<i32>> mut] w{Wrap<Box<i32>>{Box<i32>{3i32}}}
  return(w.ask())
}
)";

  expectBackendsExit("generic_overload_call_in_method", source, 1);
}

TEST_CASE("an unqualified generic overload call in a namespace picks the specific one") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(1i32)
}

namespace lib {
  [return<i32>]
  ask([Box<i32>] b) {
    return(mode(b))
  }
}

[return<int>]
main() {
  return(/lib/ask(Box<i32>{3i32}))
}
)";

  expectBackendsExit("generic_overload_call_in_namespace", source, 1);
}

TEST_CASE("an unqualified generic overload call in a lambda picks the specific one") {
  const std::string source = R"(
[struct]
Box<S>() {
  [public S mut] state
}

[return<i32>]
mode<H>([H] h) {
  return(0i32)
}

[return<i32>]
mode<S>([Box<S>] h) {
  return(1i32)
}

[return<int>]
main() {
  [Box<i32>] b{Box<i32>{3i32}}
  f{[b]([i32] k) { return(mode(b)) }}
  return(f(1i32))
}
)";

  expectBackendsExit("generic_overload_call_in_lambda", source, 1);
}

TEST_CASE("T{} in a generic body makes the default of the instantiated struct") {
  const std::string source = R"(
[struct]
Visits() {
  [i32 mut] count{7i32}
}

[return<T>]
make_default<T>() {
  [T] value{T{}}
  return(value)
}

[return<int>]
main() {
  return(make_default<Visits>().count)
}
)";

  expectBackendsExit("generic_type_parameter_default", source, 7);
}

TEST_CASE("a generic struct field can default to T{}") {
  const std::string source = R"(
[struct]
Visits() {
  [i32 mut] count{7i32}
}

[struct]
Box<T>() {
  [T] initial{T{}}
  [i32] tag{2i32}
}

[return<int>]
main() {
  [Box<Visits>] box{Box<Visits>{}}
  return(box.initial.count + box.tag)
}
)";

  expectBackendsExit("generic_field_type_parameter_default", source, 9);
}

TEST_CASE("T{} of a primitive type argument says to write the value") {
  const std::string source = R"(
[return<T>]
make_default<T>() {
  [T] value{T{}}
  return(value)
}

[return<int>]
main() {
  return(make_default<i32>())
}
)";

  expectPrimecDiagnostic("generic_type_parameter_default_primitive",
                         source,
                         {"default construction T{} requires a struct type, but T is i32"});
}

TEST_CASE("T{} of a struct with a required field is an argument count error") {
  const std::string source = R"(
[struct]
NeedsCount() {
  [i32] count
}

[return<T>]
make_default<T>() {
  [T] value{T{}}
  return(value)
}

[return<int>]
main() {
  return(make_default<NeedsCount>().count)
}
)";

  expectPrimecDiagnostic(
      "generic_type_parameter_default_required_field",
      source,
      {"argument count mismatch for /NeedsCount: missing required field(s): count"});
}

TEST_CASE("a struct brace constructor with missing fields names them and the fixes") {
  const std::string source = R"(
[struct]
Visits() {
  [i32 mut] count{7i32}
}

[struct]
Box() {
  [Visits] initial
}

[return<int>]
main() {
  return(Box{}.initial.count)
}
)";

  expectPrimecDiagnostic("struct_brace_constructor_missing_field",
                         source,
                         {"missing required field(s): initial",
                          "or give the field a default, e.g. [Visits] initial{Visits{}}"});
}

TEST_CASE("an ensure postcondition that holds lets the call return its value") {
  const std::string source = R"(
[return<int> ensure(result >= 0, result <= n)]
clamp_to([int] value, [int] n) {
  if(value < 0) {
    return(0)
  }
  if(value > n) {
    return(n)
  }
  return(value)
}

[return<int>]
main() {
  return(plus(clamp_to(7, 5), clamp_to(minus(0, 4), 9)))
}
)";

  expectBackendsExit("ensure_holds", source, 5);
}

TEST_CASE("a failed ensure postcondition names the definition and the predicate") {
  const std::string source = R"(
[return<int> ensure(result <= n)]
clamp_to([int] value, [int] n) {
  if(value > n) {
    return(plus(n, 100))
  }
  return(value)
}

[return<int>]
main() {
  return(clamp_to(7, 5))
}
)";

  expectBackendsExit("ensure_fails", source, 3);
  expectVmRuntimeContractFailure(
      "ensure_fails_message", source, "ensure contract failed on /clamp_to: less_equal(result, n)");
}

TEST_CASE("an ensure postcondition compares the result for equality") {
  const std::string source = R"(
[return<int> ensure(result == n)]
same_as([int] n) {
  return(plus(n, 1))
}

[return<int>]
main() {
  return(same_as(4))
}
)";

  expectExeAndVmExit("ensure_equality", source, 3);
  expectVmRuntimeContractFailure(
      "ensure_equality_message", source, "ensure contract failed on /same_as: equal(result, n)");
}

TEST_CASE("an ensure of an inlined body still sees a body local called result") {
  const std::string source = R"(
[return<int> ensure(result > 0)]
shifted([int] n) {
  [int] result{0}
  return(plus(n, result))
}

[return<int>]
main() {
  return(shifted(6))
}
)";

  expectExeAndVmExit("ensure_body_local_result", source, 6);
}

TEST_CASE("ensure is refused where it names no returned value") {
  expectPrimecDiagnostic(
      "ensure_parameter_named_result",
      R"(
[return<int> ensure(result > 0)]
f([int] result) {
  return(result)
}

[return<int>]
main() {
  return(f(1))
}
)",
      {"ensure names the returned value `result`, so no parameter of /f may be called `result`"});
  expectPrimecDiagnostic("ensure_duplicate",
                         R"(
[return<int> ensure(result > 0) ensure(result < 9)]
f([int] n) {
  return(n)
}

[return<int>]
main() {
  return(f(1))
}
)",
                         {"duplicate ensure transform; combine predicates into one ensure(...)"});
  expectPrimecDiagnostic(
      "ensure_on_struct",
      R"(
[struct ensure(result > 0)]
Box() {
  [int] x{1}
}

[return<int>]
main() {
  return(1)
}
)",
      {"ensure applies to functions that run on the host, not to struct definitions: /Box"});
  expectPrimecDiagnostic("ensure_on_void",
                         R"(
[return<void> ensure(result > 0)]
f() {
}

[return<int>]
main() {
  f()
  return(0)
}
)",
                         {"ensure needs a returned value to check, but /f returns void"});
}

TEST_CASE("ensure outside a function definition is a diagnostic") {
  expectPrimecDiagnostic(
      "ensure_on_binding",
      R"(
[return<int>]
main() {
  [int ensure(result > 0)] y{1}
  return(y)
}
)",
      {"ensure(...) is a postcondition of a function definition, not of a binding"});
  expectPrimecDiagnostic(
      "ensure_on_entry",
      R"(
[return<int> ensure(result > 0)]
main() {
  return(1)
}
)",
      {"ensure(...) contracts are not supported on the program entry definition: /main"});
}

TEST_CASE("an ensure predicate that the lowering cannot check is an error, not a skipped check") {
  expectPrimecDiagnostic(
      "ensure_unknown_name",
      R"(
[return<int> ensure(foo > 0)]
g([int] n) {
  return(n)
}

[return<int>]
main() {
  return(g(1))
}
)",
      {"unsupported runtime contract predicate operand on /g: greater_than(foo, 0i32)"});
  expectPrimecDiagnostic("ensure_constant_predicate",
                         R"(
[return<int> ensure(1 == 1)]
g([int] n) {
  return(n)
}

[return<int>]
main() {
  return(g(1))
}
)",
                         {"ensure predicate on /g must read the result or a parameter"});
}

TEST_CASE("a bare math builtin in a struct method resolves as in a free function") {
  const std::string source = R"(
import /std/math/*

[struct]
Box<T>() {
  [public T mut] v

  [T effects(none)]
  top([T] lo, [T] hi) {
    return(min(max(this.v, lo), hi))
  }
}

[struct]
Acc() {
  [public f64 mut] total

  [void mut]
  add([f64] x) {
    this.total = max(this.total, abs(x))
  }

  [f64 effects(none)]
  mixed([f64] a, [f64] b, [f64] c) {
    return(max(min(a, b), c) + clamp(this.total, 0.0f64, 2.0f64) + floor(sqrt(16.0f64)) + sin(0.0f64))
  }
}

[return<int>]
main() {
  [Acc mut] a{Acc{1.0f64}}
  a.add(-3.0f64)
  [Box<i32>] b{Box<i32>{9i32}}
  return(convert<int>(a.mixed(5.0f64, 7.0f64, 1.0f64)) + b.top(0i32, 4i32))
}
)";

  expectVmOptexeNativeExit("struct_method_bare_math_builtins", source, 15);
}

TEST_CASE("a struct member named like a math builtin wins over the builtin") {
  const std::string source = R"(
[struct]
Own() {
  [public i32] v

  [return<i32>]
  max([i32] a, [i32] b) {
    return(a + b + 100i32)
  }

  [return<i32>]
  pick() {
    return(max(this, this.v, 2i32))
  }
}

[return<int>]
main() {
  [Own] o{Own{1i32}}
  return(o.pick() - 100i32)
}
)";

  expectVmOptexeNativeExit("struct_method_member_named_max", source, 3);
}

TEST_CASE("a user free function named like a math builtin wins in a struct method") {
  const std::string source = R"(
[return<f64> effects(none)]
max([f64] a, [f64] b) {
  return(a + b)
}

[struct]
S() {
  [public f64] v

  [f64 effects(none)]
  f() {
    return(max(this.v, 2.0f64))
  }
}

[return<int>]
main() {
  [S] s{S{1.0f64}}
  return(convert<int>(s.f()))
}
)";

  expectVmOptexeNativeExit("struct_method_user_free_max", source, 3);
}

TEST_CASE("a bare math builtin in a struct method without the math import is rejected") {
  expectPrimecDiagnostic("struct_method_math_without_import",
                         R"(
[struct]
S() {
  [public f64] v

  [f64 effects(none)]
  f([f64] a) {
    return(max(a, this.v))
  }
}

[return<int>]
main() {
  [S] s{S{1.0f64}}
  return(0i32)
}
)",
                         {"math builtin requires import /std/math/* or /std/math/<name>: max"});
}

TEST_SUITE_END();
