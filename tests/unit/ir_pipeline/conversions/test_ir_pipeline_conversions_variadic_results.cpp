#include <cstring>
#include <string>
#include <vector>

#include "third_party/doctest.h"

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrSerializer.h"
#include "primec/runtime/Vm.h"
#include "../test_ir_pipeline_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.conversions");

TEST_CASE("ir lowerer materializes variadic Result packs with indexed why and try access") {
  const std::string source = R"(
[struct]
ParseError() {
  [i32] code{0i32}
}

namespace ParseError {
  [return<string>]
  why([ParseError] err) {
    return(if(equal(err.code, 7i32), then() { "bad"utf8 }, else() { "other"utf8 }))
  }
}

swallow_parse_error([ParseError] err) {}

[return<Result<i32, ParseError>>]
ok_value([i32] value) {
  return(Result.ok(value))
}

[return<Result<i32, ParseError>>]
fail_bad() {
  return(7i64)
}

[return<int> on_error<ParseError, /swallow_parse_error>]
score_results([args<Result<i32, ParseError>>] values) {
  [i32] head{try(values[0i32])}
  [i32] tailWhyCount{count(Result.why(values[minus(count(values), 1i32)]))}
  return(plus(head, tailWhyCount))
}

[return<int>]
forward([args<Result<i32, ParseError>>] values) {
  return(score_results([spread] values))
}

[return<int>]
forward_mixed([args<Result<i32, ParseError>>] values) {
  return(score_results(ok_value(10i32), [spread] values))
}

[return<int>]
main() {
  return(plus(score_results(ok_value(2i32), fail_bad()),
              plus(forward(ok_value(3i32), fail_bad()),
                   forward_mixed(ok_value(4i32), fail_bad()))))
}
  )";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 24);
}

TEST_CASE("ir lowerer materializes variadic borrowed Result packs with indexed dereference try and why access") {
  const std::string source = R"(
[struct]
ParseError() {
  [i32] code{0i32}
}

namespace ParseError {
  [return<string>]
  why([ParseError] err) {
    return(if(equal(err.code, 7i32), then() { "bad"utf8 }, else() { "other"utf8 }))
  }
}

swallow_parse_error([ParseError] err) {}

[return<Result<i32, ParseError>>]
ok_value([i32] value) {
  return(Result.ok(value))
}

[return<Result<i32, ParseError>>]
fail_bad() {
  return(7i64)
}

[return<int> on_error<ParseError, /swallow_parse_error>]
score_results([args<Reference<Result<i32, ParseError>>>] values) {
  [i32] head{try(dereference(values[0i32]))}
  [i32] tailWhyCount{count(Result.why(dereference(values[minus(count(values), 1i32)])))}
  return(plus(head, tailWhyCount))
}

[return<int>]
forward([args<Reference<Result<i32, ParseError>>>] values) {
  return(score_results([spread] values))
}

[return<int>]
forward_mixed([args<Reference<Result<i32, ParseError>>>] values) {
  [Result<i32, ParseError>] extra{ok_value(10i32)}
  [Reference<Result<i32, ParseError>>] extra_ref{location(extra)}
  return(score_results(extra_ref, [spread] values))
}

[return<int>]
main() {
  [Result<i32, ParseError>] a0{ok_value(2i32)}
  [Result<i32, ParseError>] a1{fail_bad()}
  [Reference<Result<i32, ParseError>>] r0{location(a0)}
  [Reference<Result<i32, ParseError>>] r1{location(a1)}

  [Result<i32, ParseError>] b0{ok_value(3i32)}
  [Result<i32, ParseError>] b1{fail_bad()}
  [Reference<Result<i32, ParseError>>] s0{location(b0)}
  [Reference<Result<i32, ParseError>>] s1{location(b1)}

  [Result<i32, ParseError>] c0{ok_value(4i32)}
  [Result<i32, ParseError>] c1{fail_bad()}
  [Reference<Result<i32, ParseError>>] t0{location(c0)}
  [Reference<Result<i32, ParseError>>] t1{location(c1)}

  return(plus(score_results(r0, r1),
              plus(forward(s0, s1),
                   forward_mixed(t0, t1))))
}
)";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 24);
}

