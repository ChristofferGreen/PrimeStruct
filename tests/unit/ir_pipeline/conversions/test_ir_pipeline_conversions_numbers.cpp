#include "tests/support/HirForLowering.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "third_party/doctest.h"

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrLowerer.h"
#include "primec/ir/IrSerializer.h"
#include "primec/runtime/Vm.h"
#include "../test_ir_pipeline_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.conversions");

TEST_CASE("ir lowerer supports string vector literals") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc), return<int>]
main() {
  return(/std/collections/vector/count(vector<string>("a"raw_utf8)))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 1);
}

TEST_CASE("ir lowerer separates call arguments at a digit comma and reads underscore digits") {
  const std::string source = R"(
[return<int>]
add([i32] a, [i32] b) {
  return(plus(a, b))
}

[return<int>]
main() {
  return(plus(add(1i32,2i32), 1_000i32))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 1003);
}

TEST_CASE("ir lowerer supports float bindings") {
  const std::string source = R"(
[return<int>]
main() {
  [float] value{1.5f32}
  [float] other{2.0f32}
  return(convert<int>(plus(value, other)))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  bool sawAdd = false;
  bool sawConvert = false;
  for (const auto &inst : module.functions[0].instructions) {
    if (inst.op == primec::IrOpcode::AddF32) {
      sawAdd = true;
    } else if (inst.op == primec::IrOpcode::ConvertF32ToI32) {
      sawConvert = true;
    }
  }
  CHECK(sawAdd);
  CHECK(sawConvert);

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 3);
}

TEST_CASE("ir lowerer rejects string literal statements") {
  const std::string source = R"(
[return<int>]
main() {
  "hello"utf8
  return(1i32)
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  CHECK_FALSE(lowerer.lower(program,
                            primec::testing::hirForLowering(program, semanticProgram),
                            "/main",
                            {},
                            {},
                            module,
                            error));
  CHECK(error.find("native backend does not support string literal statements") != std::string::npos);
}

TEST_CASE("ir lowerer lowers lambda closures") {
  // A lambda is a closure struct with a `call` method by the time it reaches the lowerer
  // (docs/spec/value-lifecycle.md, Lambdas).
  const std::string source = R"(
[return<i32>]
apply<F>([F] f, [i32] value) {
  return(f(value))
}

[return<int>]
main() {
  [i32] base{2i32}
  return(apply([base]([i32] value) { return(plus(value, base)) }, 1i32))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  CHECK(lowerer.lower(program,
                      primec::testing::hirForLowering(program, semanticProgram),
                      "/main",
                      {},
                      {},
                      module,
                      error));
  CHECK(error.empty());
}

TEST_CASE("ir lowerer supports Result.map builtin lambdas") {
  const std::string source = R"(
import /std/file/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_err) on_error<FileError, /log_file_error>]
main() {
  [Result<i32, FileError>] ok{Result.ok(2i32)}
  [Result<i32, FileError>] mapped{
    Result.map(ok, []([i32] value) { return(multiply(value, 4i32)) })
  }
  return(try(mapped))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 8);
}

