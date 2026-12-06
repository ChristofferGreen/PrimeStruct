#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

// Callee effects at call sites (docs/spec/language-core.md, Effects): every effect a callee declares with
// `[effects(...)]` must be active in the caller.

TEST_SUITE_BEGIN("primestruct.semantics.calls_flow.effects");

TEST_CASE("std net call requires net_io effect in caller") {
  const std::string source = R"(
import /std/net/*

[return<int>]
main() {
  return(listen(0i32, 4i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/std/net/listen requires net_io effect in /main") != std::string::npos);
}

TEST_CASE("std net call validates when caller declares net_io") {
  const std::string source = R"(
import /std/net/*

[return<int> effects(net_io)]
main() {
  return(listen(0i32, 4i32))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("plain call requires callee declared effects") {
  const std::string source = R"(
[return<int> effects(heap_alloc)]
make_count() {
  return(1i32)
}

[return<int> effects(io_out)]
main() {
  return(make_count())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/make_count requires heap_alloc effect in /main") != std::string::npos);
}

TEST_CASE("callee with effects(none) needs no caller effects") {
  const std::string source = R"(
[return<int> effects(none)]
add_one([i32] value) {
  return(plus(value, 1i32))
}

[return<int> effects(heap_alloc)]
main() {
  return(add_one(1i32))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("file_write in caller satisfies callee file_read") {
  const std::string source = R"(
[return<int> effects(file_read)]
read_size() {
  return(0i32)
}

[return<int> effects(file_write)]
main() {
  return(read_size())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("method call requires callee declared effects") {
  const std::string source = R"(
Logger() {
  [i32] level{0i32}

  [return<int> effects(io_err)]
  report() {
    print_line_error("report"utf8)
    return(this.level)
  }
}

[return<int> effects(io_out)]
main() {
  [Logger] logger{Logger{}}
  return(logger.report())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/Logger/report requires io_err effect in /main") != std::string::npos);
}

TEST_CASE("method call validates when caller declares callee effects") {
  const std::string source = R"(
Logger() {
  [i32] level{0i32}

  [return<int> effects(io_err)]
  report() {
    print_line_error("report"utf8)
    return(this.level)
  }
}

[return<int> effects(io_out io_err)]
main() {
  [Logger] logger{Logger{}}
  return(logger.report())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("monomorphized template call requires callee declared effects") {
  const std::string source = R"(
[return<T> effects(heap_alloc)]
keep<T>([T] value) {
  return(value)
}

[return<int> effects(io_out)]
main() {
  return(keep<i32>(3i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/keep requires heap_alloc effect in /main") != std::string::npos);
}

TEST_CASE("lambda body is checked against enclosing definition effects") {
  const std::string source = R"(
[return<int> effects(task)]
work([i32] value) {
  return(value)
}

[return<int> effects(io_out)]
main() {
  [auto] run{[]([i32] value) { return(work(value)) }}
  return(run(1i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/work requires task effect in a lambda in /main") != std::string::npos);
}

TEST_CASE("lambda body inherits enclosing definition effects") {
  const std::string source = R"(
[return<int> effects(task)]
work([i32] value) {
  return(value)
}

[return<int> effects(io_out task)]
main() {
  [auto] run{[]([i32] value) { return(work(value)) }}
  return(run(1i32))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("calling a Function value needs none of its closures' effects") {
  // The closure's io_err comes from main; the holder that calls it through Function declares only heap_alloc.
  const std::string source = R"(
import /std/collections/*

[struct]
Holder {
  [Function<i32, i32> mut] handler

  [mut return<i32> effects(heap_alloc)]
  run([i32] x) {
    return(this.handler(x))
  }
}

[return<int> effects(heap_alloc, io_err)]
main() {
  [Holder mut] holder{Holder{[handler] Function<i32, i32>{[]([i32] x) { return(x + 1i32) }}}}
  return(holder.run(1i32))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
  CHECK(error.empty());
}

TEST_CASE("field access resolves the struct payload of a try and of a question mark") {
  const auto source = [](const std::string &field) {
    std::string text = R"(
[struct]
Pair() {
  [i32] left{0i32}
  [i32] right{0i32}
}

[return<Result<Pair, i32>> effects(none)]
make_pair() {
  return(Result.ok(Pair{[left] 1i32, [right] 2i32}))
}

[effects(io_out)]
on_failure([i32] err) {
  print_line(err)
}

[return<i32> effects(io_out) on_error<i32, /on_failure>]
main() {
  [i32] a{try(make_pair()).FIELD}
  [i32] b{make_pair()?.FIELD}
  return(plus(a, b))
}
)";
    const size_t at = text.find("FIELD");
    text.replace(text.find("FIELD", at + 1), 5, field);
    text.replace(at, 5, field);
    return text;
  };
  std::string error;
  CHECK(validateProgram(source("right"), "/main", error));
  CHECK(error.empty());
  error.clear();
  const std::string missing = source("missing");
  const size_t tryOffset = missing.find("try(make_pair())");
  REQUIRE(tryOffset != std::string::npos);
  const int tryLine =
      1 + static_cast<int>(std::count(missing.begin(), missing.begin() + tryOffset, '\n'));
  primec::SemanticDiagnosticInfo diagnosticInfo;
  CHECK_FALSE(validateProgramReportingDiagnostic(missing, "/main", error, diagnosticInfo));
  CHECK(error.find("unknown field: missing") != std::string::npos);
  CHECK(diagnosticInfo.hasPrimarySpan);
  CHECK(diagnosticInfo.primarySpan.line == tryLine);
}

TEST_CASE("field access on a try of a scalar payload needs a struct receiver") {
  const std::string source = R"(
[return<Result<i32, i32>> effects(none)]
make_value() {
  return(Result.ok(1i32))
}

[effects(io_out)]
on_failure([i32] err) {
  print_line(err)
}

[return<i32> effects(io_out) on_error<i32, /on_failure>]
main() {
  [i32] a{try(make_value()).left}
  return(a)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("field access requires struct receiver") != std::string::npos);
}

TEST_CASE("effects(none) declares a definition without effects") {
  const std::string source = R"(
[effects(none), return<int>]
twice([int] value) {
  return(value)
}

[effects(heap_alloc), return<int>]
main() {
  return(twice(2i32))
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("effects(none) definition cannot print") {
  const std::string source = R"(
[effects(none), return<int>]
main() {
  print_line("hi"utf8)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("print_line requires io_out effect") != std::string::npos);
}

TEST_CASE("effects(none) execution cannot print") {
  const std::string source = R"(
[return<int>]
main() {
  [effects(none)] print_line("hi"utf8)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("print_line requires io_out effect") != std::string::npos);
}

TEST_CASE("unannotated callee requires the default effects in the caller") {
  const std::string source = R"(
[return<int>]
helper() {
  return(1i32)
}

[effects(heap_alloc), return<int>]
main() {
  return(helper())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/helper requires io_err effect in /main") != std::string::npos);
  CHECK(error.find("the callee declares no [effects]") != std::string::npos);
  CHECK(error.find("[effects(none)]") != std::string::npos);
}

TEST_CASE("unannotated callee requires every default effect") {
  const std::string source = R"(
[return<int>]
helper() {
  return(1i32)
}

[effects(io_out), return<int>]
main() {
  return(helper())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/helper requires io_err effect in /main") != std::string::npos);
}

TEST_CASE("unannotated callee passes when the caller holds the default effects") {
  const std::string source = R"(
[return<int>]
helper() {
  return(1i32)
}

[effects(heap_alloc, io_out, io_err), return<int>]
main() {
  return(helper())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("unannotated callee passes from an unannotated caller") {
  const std::string source = R"(
[return<int>]
helper() {
  return(1i32)
}

[return<int>]
main() {
  return(helper())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("unannotated method requires the default effects in the caller") {
  const std::string source = R"(
[struct]
Counter() {
  [i32] value{0i32}

  [return<i32>]
  current() {
    return(this.value)
  }
}

[effects(heap_alloc), return<int>]
main() {
  [Counter] counter{Counter{}}
  return(counter.current())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("/Counter/current requires io_err effect in /main") != std::string::npos);
}

TEST_CASE("building a struct value needs no effects of the caller") {
  const std::string source = R"(
[struct]
Point() {
  [i32] x{0i32}
  [i32] y{0i32}
}

[effects(none), return<int>]
main() {
  [Point] point{Point{1i32, 2i32}}
  return(point.x)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("an effects(none) callee called from an effects(none) caller passes") {
  const std::string source = R"(
[effects(none), return<int>]
helper() {
  return(1i32)
}

[effects(none), return<int>]
main() {
  return(helper())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("Function boxing checks boxed callee and closure effects against caller") {
  SUBCASE("rejects boxing a net_io named function explicitly without net_io") {
    const std::string source = R"(
[effects(net_io), return<void>]
send_net() {}

[effects(heap_alloc), return<int>]
main() {
  [Function<void> mut] f{Function<void>{send_net}}
  f()
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("boxing /send_net into Function requires net_io effect in /main") !=
                      std::string::npos,
                  error);
  }

  SUBCASE("rejects boxing a file_write function implicitly into a parameter without file_write or "
          "file_read") {
    const std::string source = R"(
[effects(file_write), return<void>]
write_file() {}

[effects(heap_alloc), return<void>]
invoke_fn([Function<void> mut] f) {
  f()
}

[effects(heap_alloc), return<int>]
main() {
  invoke_fn(write_file)
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(
        error.find("boxing /write_file into Function requires file_read effect in /main") !=
            std::string::npos,
        error);
  }

  SUBCASE("rejects boxing an unannotated default-effects function without caller default effects") {
    const std::string source = R"(
[return<i32>]
implicit_io([i32] x) {
  return(plus(x, 1i32))
}

[effects(heap_alloc), return<int>]
main() {
  [Function<i32, i32> mut] f{Function<i32, i32>{/implicit_io}}
  return(f(1i32))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("boxing /implicit_io into Function requires io_err effect in /main") !=
                      std::string::npos,
                  error);
  }

  SUBCASE("rejects boxing a callable struct whose call method requires net_io") {
    const std::string source = R"(
[struct]
NetCaller() {
  [effects(net_io), return<i32>]
  call([i32] x) {
    return(x)
  }
}

[effects(heap_alloc), return<int>]
main() {
  [Function<i32, i32> mut] f{Function<i32, i32>{NetCaller{}}}
  return(f(1i32))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(
        error.find("boxing /NetCaller/call into Function requires net_io effect in /main") !=
            std::string::npos,
        error);
  }

  SUBCASE("rejects boxing inside an omitted struct field default without target effects") {
    const std::string source = R"(
[effects(net_io), return<void>]
send_net() {}

[struct]
Hidden() {
  [Function<void> mut] f{Function<void>{send_net}}
}

[effects(heap_alloc), return<int>]
main() {
  [Hidden] h{Hidden{}}
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("boxing /send_net into Function requires net_io effect in /main") !=
                      std::string::npos,
                  error);
  }

  SUBCASE("rejects boxing pure target inside an omitted struct field default without heap_alloc") {
    const std::string source = R"(
[effects(none), return<void>]
pure_fn() {}

[struct]
Hidden() {
  [Function<void> mut] f{Function<void>{pure_fn}}
}

[effects(none), return<int>]
main() {
  [Hidden] h{Hidden{}}
  return(0i32)
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("requires heap_alloc effect in /main") != std::string::npos, error);
  }

  SUBCASE("accepts boxing net_io, file_write and pure functions when caller holds the effects") {
    const std::string source = R"(
[effects(net_io), return<i32>]
send_net([i32] x) {
  return(x)
}

[effects(file_write), return<i32>]
write_file([i32] x) {
  return(plus(x, 1i32))
}

[effects(none), return<i32>]
pure_fn([i32] x) {
  return(plus(x, 2i32))
}

[effects(heap_alloc, net_io, file_write), return<int>]
main() {
  [Function<i32, i32> mut] a{Function<i32, i32>{send_net}}
  [Function<i32, i32> mut] b{Function<i32, i32>{write_file}}
  [Function<i32, i32> mut] c{Function<i32, i32>{pure_fn}}
  return(plus(plus(a(1i32), b(2i32)), c(3i32)))
}
)";
    std::string error;
    CHECK_MESSAGE(validateProgram(source, "/main", error), error);
    CHECK(error.empty());
  }
}

TEST_CASE("effects(none) rejects invoking effectful Function values and closures") {
  SUBCASE("rejects calling a Function boxed with net_io inside effects(none)") {
    const std::string source = R"(
[effects(net_io), return<i32>]
send_net([i32] x) {
  return(plus(x, 1i32))
}

[effects(none), return<i32>]
pure_run([Function<i32, i32> mut] f, [i32] x) {
  return(f(x))
}

[effects(heap_alloc, net_io), return<int>]
main() {
  [Function<i32, i32> mut] f{Function<i32, i32>{send_net}}
  return(pure_run(f, 4i32))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("Function/call requires net_io effect in /pure_run") !=
                      std::string::npos,
                  error);
  }

  SUBCASE("rejects calling a net_io closure inside generic effects(none) helper") {
    const std::string source = R"(
[effects(net_io), return<i32>]
send_net([i32] x) {
  return(plus(x, 1i32))
}

[effects(none), return<i32>]
run<F>([F] step, [i32] x) {
  return(step.call(x))
}

[effects(net_io), return<int>]
main() {
  return(run([]([i32] x) { return(send_net(x)) }, 4i32))
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(error.find("/main__lambda0/call requires net_io effect in /run") !=
                      std::string::npos,
                  error);
  }

  SUBCASE("accepts calling a pure Function in effects(none) when creator holds heap_alloc") {
    const std::string source = R"(
[effects(none), return<i32>]
pure_fn([i32] x) {
  return(multiply(x, 2i32))
}

[effects(none), return<i32>]
pure_run([Function<i32, i32> mut] f, [i32] x) {
  return(f(x))
}

[effects(heap_alloc), return<int>]
main() {
  [Function<i32, i32> mut] f{Function<i32, i32>{pure_fn}}
  return(pure_run(f, 3i32))
}
)";
    std::string error;
    CHECK_MESSAGE(validateProgram(source, "/main", error), error);
    CHECK(error.empty());
  }
}

TEST_CASE("user functions containing __lambda or __Function names remain effect checked") {
  SUBCASE("rejects calling user helper__lambda0 with net_io from effects(none)") {
    const std::string source = R"(
[effects(net_io), return<int>]
helper__lambda0() {
  return(1i32)
}

[effects(none), return<int>]
main() {
  return(helper__lambda0())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(
        error.find("/helper__lambda0 requires net_io effect in /main") != std::string::npos, error);
  }

  SUBCASE("rejects calling user helper__lambda0 with net_io from effectful io_out caller") {
    const std::string source = R"(
[effects(net_io), return<int>]
helper__lambda0() {
  return(1i32)
}

[effects(io_out), return<int>]
main() {
  return(helper__lambda0())
}
)";
    std::string error;
    CHECK_FALSE(validateProgram(source, "/main", error));
    CHECK_MESSAGE(
        error.find("/helper__lambda0 requires net_io effect in /main") != std::string::npos, error);
  }

  SUBCASE(
      "rejects calling user __Function0/call with net_io from effects(none) or effects(io_out)") {
    for (const char *effectsAttr : {"effects(none)", "effects(io_out)"}) {
      const std::string source = std::string(R"(
namespace __Function0 {
  [effects(net_io), return<int>]
  call() {
    return(1i32)
  }
}

[)") + effectsAttr + R"(, return<int>]
main() {
  return(/__Function0/call())
}
)";
      std::string error;
      CHECK_FALSE(validateProgram(source, "/main", error));
      CHECK_MESSAGE(error.find("/__Function0/call requires net_io effect in /main") !=
                        std::string::npos,
                    error);
    }
  }

  SUBCASE("accepts calling user helper__lambda0 when caller holds its declared effects") {
    const std::string source = R"(
[effects(io_out), return<int>]
helper__lambda0() {
  return(1i32)
}

[effects(io_out), return<int>]
main() {
  return(helper__lambda0())
}
)";
    std::string error;
    CHECK_MESSAGE(validateProgram(source, "/main", error), error);
    CHECK(error.empty());
  }
}

TEST_SUITE_END();