TEST_CASE("ir lowerer materializes variadic pointer Result packs with indexed dereference try and why access") {
  const std::string source = R"(
[struct]
ParseError() {
  [i32] code{0i32}
}

namespace ParseError {
  [return<string>]
  why([ParseError] err) {
    return(if(equal(err.code, 7i32), then() { "bad"utf8 }, else() { "other"utf8 }))
  }
}

swallow_parse_error([ParseError] err) {}

[return<Result<i32, ParseError>>]
ok_value([i32] value) {
  return(Result.ok(value))
}

[return<Result<i32, ParseError>>]
fail_bad() {
  return(7i64)
}

[return<int> on_error<ParseError, /swallow_parse_error>]
score_results([args<Pointer<Result<i32, ParseError>>>] values) {
  [auto] head{try(dereference(values[0i32]))}
  [i32] tailWhyCount{count(Result.why(dereference(values[minus(count(values), 1i32)])))}
  return(plus(head, tailWhyCount))
}

[return<int>]
forward([args<Pointer<Result<i32, ParseError>>>] values) {
  return(score_results([spread] values))
}

[return<int>]
forward_mixed([args<Pointer<Result<i32, ParseError>>>] values) {
  [Result<i32, ParseError>] extra{ok_value(10i32)}
  [Pointer<Result<i32, ParseError>>] extra_ptr{location(extra)}
  return(score_results(extra_ptr, [spread] values))
}

[return<int>]
main() {
  [Result<i32, ParseError>] a0{ok_value(2i32)}
  [Result<i32, ParseError>] a1{fail_bad()}
  [Pointer<Result<i32, ParseError>>] r0{location(a0)}
  [Pointer<Result<i32, ParseError>>] r1{location(a1)}

  [Result<i32, ParseError>] b0{ok_value(3i32)}
  [Result<i32, ParseError>] b1{fail_bad()}
  [Pointer<Result<i32, ParseError>>] s0{location(b0)}
  [Pointer<Result<i32, ParseError>>] s1{location(b1)}

  [Result<i32, ParseError>] c0{ok_value(4i32)}
  [Result<i32, ParseError>] c1{fail_bad()}
  [Pointer<Result<i32, ParseError>>] t0{location(c0)}
  [Pointer<Result<i32, ParseError>>] t1{location(c1)}

  return(plus(score_results(r0, r1),
              plus(forward(s0, s1),
                   forward_mixed(t0, t1))))
}
)";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 24);
}

TEST_CASE("ir lowerer materializes variadic status-only Result packs with indexed error and why access") {
  const std::string source = R"(
[struct]
ParseError() {
  [i32] code{0i32}
}

namespace ParseError {
  [return<string>]
  why([ParseError] err) {
    return(if(equal(err.code, 7i32), then() { "bad"utf8 }, else() { "other"utf8 }))
  }
}

[return<Result<ParseError>>]
ok_status() {
  return(Result.ok())
}

[return<Result<ParseError>>]
fail_bad() {
  return(7i32)
}

[return<int>]
score_results([args<Result<ParseError>>] values) {
  [bool] tailHasError{Result.error(values[minus(count(values), 1i32)])}
  [i32] tailWhyCount{count(Result.why(values[minus(count(values), 1i32)]))}
  return(if(tailHasError, then() { plus(10i32, tailWhyCount) }, else() { 0i32 }))
}

[return<int>]
forward([args<Result<ParseError>>] values) {
  return(score_results([spread] values))
}

[return<int>]
forward_mixed([args<Result<ParseError>>] values) {
  return(score_results(ok_status(), [spread] values))
}

[return<int>]
main() {
  return(plus(score_results(ok_status(), fail_bad()),
              plus(forward(ok_status(), fail_bad()),
                   forward_mixed(ok_status(), fail_bad()))))
}
  )";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 39);
}

TEST_CASE("ir lowerer materializes variadic borrowed status-only Result packs with indexed dereference error and why access") {
  const std::string source = R"(
[struct]
ParseError() {
  [i32] code{0i32}
}

namespace ParseError {
  [return<string>]
  why([ParseError] err) {
    return(if(equal(err.code, 7i32), then() { "bad"utf8 }, else() { "other"utf8 }))
  }
}

[return<Result<ParseError>>]
ok_status() {
  return(Result.ok())
}

[return<Result<ParseError>>]
fail_bad() {
  return(7i32)
}

[return<int>]
score_results([args<Reference<Result<ParseError>>>] values) {
  [bool] tailHasError{Result.error(dereference(values[minus(count(values), 1i32)]))}
  [i32] tailWhyCount{count(Result.why(dereference(values[minus(count(values), 1i32)])))}
  return(if(tailHasError, then() { plus(10i32, tailWhyCount) }, else() { 0i32 }))
}

[return<int>]
forward([args<Reference<Result<ParseError>>>] values) {
  return(score_results([spread] values))
}

[return<int>]
forward_mixed([args<Reference<Result<ParseError>>>] values) {
  [Result<ParseError>] extra{ok_status()}
  [Reference<Result<ParseError>>] extra_ref{location(extra)}
  return(score_results(extra_ref, [spread] values))
}

[return<int>]
main() {
  [Result<ParseError>] a0{ok_status()}
  [Result<ParseError>] a1{fail_bad()}
  [Reference<Result<ParseError>>] r0{location(a0)}
  [Reference<Result<ParseError>>] r1{location(a1)}

  [Result<ParseError>] b0{ok_status()}
  [Result<ParseError>] b1{fail_bad()}
  [Reference<Result<ParseError>>] s0{location(b0)}
  [Reference<Result<ParseError>>] s1{location(b1)}

  [Result<ParseError>] c0{ok_status()}
  [Result<ParseError>] c1{fail_bad()}
  [Reference<Result<ParseError>>] t0{location(c0)}
  [Reference<Result<ParseError>>] t1{location(c1)}

  return(plus(score_results(r0, r1),
              plus(forward(s0, s1),
                   forward_mixed(t0, t1))))
}
)";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 39);
}