TEST_CASE("ir lowerer supports bool payloads for Result.map family") {
  const std::string source = R"(
import /std/file/*

swallow_file_error([FileError] err) {}

[return<int> effects(io_err) on_error<FileError, /swallow_file_error>]
main() {
  [Result<bool, FileError>] mapped{
    Result.map(Result.ok(2i32), []([i32] value) { return(greater_than(value, 1i32)) })
  }
  [Result<bool, FileError>] chained{
    Result.and_then(Result.ok(2i32), []([i32] value) { return(Result.ok(equal(value, 2i32))) })
  }
  [Result<bool, FileError>] summed{
    Result.map2(Result.ok(2i32), Result.ok(3i32), []([i32] left, [i32] right) {
      return(less_than(left, right))
    })
  }
  [i32 mut] score{0i32}
  if(try(mapped), then() { assign(score, plus(score, 1i32)) }, else() { })
  if(try(chained), then() { assign(score, plus(score, 2i32)) }, else() { })
  if(try(summed), then() { assign(score, plus(score, 4i32)) }, else() { })
  return(score)
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 7);
}

TEST_CASE("ir lowerer rejects Result.map wide payloads") {
  const std::string source = R"(
[return<int>]
main() {
  [Result<i32, FileError>] ok{Result.ok(2i32)}
  [Result<i64, FileError>] mapped{
    Result.map(ok, []([i32] value) { return(3i64) })
  }
  if(Result.error(mapped), then(){ return(1i32) }, else(){ return(0i32) })
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  CHECK_FALSE(lowerer.lower(program,
                            primec::testing::hirForLowering(program, semanticProgram),
                            "/main",
                            {},
                            {},
                            module,
                            error));
  CHECK(error.find("IR backends only support Result.map with supported payload values") != std::string::npos);
}

TEST_CASE("ir lowerer supports Result.map f32 payloads") {
  const std::string source = R"(
import /std/file/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_err) on_error<FileError, /log_file_error>]
main() {
  [Result<f32, FileError>] ok{Result.ok(1.5f32)}
  [Result<f32, FileError>] mapped{
    Result.map(ok, []([f32] value) { return(plus(value, 0.5f32)) })
  }
  return(convert<int>(multiply(try(mapped), 10.0f32)))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 20);
}

TEST_CASE("ir lowerer supports Result.map with direct Result.ok source") {
  const std::string source = R"(
import /std/file/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_err) on_error<FileError, /log_file_error>]
main() {
  [Result<i32, FileError>] mapped{
    Result.map(Result.ok(2i32), []([i32] value) { return(multiply(value, 4i32)) })
  }
  return(try(mapped))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 8);
}

TEST_CASE("ir lowerer supports direct packed ContainerError and ImageError Result payloads") {
  const std::string source = R"(
import /std/file/*
import /std/collections/*
import /std/image/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [ContainerError] container{try(Result.ok(ContainerError{4i32}))}
  [ImageError] image{try(Result.ok(ImageError{3i32}))}
  return(plus(container.code, image.code))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 7);
}

TEST_CASE("ir lowerer supports packed error struct Result combinator payloads") {
  const std::string source = R"(
import /std/file/*
import /std/collections/*
import /std/image/*
import /std/gfx/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [Result<ContainerError, FileError>] mappedStatus{
    Result.map(Result.ok(2i32), []([i32] value) { return(ContainerError{value}) })
  }
  [ContainerError] mapped{try(mappedStatus)}
  [Result<ImageError, FileError>] chainedStatus{
    Result.and_then(Result.ok(3i32), []([i32] value) { return(Result.ok(ImageError{value})) })
  }
  [ImageError] chained{try(chainedStatus)}
  [Result<GfxError, FileError>] summedStatus{
    Result.map2(Result.ok(4i32), Result.ok(5i32), []([i32] left, [i32] right) {
      return(GfxError{plus(left, right)})
    })
  }
  [GfxError] summed{try(summedStatus)}
  [i32] mappedCode{mapped.code}
  [i32] chainedCode{chained.code}
  [i32] summedCode{summed.code}
  [i32] tail{plus(chainedCode, summedCode)}
  return(plus(mappedCode, tail))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 14);
}

TEST_CASE("ir lowerer supports direct single-slot struct Result.ok payloads") {
  const std::string source = R"(
import /std/file/*

[struct]
Label() {
  [i32] code{0i32}
}

[return<Result<Label, FileError>>]
make_label() {
  return(Result.ok(Label{[code] 7i32}))
}

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [Label] value{try(make_label())}
  print_line(value.code)
  return(value.code)
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 7);
}

TEST_CASE("ir lowerer supports single-slot struct Result combinator payloads") {
  const std::string source = R"(
import /std/file/*

[struct]
Label() {
  [i32] code{0i32}
}

[return<Result<Label, FileError>>]
make_label([i32] code) {
  return(Result.ok(Label{[code] code}))
}

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [Label] mapped{try(Result.map(make_label(2i32), []([Label] value) {
    return(Label{[code] plus(value.code, 5i32)})
  }))}
  print_line(mapped.code)
  [Label] chained{try(Result.and_then(make_label(2i32), []([Label] value) {
    return(Result.ok(Label{[code] plus(value.code, 3i32)}))
  }))}
  print_line(chained.code)
  [Label] summed{try(Result.map2(make_label(2i32), make_label(5i32), []([Label] left, [Label] right) {
    return(Label{[code] plus(left.code, right.code)})
  }))}
  print_line(summed.code)
  return(plus(7i32, plus(5i32, summed.code)))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 19);
}

TEST_CASE("ir lowerer supports direct File Result payloads") {
  const std::string source = R"(
import /std/file/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(file_read, io_err) on_error<FileError, /log_file_error>]
main() {
  [File<Read>] file{File<Read>("input.txt"utf8)?}
  [Result<File<Read>, FileError>] wrapped{Result.ok(file)}
  [File<Read>] reopened{try(wrapped)}
  return(0i32)
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());
}

TEST_CASE("ir lowerer supports packed File Result combinator payloads") {
  const std::string source = R"(
import /std/file/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(file_read, file_write, io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [File<Read>] openedA{File<Read>("input.txt"utf8)?}
  [File<Read>] mapped{try(Result.map(Result.ok(openedA), []([File<Read>] file) { return(file) }))}
  [i32 mut] first{0i32}
  mapped.read_byte(first)?
  mapped.close()?

  [File<Read>] openedB{File<Read>("input.txt"utf8)?}
  [File<Read>] chained{try(Result.and_then(Result.ok(openedB), []([File<Read>] file) { return(Result.ok(file)) }))}
  [i32 mut] second{0i32}
  chained.read_byte(second)?
  chained.close()?

  [File<Read>] openedC{File<Read>("input.txt"utf8)?}
  [File<Read>] openedD{File<Read>("input.txt"utf8)?}
  [File<Read>] combined{
    try(Result.map2(Result.ok(openedC), Result.ok(openedD), []([File<Read>] left, [File<Read>] right) {
      return(left)
    }))
  }
  [i32 mut] third{0i32}
  combined.read_byte(third)?
  combined.close()?
  return(plus(first, plus(second, third)))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());
}

TEST_CASE("ir lowerer supports direct multi-slot struct Result.ok payloads") {
  const std::string source = R"(
import /std/file/*

[struct]
Pair() {
  [i32] left{0i32}
  [i32] right{0i32}
}

[return<Result<Pair, FileError>>]
make_pair() {
  return(Result.ok(Pair{[left] 1i32, [right] 2i32}))
}

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [Pair] value{try(make_pair())}
  print_line(value.left)
  print_line(value.right)
  return(plus(value.left, value.right))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 3);
}

TEST_CASE("ir lowerer supports multi-slot struct Result combinator payloads") {
  const std::string source = R"(
import /std/file/*

[struct]
Pair() {
  [i32] left{0i32}
  [i32] right{0i32}
}

[return<Result<Pair, FileError>>]
make_pair([i32] left, [i32] right) {
  return(Result.ok(Pair{[left] left, [right] right}))
}

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [Pair] mapped{try(Result.map(make_pair(2i32, 3i32), []([Pair] value) {
    return(Pair{[left] plus(value.left, 5i32), [right] plus(value.right, 7i32)})
  }))}
  [Pair] chained{try(Result.and_then(make_pair(2i32, 3i32), []([Pair] value) {
    return(Result.ok(Pair{[left] plus(value.left, value.right), [right] 9i32}))
  }))}
  [Pair] summed{try(Result.map2(make_pair(1i32, 4i32), make_pair(2i32, 5i32), []([Pair] left, [Pair] right) {
    return(Pair{[left] plus(left.left, right.left), [right] plus(left.right, right.right)})
  }))}
  print_line(mapped.left)
  print_line(mapped.right)
  print_line(chained.left)
  print_line(chained.right)
  print_line(summed.left)
  print_line(summed.right)
  return(plus(mapped.left, plus(mapped.right, plus(chained.left, plus(chained.right, plus(summed.left, summed.right))))))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 43);
}

TEST_CASE("ir lowerer supports direct array and vector Result payloads") {
  const std::string source = R"(
import /std/file/*

[return<Result<array<i32>, FileError>>]
make_numbers() {
  [array<i32>] values{array<i32>(1i32, 2i32, 3i32)}
  return(Result.ok(values))
}

[return<Result<vector<i32>, FileError>> effects(heap_alloc)]
make_vector() {
  return(Result.ok(vector<i32>(4i32, 5i32)))
}

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err, heap_alloc) on_error<FileError, /log_file_error>]
main() {
  [array<i32>] direct{try(make_numbers())}
  [vector<i32>] vector_values{try(make_vector())}
  print_line(count(direct))
  print_line(direct[0i32])
  print_line(direct[2i32])
  return(plus(direct[0i32], direct[2i32]))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 4);
}

TEST_CASE("retired direct map Result payload literal rejects before lowering") {
  const std::string source = R"(
import /std/file/*
import /std/collections/*

[return<Result<map<i32, i32>, FileError>>]
make_values() {
  [map<i32, i32>] values{1i32=7i32, 3i32=9i32}
  return(Result.ok(values))
}

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_out, io_err) on_error<FileError, /log_file_error>]
main() {
  [map<i32, i32>] direct{try(make_values())}
  print_line(/std/collections/map/count<i32, i32>(direct))
  print_line(/std/collections/map/at_unsafe<i32, i32>(direct, 1i32))
  print_line(/std/collections/map/at_unsafe<i32, i32>(direct, 3i32))
  return(plus(/std/collections/map/at_unsafe<i32, i32>(direct, 1i32), /std/collections/map/at_unsafe<i32, i32>(direct, 3i32)))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  CHECK_FALSE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.find("assign target must be a mutable binding") != std::string::npos);
}

TEST_CASE("ir lowerer supports Buffer Result payloads on IR-backed VM paths") {
  const std::string source = R"(
import /std/gfx/*

[return<Result<Buffer<i32>, GfxError>> effects(gpu_dispatch)]
make_buffer() {
  [array<i32>] values{array<i32>(1i32, 2i32, 3i32)}
  return(Result.ok(/std/gfx/Buffer/upload(values)))
}

[effects(io_err)]
log_gfx_error([GfxError] err) {
  print_line_error(err.why())
}

[return<int> effects(gpu_dispatch, io_out, io_err) on_error<GfxError, /log_gfx_error>]
main() {
  [Result<Buffer<i32>, GfxError>] directStatus{make_buffer()}
  [Buffer<i32>] direct{try(directStatus)}
  [Result<Buffer<i32>, GfxError>] mappedStatus{
    Result.map(make_buffer(), []([Buffer<i32> move] value) { return(value) })
  }
  [Buffer<i32>] mappedValue{try(mappedStatus)}
  [Result<Buffer<i32>, GfxError>] chainedStatus{
    Result.and_then(make_buffer(), []([Buffer<i32>] value) { return(Result.ok(value)) })
  }
  [Buffer<i32>] chainedValue{try(chainedStatus)}
  [Result<Buffer<i32>, GfxError>] combinedStatus{
    Result.map2(make_buffer(), make_buffer(), []([Buffer<i32>] left, [Buffer<i32> move] right) { return(right) })
  }
  [Buffer<i32>] combinedValue{try(combinedStatus)}
  [array<i32>] directOut{direct.readback()}
  [array<i32>] mappedOut{mappedValue.readback()}
  [array<i32>] chainedOut{chainedValue.readback()}
  [array<i32>] combinedOut{combinedValue.readback()}
  return(plus(plus(direct.count(), mappedOut[0i32]), plus(chainedValue.count(), combinedOut[2i32])))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 10);
}

TEST_CASE("ir lowerer rejects f64 Result payloads that remain unsupported") {
  const std::string source = R"(
import /std/file/*

[return<int>]
main() {
  [Result<f64, FileError>] wrapped{Result.ok(0.5f64)}
  if(Result.error(wrapped)) {
    return(1i32)
  }
  return(0i32)
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  CHECK_FALSE(lowerer.lower(program,
                            primec::testing::hirForLowering(program, semanticProgram),
                            "/main",
                            {},
                            {},
                            module,
                            error));
  CHECK(error.find("IR backends only support Result.ok with supported payload values") != std::string::npos);
}

TEST_CASE("ir lowerer supports Result.and_then builtin lambdas") {
  const std::string source = R"(
import /std/file/*

[effects(io_err)]
log_file_error([FileError] err) {
  print_line_error(err.why())
}

[return<int> effects(io_err) on_error<FileError, /log_file_error>]
main() {
  [Result<i32, FileError>] ok{Result.ok(2i32)}
  [Result<i32, FileError>] chained{
    Result.and_then(ok, []([i32] value) { return(Result.ok(multiply(value, 4i32))) })
  }
  return(try(chained))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 8);
}

TEST_CASE("ir lowerer rejects Result.and_then wide payloads") {
  const std::string source = R"(
[return<int>]
main() {
  [Result<i32, FileError>] ok{Result.ok(2i32)}
  [Result<i64, FileError>] chained{
    Result.and_then(ok, []([i32] value) { return(Result.ok(3i64)) })
  }
  if(Result.error(chained), then(){ return(1i32) }, else(){ return(0i32) })
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  CHECK_FALSE(lowerer.lower(program,
                            primec::testing::hirForLowering(program, semanticProgram),
                            "/main",
                            {},
                            {},
                            module,
                            error));
  CHECK(error.find("IR backends only support Result.and_then with supported payload values") != std::string::npos);
}

TEST_CASE("ir lowerer supports Result.and_then status-only returns") {
  const std::string source = R"(
import /std/file/*

[effects(io_err)]
swallow_file_error([FileError] err) {}

[return<int>]
main() {
  [Result<i32, FileError>] ok{Result.ok(2i32)}
  [Result<FileError>] chained{
    Result.and_then(ok, []([i32] value) { return(FileError.status(FileError.eof())) })
  }
  if(not(Result.error(chained))) {
    return(1i32)
  }
  if(not(equal(count(Result.why(chained)), 3i32))) {
    return(2i32)
  }
  return(0i32)
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 0);
}

TEST_CASE("ir lowerer supports try on imported status-only Result sum") {
  const std::string source = R"(
import /std/result/*

[struct]
MyError() {
  [i32] code{0i32}
}

[return<void>]
swallow([MyError] err) {
}

[return<int> on_error<MyError, /swallow>]
ok_flow() {
  [Result<MyError>] status{ok<MyError>()}
  return(try(status))
}

[return<int> on_error<MyError, /swallow>]
error_flow() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 7i32}}}
  return(try(status))
}

[return<int>]
main() {
  return(plus(ok_flow(), error_flow()))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 7);
}

TEST_CASE("ir lowerer propagates imported status-only Result sum errors") {
  const std::string source = R"(
import /std/result/*

[struct]
MyError() {
  [i32] code{0i32}
}

[return<void>]
swallow([MyError] err) {
}

[return<Result<MyError>> on_error<MyError, /swallow>]
forward_error() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 9i32}}}
  try(status)
  return(ok<MyError>())
}

[return<int>]
main() {
  [Result<MyError>] status{forward_error()}
  return(pick(status) {
    ok {
      0i32
    }
    error(err) {
      err.code
    }
  })
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 9);
}

TEST_CASE("ir lowerer supports try on direct imported status-only Result sums") {
  const std::string source = R"(
import /std/result/*

[struct]
MyError() {
  [i32] code{0i32}
}

[return<void>]
swallow([MyError] err) {
}

[return<Result<MyError>>]
make_ok() {
  return(ok<MyError>())
}

[return<Result<MyError>>]
make_error() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 11i32}}}
  return(status)
}

[return<int> on_error<MyError, /swallow>]
ok_flow() {
  return(try(make_ok()))
}

[return<int> on_error<MyError, /swallow>]
error_flow() {
  return(try(make_error()))
}

[return<int>]
main() {
  return(plus(ok_flow(), error_flow()))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 11);
}

TEST_CASE("ir lowerer propagates direct imported status-only Result sum errors") {
  const std::string source = R"(
import /std/result/*

[struct]
MyError() {
  [i32] code{0i32}
}

[return<void>]
swallow([MyError] err) {
}

[return<Result<MyError>>]
make_error() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 13i32}}}
  return(status)
}

[return<Result<MyError>> on_error<MyError, /swallow>]
forward_error() {
  try(make_error())
  return(ok<MyError>())
}

[return<int>]
main() {
  [Result<MyError>] status{forward_error()}
  return(pick(status) {
    ok {
      0i32
    }
    error(err) {
      err.code
    }
  })
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 13);
}

TEST_CASE("ir lowerer supports try on borrowed imported status-only Result sums") {
  const std::string source = R"(
import /std/result/*

[struct]
MyError() {
  [i32] code{0i32}
}

[return<void>]
swallow([MyError] err) {
}

[return<int> on_error<MyError, /swallow>]
read_reference_ok() {
  [Result<MyError>] status{ok<MyError>()}
  [Reference<Result<MyError>>] ref{location(status)}
  return(try(dereference(ref)))
}

[return<int> on_error<MyError, /swallow>]
read_reference_error() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 17i32}}}
  [Reference<Result<MyError>>] ref{location(status)}
  return(try(dereference(ref)))
}

[return<int> on_error<MyError, /swallow>]
read_pointer_ok() {
  [Result<MyError>] status{ok<MyError>()}
  [Pointer<Result<MyError>>] ptr{location(status)}
  return(try(dereference(ptr)))
}

[return<int> on_error<MyError, /swallow>]
read_pointer_error() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 19i32}}}
  [Pointer<Result<MyError>>] ptr{location(status)}
  return(try(dereference(ptr)))
}

[return<int>]
main() {
  return(plus(plus(read_reference_ok(), read_reference_error()),
              plus(read_pointer_ok(), read_pointer_error())))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 36);
}

TEST_CASE("ir lowerer propagates borrowed imported status-only Result sum errors") {
  const std::string source = R"(
import /std/result/*

[struct]
MyError() {
  [i32] code{0i32}
}

[return<void>]
swallow([MyError] err) {
}

[return<Result<MyError>> on_error<MyError, /swallow>]
forward_reference_error() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 23i32}}}
  [Reference<Result<MyError>>] ref{location(status)}
  try(dereference(ref))
  return(ok<MyError>())
}

[return<Result<MyError>> on_error<MyError, /swallow>]
forward_pointer_error() {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] 29i32}}}
  [Pointer<Result<MyError>>] ptr{location(status)}
  try(dereference(ptr))
  return(ok<MyError>())
}

[return<int>]
main() {
  [Result<MyError>] left{forward_reference_error()}
  [Result<MyError>] right{forward_pointer_error()}
  [i32] leftCode{pick(left) {
    ok {
      0i32
    }
    error(err) {
      err.code
    }
  }}
  [i32] rightCode{pick(right) {
    ok {
      0i32
    }
    error(err) {
      err.code
    }
  }}
  return(plus(leftCode, rightCode))
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 52);
}

TEST_CASE("ir lowerer supports status-only imported Result helper calls") {
  const std::string source = R"(
import /std/result/*

[struct]
MyError() {
  [i32] code{0i32}
}

namespace MyError {
  [return<string>]
  why([MyError] err) {
    return(if(equal(err.code, 7i32), then() { "seven"utf8 }, else() { "nine"utf8 }))
  }
}

[return<Result<MyError>>]
make_ok() {
  return(ok<MyError>())
}

[return<Result<MyError>>]
make_error([i32] code) {
  [Result<MyError>] status{Result<MyError>{[error] MyError{[code] code}}}
  return(status)
}

[return<int>]
main() {
  [Result<MyError>] localOk{ok<MyError>()}
  [Result<MyError>] localError{Result<MyError>{[error] MyError{[code] 7i32}}}
  [Reference<Result<MyError>>] ref{location(localError)}
  [Pointer<Result<MyError>>] ptr{location(localError)}
  if(Result.error(localOk)) {
    return(1i32)
  }
  if(not(Result.error(localError))) {
    return(2i32)
  }
  if(not(equal(count(Result.why(localOk)), 0i32))) {
    return(3i32)
  }
  if(not(equal(count(Result.why(localError)), 5i32))) {
    return(4i32)
  }
  if(Result.error(make_ok())) {
    return(5i32)
  }
  if(not(Result.error(make_error(9i32)))) {
    return(6i32)
  }
  if(not(equal(count(Result.why(make_ok())), 0i32))) {
    return(7i32)
  }
  if(not(equal(count(Result.why(make_error(9i32))), 4i32))) {
    return(8i32)
  }
  if(not(Result.error(dereference(ref)))) {
    return(9i32)
  }
  if(not(equal(count(Result.why(dereference(ref))), 5i32))) {
    return(10i32)
  }
  if(not(Result.error(dereference(ptr)))) {
    return(11i32)
  }
  if(not(equal(count(Result.why(dereference(ptr))), 5i32))) {
    return(12i32)
  }
  return(0i32)
}
)";
  primec::Program program;
  primec::SemanticProgram semanticProgram;
  std::string error;
  REQUIRE(parseAndValidate(source, program, semanticProgram, error));
  CHECK(error.empty());

  primec::IrLowerer lowerer;
  primec::IrModule module;
  REQUIRE(lowerer.lower(program,
                        primec::testing::hirForLowering(program, semanticProgram),
                        "/main",
                        {},
                        {},
                        module,
                        error));
  CHECK(error.empty());

  primec::Vm vm;
  uint64_t result = 0;
  REQUIRE(vm.execute(module, result, error));
  CHECK(error.empty());
  CHECK(result == 0);
}

TEST_SUITE_END();