TEST_CASE("ir lowerer materializes variadic pointer status-only Result packs with indexed dereference error and why access") {
  const std::string source = R"(
[struct]
ParseError() {
  [i32] code{0i32}
}

namespace ParseError {
  [return<string>]
  why([ParseError] err) {
    return(if(equal(err.code, 7i32), then() { "bad"utf8 }, else() { "other"utf8 }))
  }
}

[return<Result<ParseError>>]
ok_status() {
  return(Result.ok())
}

[return<Result<ParseError>>]
fail_bad() {
  return(7i32)
}

[return<int>]
score_results([args<Pointer<Result<ParseError>>>] values) {
  [bool] tailHasError{Result.error(dereference(values[minus(count(values), 1i32)]))}
  [i32] tailWhyCount{count(Result.why(dereference(values[minus(count(values), 1i32)])))}
  return(if(tailHasError, then() { plus(10i32, tailWhyCount) }, else() { 0i32 }))
}

[return<int>]
forward([args<Pointer<Result<ParseError>>>] values) {
  return(score_results([spread] values))
}

[return<int>]
forward_mixed([args<Pointer<Result<ParseError>>>] values) {
  [Result<ParseError>] extra{ok_status()}
  [Pointer<Result<ParseError>>] extra_ptr{location(extra)}
  return(score_results(extra_ptr, [spread] values))
}

[return<int>]
main() {
  [Result<ParseError>] a0{ok_status()}
  [Result<ParseError>] a1{fail_bad()}
  [Pointer<Result<ParseError>>] r0{location(a0)}
  [Pointer<Result<ParseError>>] r1{location(a1)}

  [Result<ParseError>] b0{ok_status()}
  [Result<ParseError>] b1{fail_bad()}
  [Pointer<Result<ParseError>>] s0{location(b0)}
  [Pointer<Result<ParseError>>] s1{location(b1)}

  [Result<ParseError>] c0{ok_status()}
  [Result<ParseError>] c1{fail_bad()}
  [Pointer<Result<ParseError>>] t0{location(c0)}
  [Pointer<Result<ParseError>>] t1{location(c1)}

  return(plus(score_results(r0, r1),
              plus(forward(s0, s1),
                   forward_mixed(t0, t1))))
}
)";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 39);
}

TEST_CASE(
    "ir lowerer balances operand stack on try error in packed Result inline sub-expressions") {
  const std::string source = R"(import /std/math/*

swallow_i32([i32] err) {}

[return<i32>]
left_val([i32] x) {
  return(plus(x, 10i32))
}

[return<Result<i32, i32>>]
maybe_ok([bool] fail) {
  if(fail) {
    return(multiply(7i64, 4294967296i64))
  }
  return(Result.ok(5i32))
}

[return<Result<i32, i32>> on_error<i32, /swallow_i32>]
eval_inline_add([bool] fail) {
  if(false) {
    return(Result.ok(0i32))
  }
  return(Result.ok(plus(left_val(3i32), try(maybe_ok(fail)))))
}

[return<Result<i32, i32>> on_error<i32, /swallow_i32>]
eval_inline_multiarg([bool] fail) {
  return(Result.ok(clamp(try(maybe_ok(fail)), 1i32, 100i32)))
}

[return<Result<i32, i32>> on_error<i32, /swallow_i32>]
eval_inline_trailing_try([bool] fail) {
  return(Result.ok(clamp(4i32, 1i32, try(maybe_ok(fail)))))
}

[return<int> on_error<i32, /swallow_i32>]
eval_ok_sum() {
  [i32] a{try(eval_inline_add(false))}
  [i32] b{try(eval_inline_multiarg(false))}
  [i32] c{try(eval_inline_trailing_try(false))}
  return(plus(a, plus(b, c)))
}

[return<int>]
main() {
  [i32] outer_ok{plus(1000i32, eval_ok_sum())}
  [Result<i32, i32>] err1{eval_inline_add(true)}
  [Result<i32, i32>] err2{eval_inline_trailing_try(true)}
  [i32] e1{if(Result.error(err1), then() { 20i32 }, else() { 0i32 })}
  [i32] e2{if(Result.error(err2), then() { 30i32 }, else() { 0i32 })}
  return(plus(outer_ok, plus(e1, e2)))
}
)";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());
  REQUIRE(primec::validateIrModule(module, primec::IrValidationTarget::Vm, error));
  REQUIRE(primec::validateIrModule(module, primec::IrValidationTarget::Native, error));

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 1077u);
}

TEST_CASE(
    "ir lowerer balances operand stack on try error in stdlib Result sum inline sub-expressions") {
  const std::string source = R"(import /std/math/*
import /std/result/*

[struct]
ErrCode() {
  [i32] code{0i32}
}

namespace ErrCode {
  [return<string>]
  why([ErrCode] err) {
    return(if(equal(err.code, 9i32), then() { "bad"utf8 }, else() { "other"utf8 }))
  }
}

swallow_err([ErrCode] err) {}

[return<i32>]
left_val([i32] x) {
  return(plus(x, 20i32))
}

[return<Result<i32, ErrCode>>]
maybe_sum([bool] fail) {
  if(fail) {
    return(/std/result/error<i32, ErrCode>(ErrCode{9i32}))
  }
  return(/std/result/ok<i32, ErrCode>(6i32))
}

[return<Result<i32, ErrCode>> on_error<ErrCode, /swallow_err>]
inline_sum_add([bool] fail) {
  if(false) {
    return(/std/result/ok<i32, ErrCode>(0i32))
  }
  return(/std/result/ok<i32, ErrCode>(plus(left_val(5i32), try(maybe_sum(fail)))))
}

[return<int> on_error<ErrCode, /swallow_err>]
inline_sum_int([bool] fail) {
  if(false) {
    return(0i32)
  }
  return(clamp(4i32, 1i32, try(maybe_sum(fail))))
}

[return<int> on_error<ErrCode, /swallow_err>]
eval_ok() {
  [i32] a{try(inline_sum_add(false))}
  [i32] b{inline_sum_int(false)}
  return(plus(a, b))
}

[return<int>]
main() {
  [i32] okTotal{plus(1000i32, eval_ok())}
  [Result<i32, ErrCode>] rErr{inline_sum_add(true)}
  [i32] e1{if(Result.error(rErr), then() { 50i32 }, else() { 0i32 })}
  [i32] e2{inline_sum_int(true)}
  return(plus(okTotal, plus(e1, e2)))
}
)";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());
  REQUIRE(primec::validateIrModule(module, primec::IrValidationTarget::Vm, error));
  REQUIRE(primec::validateIrModule(module, primec::IrValidationTarget::Native, error));

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 1094u);
}

TEST_CASE("ir lowerer destroys for-init owning locals immediately on loop exit") {
  const std::string source = R"(
[struct]
Noisy() {
  [i32 mut] id{0i32}

  [public effects(io_out)]
  Destroy() {
    print_line(this.id)
  }
}

[effects(io_out) return<int>]
run_loop([i32] limit) {
  [Noisy] outer{Noisy{9i32}}
  [i32 mut] step{0i32}
  for([Noisy] initGuard{Noisy{1i32}}, less_than(step, limit), increment(step)) {
    [Noisy] iterGuard{Noisy{plus(10i32, step)}}
    print_line(plus(20i32, step))
  }
  print_line(2i32)
  return(0i32)
}

[effects(io_out) return<int>]
main() {
  run_loop(2i32)
  print_line(99i32)
  run_loop(0i32)
  return(0i32)
}
)";
  std::string error;
  primec::IrModule module;
  CAPTURE(error);
  REQUIRE(parseValidateAndLower(source, module, error));
  CHECK(error.empty());
  REQUIRE(primec::validateIrModule(module, primec::IrValidationTarget::Vm, error));
  REQUIRE(primec::validateIrModule(module, primec::IrValidationTarget::Native, error));

  std::string captured;
  primec::Vm vm;
  vm.setOutputSink(primec::VmOutputSink{
      .write =
          [](int fd, std::string_view chunk, void *userData) {
            if (fd == 1 && userData != nullptr) {
              static_cast<std::string *>(userData)->append(chunk);
            }
          },
      .userData = &captured,
  });
  uint64_t result = 1;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 0u);
  CHECK(captured == "20\n10\n21\n11\n1\n2\n9\n99\n1\n2\n9\n");
}
