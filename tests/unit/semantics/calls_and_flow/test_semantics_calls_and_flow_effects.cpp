#include "third_party/doctest.h"

#include "primec/frontend/SemanticProduct.h"
#include "../test_semantics_helpers.h"

#include <algorithm>

TEST_SUITE_BEGIN("primestruct.semantics.calls_flow.effects");

namespace {

bool validateProgramWithSemanticProduct(const std::string &source,
                                        primec::SemanticProgram &semanticProgram,
                                        std::string &error) {
  auto program = parseProgram(source);
  primec::Semantics semantics;
  const std::vector<std::string> defaults = {"io_out", "io_err"};
  return semantics.validate(program, "/main", error, defaults, defaults, {}, nullptr, false, &semanticProgram);
}

std::string semanticProductText(const primec::SemanticProgram &semanticProgram,
                                primec::SymbolId textId,
                                const std::string &fallback) {
  if (textId == primec::InvalidSymbolId) {
    return fallback;
  }
  return std::string(
      primec::semanticProgramResolveCallTargetString(semanticProgram, textId));
}

bool hasBindingFact(const primec::SemanticProgram &semanticProgram,
                    const std::string &scopePath,
                    const std::string &name,
                    const std::string &bindingTypeText) {
  return std::any_of(semanticProgram.bindingFacts.begin(),
                     semanticProgram.bindingFacts.end(),
                     [&](const primec::SemanticProgramBindingFact &fact) {
    return semanticProductText(semanticProgram, fact.scopePathId, fact.scopePath) ==
               scopePath &&
           semanticProductText(semanticProgram, fact.nameId, fact.name) == name &&
           semanticProductText(semanticProgram,
                               fact.bindingTypeTextId,
                               fact.bindingTypeText) == bindingTypeText;
                     });
}

bool startsWith(const std::string &text, const std::string &prefix) {
  return text.rfind(prefix, 0) == 0;
}

bool hasBindingFactWithTypePrefix(const primec::SemanticProgram &semanticProgram,
                                  const std::string &scopePath,
                                  const std::string &name,
                                  const std::string &bindingTypePrefix) {
  return std::any_of(semanticProgram.bindingFacts.begin(),
                     semanticProgram.bindingFacts.end(),
                     [&](const primec::SemanticProgramBindingFact &fact) {
    return semanticProductText(semanticProgram, fact.scopePathId, fact.scopePath) ==
               scopePath &&
           semanticProductText(semanticProgram, fact.nameId, fact.name) == name &&
           startsWith(semanticProductText(semanticProgram,
                                          fact.bindingTypeTextId,
                                          fact.bindingTypeText),
                      bindingTypePrefix);
  });
}

bool hasQueryFact(const primec::SemanticProgram &semanticProgram,
                  const std::string &scopePath,
                  const std::string &callName,
                  const std::string &queryTypeText,
                  const std::string &bindingTypeText) {
  return std::any_of(semanticProgram.queryFacts.begin(),
                     semanticProgram.queryFacts.end(),
                     [&](const primec::SemanticProgramQueryFact &fact) {
    return semanticProductText(semanticProgram, fact.scopePathId, fact.scopePath) ==
               scopePath &&
           semanticProductText(semanticProgram, fact.callNameId, fact.callName) ==
               callName &&
           semanticProductText(semanticProgram,
                               fact.queryTypeTextId,
                               fact.queryTypeText) == queryTypeText &&
           semanticProductText(semanticProgram,
                               fact.bindingTypeTextId,
                               fact.bindingTypeText) == bindingTypeText;
                     });
}

bool hasQueryFactWithTupleSpecialization(
    const primec::SemanticProgram &semanticProgram,
    const std::string &scopePath,
    const std::string &callNamePrefix) {
  return std::any_of(semanticProgram.queryFacts.begin(),
                     semanticProgram.queryFacts.end(),
                     [&](const primec::SemanticProgramQueryFact &fact) {
    const std::string callName =
        semanticProductText(semanticProgram, fact.callNameId, fact.callName);
    const std::string queryType =
        semanticProductText(semanticProgram,
                            fact.queryTypeTextId,
                            fact.queryTypeText);
    const std::string bindingType =
        semanticProductText(semanticProgram,
                            fact.bindingTypeTextId,
                            fact.bindingTypeText);
    return semanticProductText(semanticProgram, fact.scopePathId, fact.scopePath) ==
               scopePath &&
           startsWith(callName, callNamePrefix) &&
           startsWith(queryType, "/std/tuple/tuple__t") &&
           startsWith(bindingType, "/std/tuple/tuple__t");
  });
}

} // namespace

TEST_CASE("boolean literal validates") {
  const std::string source = R"(
[return<bool>]
main() {
  return(false)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("spawn publishes task facts and wait returns task result") {
  const std::string source = R"(
[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[effects(task), return<i32>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  [i32] leftResult{wait(left)}
  return(leftResult)
}
)";
  std::string error;
  primec::SemanticProgram semanticProgram;
  INFO(error);
  REQUIRE(validateProgramWithSemanticProduct(source, semanticProgram, error));
  CHECK(error.empty());

  CHECK(hasBindingFact(semanticProgram, "/main", "left", "Task<i32>"));
  CHECK(hasBindingFact(semanticProgram, "/main", "leftResult", "i32"));
  CHECK(hasQueryFact(semanticProgram, "/main", "wait", "i32", "i32"));
}

TEST_CASE("multi wait publishes stdlib tuple result facts") {
  const std::string source = R"(
namespace std {
  namespace tuple {
  [public struct]
  tuple<Ts...>() {
    [Ts...] values
  }
  }
}

[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[effects(task), return<i32>]
computeRight() {
  return(11i32)
}

[effects(task), return<i32>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  [Task<i32>] right{[spawn] computeRight()};
  [auto] both{wait(left, right)}
  return(0i32)
}
)";
  std::string error;
  primec::SemanticProgram semanticProgram;
  INFO(error);
  REQUIRE(validateProgramWithSemanticProduct(source, semanticProgram, error));
  CHECK(error.empty());

  CHECK(hasBindingFactWithTypePrefix(semanticProgram,
                                     "/main",
                                     "both",
                                     "/std/tuple/tuple__t"));
  CHECK(hasQueryFactWithTupleSpecialization(semanticProgram,
                                            "/main",
                                            "/std/tuple/tuple__t"));
}

TEST_CASE("spawn requires task effect") {
  const std::string source = R"(
[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[return<i32>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  [i32] leftResult{wait(left)}
  return(leftResult)
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("spawn requires task effect") != std::string::npos);
}

TEST_CASE("wait requires task effect") {
  const std::string source = R"(
[return<i32>]
main([Task<i32>] left) {
  return(wait(left))
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("wait requires task effect") != std::string::npos);
}

TEST_CASE("task handles must be waited before return") {
  const std::string source = R"(
[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[effects(task), return<i32>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  return(0i32)
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("task handle must be waited before return: left") !=
        std::string::npos);
}

TEST_CASE("task handles reject double wait") {
  const std::string source = R"(
[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[effects(task), return<i32>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  [i32] first{wait(left)}
  [i32] second{wait(left)}
  return(first)
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("task handle already waited: left") != std::string::npos);
}

TEST_CASE("a wait result used as a method receiver is one wait") {
  const std::string source = R"(
import /std/text/*

[struct]
Box() {
  [i32] n{0i32}

  [return<i32> effects(none)]
  twice() {
    return(this.n * 2i32)
  }
}

[effects(task), return<Box>]
makeBox() {
  return(Box{4i32})
}

[effects(task), return<i32>]
main() {
  [Task<Box>] box{[spawn] makeBox()};
  [i32] value{wait(box).twice()}
  return(value)
}
)";
  std::string error;
  INFO(error);
  CHECK(validateProgram(source, "/main", error));
}

TEST_CASE("a second wait of a method receiver handle is still rejected") {
  const std::string source = R"(
import /std/text/*

[struct]
Box() {
  [i32] n{0i32}

  [return<i32> effects(none)]
  twice() {
    return(this.n * 2i32)
  }
}

[effects(task), return<Box>]
makeBox() {
  return(Box{4i32})
}

[effects(task), return<i32>]
main() {
  [Task<Box>] box{[spawn] makeBox()};
  [i32] first{wait(box).twice()}
  [i32] second{wait(box).twice()}
  return(first + second)
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("task handle already waited: box") != std::string::npos);
}

TEST_CASE("multi wait consumes each task handle") {
  const std::string source = R"(
namespace std {
  namespace tuple {
  [public struct]
  tuple<Ts...>() {
    [Ts...] values
  }
  }
}

[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[effects(task), return<i32>]
computeRight() {
  return(11i32)
}

[effects(task), return<i32>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  [Task<i32>] right{[spawn] computeRight()};
  [auto] both{wait(left, right)}
  return(wait(left))
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("task handle already waited: left") != std::string::npos);
}

namespace {

std::string destructuredWaitSource(const std::string &rightType,
                                   const std::string &rightValue,
                                   const std::string &tail) {
  return R"(
import /std/tuple/*

[return<i32> effects(none)]
compute_left() {
  return(7i32)
}

[return<)" +
         rightType + R"(> effects(none)]
compute_right() {
  return()" +
         rightValue + R"()
}

[effects(task, io_out), return<int>]
main() {
  [Task<i32>] left{[spawn] compute_left()};
  [Task<)" +
         rightType + R"(>] right{[spawn] compute_right()};
)" + tail +
         R"(
}
)";
}

} // namespace

TEST_CASE("destructured multi wait binds each task result") {
  const std::string tail = R"(  [leftResult rightResult] wait(left, right)
  print_line(leftResult)
  print_line(rightResult)
  return(0i32))";
  std::string error;
  CHECK(validateProgram(destructuredWaitSource("i32", "11i32", tail), "/main", error));
  CHECK(error.empty());
  error.clear();
  CHECK(validateProgram(destructuredWaitSource("i64", "11i64", tail), "/main", error));
  CHECK(error.empty());
}

TEST_CASE("destructured multi wait rejects an arity mismatch") {
  const std::string tail = R"(  [leftResult rightResult extra] wait(left, right)
  return(0i32))";
  std::string error;
  CHECK_FALSE(validateProgram(destructuredWaitSource("i32", "11i32", tail), "/main", error));
  CHECK(error.find("tuple destructuring arity mismatch: pattern has 3 names but tuple has 2 elements") !=
        std::string::npos);
}

TEST_CASE("destructured multi wait consumes each task handle") {
  const std::string tail = R"(  [leftResult rightResult] wait(left, right)
  print_line(rightResult)
  return(wait(left)))";
  std::string error;
  CHECK_FALSE(validateProgram(destructuredWaitSource("i32", "11i32", tail), "/main", error));
  CHECK(error.find("task handle already waited: left") != std::string::npos);
}

namespace {

std::string mixedDestructuredWaitSource(const std::string &tupleImport, const std::string &field) {
  return tupleImport + R"(
[struct]
Reply() {
  [i32] code{0i32}
}

[return<i64> effects(none)]
compute_left() {
  return(7i64)
}

[return<Reply> effects(none)]
compute_right() {
  return(Reply{11i32})
}

[effects(task, io_out), return<int>]
main() {
  [Task<i64>] left{[spawn] compute_left()};
  [Task<Reply>] right{[spawn] compute_right()};
  [leftResult rightResult] wait(left, right)
  print_line(leftResult)
  return(rightResult.)" +
         field + R"()
}
)";
}

} // namespace

TEST_CASE("destructured multi wait gives each binding its own result type") {
  std::string error;
  CHECK(validateProgram(
      mixedDestructuredWaitSource("import /std/tuple/*\n", "code"), "/main", error));
  CHECK(error.empty());
  error.clear();
  CHECK_FALSE(validateProgram(
      mixedDestructuredWaitSource("import /std/tuple/*\n", "missing"), "/main", error));
  CHECK(error.find("unknown field: missing") != std::string::npos);
}

TEST_CASE("multi wait without the tuple import is one located diagnostic") {
  const std::string source = mixedDestructuredWaitSource("", "code");
  const size_t waitOffset = source.find("wait(left, right)");
  REQUIRE(waitOffset != std::string::npos);
  const int waitLine =
      1 + static_cast<int>(std::count(source.begin(), source.begin() + waitOffset, '\n'));
  primec::SemanticDiagnosticInfo diagnosticInfo;
  std::string error;
  CHECK_FALSE(validateProgramReportingDiagnostic(source, "/main", error, diagnosticInfo));
  CHECK(error.find("wait of several tasks returns a tuple: import /std/tuple/*") !=
        std::string::npos);
  CHECK(diagnosticInfo.hasPrimarySpan);
  CHECK(diagnosticInfo.primarySpan.line == waitLine);
}

namespace {

// Two tasks waited together by `waitStatement`; `rightType` is the second task's result type.
std::string voidMultiWaitSource(const std::string &rightType, const std::string &waitStatement) {
  return R"(
[effects(task), return<void>]
work() {
}

[effects(task), return<)" +
         rightType + R"(>]
other() {
)" + (rightType == "void" ? "" : "  return(7i32)\n") +
         R"(}

[effects(task), return<i32>]
main() {
  [Task<void>] left{[spawn] work()};
  [Task<)" +
         rightType + R"(>] right{[spawn] other()};
  [i32] plain{1i32}
  )" + waitStatement +
         R"(
  return(0i32)
}
)";
}

} // namespace

TEST_CASE("multi wait of tasks without results needs no tuple") {
  std::string error;
  CHECK(validateProgram(voidMultiWaitSource("void", "wait(left, right)"), "/main", error));
  CHECK(error.empty());
}

TEST_CASE("multi wait of tasks without results consumes each handle") {
  std::string error;
  CHECK_FALSE(validateProgram(
      voidMultiWaitSource("void", "wait(left, right)\n  wait(right)"), "/main", error));
  CHECK(error.find("task handle already waited: right") != std::string::npos);
  error.clear();
  CHECK_FALSE(validateProgram(voidMultiWaitSource("void", "wait(left, plain)"), "/main", error));
  CHECK(error.find("wait requires a task handle binding") != std::string::npos);
}

TEST_CASE("multi wait that mixes void and value tasks is one located diagnostic") {
  const std::string source = voidMultiWaitSource("i32", "wait(left, right)");
  const size_t waitOffset = source.find("wait(left, right)");
  REQUIRE(waitOffset != std::string::npos);
  const int waitLine =
      1 + static_cast<int>(std::count(source.begin(), source.begin() + waitOffset, '\n'));
  primec::SemanticDiagnosticInfo diagnosticInfo;
  std::string error;
  CHECK_FALSE(validateProgramReportingDiagnostic(source, "/main", error, diagnosticInfo));
  CHECK(error.find("wait of several tasks cannot mix Task<void> with tasks that have a result") !=
        std::string::npos);
  CHECK(diagnosticInfo.hasPrimarySpan);
  CHECK(diagnosticInfo.primarySpan.line == waitLine);
}

TEST_CASE("return of a waited String task result matches a String return") {
  const auto source = [](const std::string &resultType, const std::string &resultBody) {
    return R"(
import /std/text/*

[effects(heap_alloc), return<)" +
           resultType + R"(>]
compute() {
)" + resultBody +
           R"(
}

[effects(task, heap_alloc), return<String>]
relay() {
  [Task<)" +
           resultType + R"(>] task{[spawn] compute()};
  return(wait(task))
}

[effects(task, heap_alloc), return<i32>]
main() {
  [String] text{relay()}
  return(text.count())
}
)";
  };
  std::string error;
  CHECK(validateProgram(
      source("String", "  [String mut] out{String{}}\n  return(out)"), "/main", error));
  CHECK(error.empty());
  error.clear();
  CHECK_FALSE(validateProgram(source("i32", "  return(7i32)"), "/main", error));
  CHECK(error.find("return type mismatch: expected /std/text/String") != std::string::npos);
}

TEST_CASE("task handles cannot escape through return") {
  const std::string source = R"(
[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[effects(task), return<Task<i32>>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  return(left)
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("task handles cannot escape their spawning function: left") !=
        std::string::npos);
}

TEST_CASE("task handles cannot escape through call arguments") {
  const std::string source = R"(
[effects(task), return<i32>]
computeLeft() {
  return(7i32)
}

[return<void>]
consume([Task<i32>] left) {
  return()
}

[effects(task), return<i32>]
main() {
  [Task<i32>] left{[spawn] computeLeft()};
  consume(left)
  return(wait(left))
}
)";
  std::string error;
  INFO(error);
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("task handles cannot escape their spawning function: left") !=
        std::string::npos);
}

TEST_CASE("if statement sugar validates") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  if(true) {
    assign(value, 2i32)
  } else {
    assign(value, 3i32)
  }
  return(value)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("return inside if block validates") {
  const std::string source = R"(
[return<int>]
main() {
  if(true) {
    return(2i32)
  } else {
    return(3i32)
  }
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("if blocks ignore colliding then definition") {
  const std::string source = R"(
[return<void>]
then() {
  return()
}

[return<int>]
main() {
  if(true) {
    return(1i32)
  } else {
    return(2i32)
  }
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("missing return on some control paths fails") {
  const std::string source = R"(
[return<int>]
main() {
  if(true, then(){ return(2i32) }, else(){ })
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("not all control paths return") != std::string::npos);
}

TEST_CASE("return after partial if validates") {
  const std::string source = R"(
[return<int>]
main() {
  if(true, then(){ return(2i32) }, else(){ })
  return(3i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("return rejected in execution body") {
  const std::string source = R"(
[return<int>]
execute_repeat([i32] x) {
  return(x)
}

[return<int>]
main() {
  execute_repeat(1i32) { return(1i32) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("return not allowed in execution body") != std::string::npos);
}

TEST_CASE("print requires io_out effect") {
  const std::string source = R"(
[effects(io_err)]
main() {
  print("hello"utf8)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("io_out") != std::string::npos);
}

TEST_CASE("dispatch requires gpu_dispatch effect") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop() {
  return()
}

[return<int>]
main() {
  /std/gpu/dispatch(/noop, 1i32, 1i32, 1i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("gpu_dispatch") != std::string::npos);
}

TEST_CASE("std gpu dispatch validates with effect") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop() {
  return()
}

[effects(gpu_dispatch) return<int>]
main() {
  /std/gpu/dispatch(/noop, 1i32, 1i32, 1i32)
  return(0i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("definition validation context isolates compute flag between definitions") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop() {
  return()
}

[effects(gpu_dispatch) return<int>]
/host() {
  /std/gpu/dispatch(/noop, 1i32, 1i32, 1i32)
  return(0i32)
}

[effects(gpu_dispatch) return<int>]
main() {
  return(/host())
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("definition validation context isolates effects between definitions") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop() {
  return()
}

[return<int> effects(none)]
/host() {
  /std/gpu/dispatch(/noop, 1i32, 1i32, 1i32)
  return(0i32)
}

[effects(gpu_dispatch) return<int>]
main() {
  return(/host())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("dispatch requires gpu_dispatch effect") != std::string::npos);
}

TEST_CASE("std gpu buffer requires gpu_dispatch effect") {
  const std::string source = R"(
[return<int>]
main() {
  [Buffer<i32>] data{ /std/gpu/buffer<i32>(4i32) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer requires gpu_dispatch effect") != std::string::npos);
}

TEST_CASE("std gpu upload requires array input") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [i32] value{1i32}
  [Buffer<i32>] data{ /std/gpu/upload(value) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("upload requires array input") != std::string::npos);
}

TEST_CASE("std gpu upload rejects user definition named array call target") {
  const std::string source = R"(
[return<i32> effects(none)]
array<T>([T] value) {
  return(0i32)
}

[effects(gpu_dispatch) return<int>]
main() {
  [Buffer<i32>] data{ /std/gpu/upload(array<i32>(1i32)) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("upload requires array input") != std::string::npos);
}

TEST_CASE("std gpu upload accepts builtin array literal input") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [Buffer<i32>] data{ /std/gpu/upload(array<i32>(1i32, 2i32)) }
  return(0i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("std gpu readback requires buffer input") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [array<i32>] values{array<i32>(1i32)}
  [array<i32>] out{ /std/gpu/readback(values) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("readback requires Buffer input") != std::string::npos);
}

TEST_CASE("std gpu buffer_load requires compute definition") {
  const std::string source = R"(
[effects(gpu_dispatch) return<i32>]
main() {
  [Buffer<i32>] data{ /std/gpu/buffer<i32>(4i32) }
  return(/std/gpu/buffer_load(data, 0i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer_load requires a compute definition") != std::string::npos);
}

TEST_CASE("canonical stdlib gfx Buffer load helper requires compute definition") {
  const std::string source = R"(
import /std/gfx/*

[effects(gpu_dispatch) return<i32>]
main() {
  [Buffer<i32>] data{/std/gfx/Buffer/allocate<i32>(1i32)}
  return(data.load(0i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer_load requires a compute definition") != std::string::npos);
}

TEST_CASE("std gpu global_id requires compute definition") {
  const std::string source = R"(
[return<i32>]
main() {
  return(/std/gpu/global_id_x())
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("gpu builtins require a compute definition") != std::string::npos);
}

TEST_CASE("legacy gpu_buffer name is rejected") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [Buffer<i32>] data{ gpu_buffer<i32>(4i32) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("unknown call target") != std::string::npos);
}

TEST_CASE("legacy /gpu/global_id_x path is rejected") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop() {
  [i32] x{ /gpu/global_id_x() }
  return()
}

[effects(gpu_dispatch) return<int>]
main() {
  /std/gpu/dispatch(/noop, 1i32, 1i32, 1i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("unknown call target") != std::string::npos);
}

TEST_CASE("std gpu dispatch requires kernel name") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop() {
  return()
}

[effects(gpu_dispatch) return<int>]
main() {
  /std/gpu/dispatch(1i32, 1i32, 1i32, 1i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("dispatch requires kernel name as first argument") != std::string::npos);
}

TEST_CASE("std gpu dispatch argument count mismatch") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop([Buffer<i32>] output) {
  return()
}

[effects(gpu_dispatch) return<int>]
main() {
  /std/gpu/dispatch(/noop, 1i32, 1i32, 1i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("dispatch argument count mismatch") != std::string::npos);
}

TEST_CASE("std gpu buffer size requires integer expression") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [Buffer<i32>] data{ /std/gpu/buffer<i32>(1.5f32) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer size requires integer expression") != std::string::npos);
}

TEST_CASE("std gpu buffer requires numeric element type") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [Buffer<string>] data{ /std/gpu/buffer<string>(1i32) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer requires numeric/bool element type") != std::string::npos);
}

TEST_CASE("std gpu upload rejects template arguments") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [array<i32>] values{array<i32>(1i32)}
  [Buffer<i32>] data{ /std/gpu/upload<i32>(values) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("upload does not accept template arguments") != std::string::npos);
}

TEST_CASE("std gpu readback rejects template arguments") {
  const std::string source = R"(
[effects(gpu_dispatch) return<int>]
main() {
  [Buffer<i32>] data{ /std/gpu/buffer<i32>(1i32) }
  [array<i32>] out{ /std/gpu/readback<i32>(data) }
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("readback does not accept template arguments") != std::string::npos);
}

TEST_CASE("std gpu buffer_load rejects template arguments") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop([Buffer<i32>] input) {
  [i32] value{ /std/gpu/buffer_load<i32>(input, 0i32) }
  return()
}

[return<int>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer_load does not accept template arguments") != std::string::npos);
}

TEST_CASE("std gpu buffer_store rejects template arguments") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop([Buffer<i32>] output) {
  /std/gpu/buffer_store<i32>(output, 0i32, 1i32)
  return()
}

[return<int>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer_store does not accept template arguments") != std::string::npos);
}

TEST_CASE("std gpu buffer_load requires integer index") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop([Buffer<i32>] input) {
  [i32] value{ /std/gpu/buffer_load(input, 1.5f32) }
  return()
}

[return<int>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer_load requires integer index") != std::string::npos);
}

TEST_CASE("std gpu buffer_store rejects mismatched value type") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop([Buffer<i32>] output) {
  /std/gpu/buffer_store(output, 0i32, 1.5f32)
  return()
}

[return<int>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer_store value type mismatch") != std::string::npos);
}

TEST_CASE("canonical stdlib gfx Buffer store helper requires compute definition") {
  const std::string source = R"(
import /std/gfx/*

[effects(gpu_dispatch) return<int>]
main() {
  [Buffer<i32>] data{/std/gfx/Buffer/allocate<i32>(1i32)}
  data.store(0i32, 1i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("buffer_store requires a compute definition") != std::string::npos);
}

TEST_CASE("std gpu compute builtins validate") {
  const std::string source = R"(
[compute workgroup_size(1, 1, 1)]
/noop([Buffer<i32>] output) {
  [i32] x{ /std/gpu/global_id_x() }
  /std/gpu/buffer_store(output, x, 1i32)
  return()
}

[return<int>]
main() {
  return(0i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("execution effects must be subset of definition effects") {
  const std::string source = R"(
[return<void>]
noop() {
}

[effects(io_out) return<void>]
main() {
  [effects(io_err)] noop()
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("execution effects must be a subset of enclosing effects") != std::string::npos);
}

TEST_CASE("top-level execution effects must be subset of target effects") {
  const std::string source = R"(
[return<int>]
main() {
  return(0i32)
}

[effects(io_out) return<void>]
task() {
  return()
}

[effects(io_err)]
task()
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("execution effects must be a subset of enclosing effects") != std::string::npos);
}

TEST_CASE("execution effects scope vector literals") {
  const std::string source = R"(
[effects(heap_alloc io_out) return<void>]
main() {
  [effects(io_out)] vector<i32>(1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("collection literal requires heap_alloc effect") != std::string::npos);
}

TEST_CASE("implicit default effects allow print") {
  const std::string source = R"(
main() {
  print_line("hello"utf8)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("print_error requires io_err effect") {
  const std::string source = R"(
[effects(io_out)]
main() {
  print_error("oops"utf8)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("io_err") != std::string::npos);
}

TEST_CASE("notify requires pathspace_notify effect") {
  const std::string source = R"(
main() {
  notify("/events/test"utf8, 1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("pathspace_notify") != std::string::npos);
}

TEST_CASE("notify rejects non-string path argument") {
  const std::string source = R"(
[effects(pathspace_notify)]
main() {
  notify(1i32, 2i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("requires string path argument") != std::string::npos);
}

TEST_CASE("notify rejects user-defined at on user-defined vector target") {
  const std::string source = R"(
[return<i32>]
vector<T>([T] value) {
  return(0i32)
}

[return<i32> effects(none)]
at([i32] value, [i32] index) {
  return(plus(value, index))
}

[effects(pathspace_notify) return<int>]
main() {
  notify(at(vector<string>("/events/test"utf8), 0i32), 1i32)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("requires string path argument") != std::string::npos);
}

TEST_CASE("notify accepts string array access") {
  const std::string source = R"(
[effects(pathspace_notify)]
main() {
  [array<string>] values{array<string>("a"utf8)}
  notify(values[0i32], 1i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("notify rejects string map access without path inference") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc, pathspace_notify)]
main() {
  [map<i32, string>] values{map<i32, string>(1i32, "/events/test"utf8)}
  notify(/std/collections/map/at<i32, string>(values, 1i32), 1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  INFO(error);
  CHECK(error.find("notify requires string path argument") != std::string::npos);
}

TEST_CASE("notify rejects template arguments") {
  const std::string source = R"(
[effects(pathspace_notify)]
main() {
  notify<i32>("/events/test"utf8, 1i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("notify does not accept template arguments") != std::string::npos);
}

TEST_CASE("notify rejects argument count mismatch") {
  const std::string source = R"(
[effects(pathspace_notify)]
main() {
  notify("/events/test"utf8)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("notify requires exactly 2 arguments") != std::string::npos);
}

TEST_CASE("notify rejects block arguments") {
  const std::string source = R"(
[effects(pathspace_notify)]
main() {
  notify("/events/test"utf8, 1i32) { 2i32 }
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("notify does not accept block arguments") != std::string::npos);
}

TEST_CASE("a spawned definition without a return transform is a void task") {
  const std::string source = R"(
[effects(io_out)]
hello([i32] n) {
  print_line(n)
}

[effects(task, io_out), return<i32>]
main() {
  [Task<void>] t{[spawn] hello(5i32)}
  wait(t)
  return(0i32)
}
)";
  std::string error;
  CHECK(validateProgram(source, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("a spawned definition without a return transform is not a value task") {
  const std::string source = R"(
[effects(io_out)]
hello([i32] n) {
  print_line(n)
}

[effects(task, io_out), return<i32>]
main() {
  [Task<i32>] t{[spawn] hello(5i32)}
  wait(t)
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_FALSE(error.empty());
}

TEST_CASE(
    "a user struct named Task is not a task handle and a bare Task stays an error without one") {
  const std::string withStruct = R"(
[struct]
Task() {
  [i32] id{7i32}
}

[effects(task), return<i32>]
main() {
  [Task] own{Task{}}
  [i32] result{wait(own)}
  return(result)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(withStruct, "/main", error));
  CHECK(error.find("wait requires a task handle binding") != std::string::npos);

  const std::string withoutStruct = R"(
[return<i32>]
main() {
  own{Task{}}
  return(0i32)
}
)";
  error.clear();
  CHECK_FALSE(validateProgram(withoutStruct, "/main", error));
  CHECK(error.find("Task requires exactly one template argument") != std::string::npos);
}

TEST_CASE("a bare File and Buffer need a user struct and are otherwise rejected") {
  const std::string fileWithoutStruct = R"(
[return<i32>]
main() {
  own{File{}}
  return(0i32)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(fileWithoutStruct, "/main", error));
  CHECK(error.find("File requires exactly one template argument") != std::string::npos);

  const std::string bufferWithoutStruct = R"(
[return<i32>]
main() {
  own{Buffer{}}
  return(0i32)
}
)";
  error.clear();
  CHECK_FALSE(validateProgram(bufferWithoutStruct, "/main", error));
  CHECK(error.find("unknown call target: Buffer") != std::string::npos);

  const std::string withStructs = R"(
[struct]
File() {
  [i32] id{7i32}
}

[struct]
Buffer() {
  [i32] id{8i32}
}

[return<i32>]
main() {
  [File] file{File{}}
  [Buffer] buffer{Buffer{}}
  return(plus(file.id, buffer.id))
}
)";
  error.clear();
  CHECK(validateProgram(withStructs, "/main", error));
  CHECK(error.empty());
}

TEST_CASE("task handles waited in both if and else branches succeed") {
  const std::string stmtWaitSource = R"(
[effects(task), return<i32>]
work([i32] value) {
  return(value)
}

[effects(task), return<i32>]
helper([bool] cond) {
  [Task<i32>] t{[spawn] work(5i32)}
  [i32 mut] out{0i32}
  if(cond, then() {
    assign(out, wait(t))
  }, else() {
    assign(out, wait(t))
  })
  return(out)
}

[effects(task), return<i32>]
main() {
  return(helper(true))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(stmtWaitSource, "/main", error), error);
  CHECK(error.empty());

  const std::string exprWaitSource = R"(
[effects(task), return<i32>]
work([i32] value) {
  return(value)
}

[effects(task), return<i32>]
helper([bool] cond) {
  [Task<i32>] t{[spawn] work(5i32)}
  [i32] out{if(cond, then() { wait(t) }, else() { wait(t) })}
  return(out)
}

[effects(task), return<i32>]
main() {
  return(helper(false))
}
)";
  error.clear();
  CHECK_MESSAGE(validateProgram(exprWaitSource, "/main", error), error);
  CHECK(error.empty());

  const std::string bothReturnVoidSource = R"(
[effects(task)]
work() {
}

[effects(task), return<void>]
helper([bool] cond) {
  [Task<void>] t{[spawn] work()}
  if(cond, then() {
    wait(t)
    return()
  }, else() {
    wait(t)
    return()
  })
}

[effects(task), return<i32>]
main() {
  helper(true)
  return(0i32)
}
)";
  error.clear();
  CHECK_MESSAGE(validateProgram(bothReturnVoidSource, "/main", error), error);
  CHECK(error.empty());
}

TEST_CASE("task handle waited in only one if/else branch is rejected") {
  const std::string onlyThenWaited = R"(
[effects(task), return<i32>]
work([i32] value) {
  return(value)
}

[effects(task), return<i32>]
helper([bool] cond) {
  [Task<i32>] t{[spawn] work(5i32)}
  [i32 mut] out{0i32}
  if(cond, then() {
    assign(out, wait(t))
  }, else() {
    assign(out, 1i32)
  })
  return(out)
}

[effects(task), return<i32>]
main() {
  return(helper(true))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(onlyThenWaited, "/main", error));
  CHECK_MESSAGE(error.find("task handle must be waited before return: t") != std::string::npos,
                error);

  const std::string onlyElseWaitedExpr = R"(
[effects(task), return<i32>]
work([i32] value) {
  return(value)
}

[effects(task), return<i32>]
helper([bool] cond) {
  [Task<i32>] t{[spawn] work(5i32)}
  [i32] out{if(cond, then() { 1i32 }, else() { wait(t) })}
  return(out)
}

[effects(task), return<i32>]
main() {
  return(helper(true))
}
)";
  error.clear();
  CHECK_FALSE(validateProgram(onlyElseWaitedExpr, "/main", error));
  CHECK_MESSAGE(error.find("task handle must be waited before return: t") != std::string::npos,
                error);

  const std::string waitAfterPartialIf = R"(
[effects(task), return<i32>]
work([i32] value) {
  return(value)
}

[effects(task), return<i32>]
helper([bool] cond) {
  [Task<i32>] t{[spawn] work(5i32)}
  [i32 mut] out{0i32}
  if(cond, then() {
    assign(out, wait(t))
  }, else() {
    assign(out, 1i32)
  })
  return(plus(out, wait(t)))
}

[effects(task), return<i32>]
main() {
  return(helper(true))
}
)";
  error.clear();
  CHECK_FALSE(validateProgram(waitAfterPartialIf, "/main", error));
  CHECK_MESSAGE(error.find("task handle already waited: t") != std::string::npos, error);
}

TEST_CASE("branch-local task handles must be waited before leaving branch scope") {
  const std::string unwaitedBranchLocal = R"(
[effects(task), return<i32>]
work() {
  return(5i32)
}

[effects(task), return<i32>]
helper([bool] cond) {
  if(cond, then() {
    [Task<i32>] inner{[spawn] work()}
  }, else() {
  })
  return(0i32)
}

[effects(task), return<i32>]
main() {
  return(helper(true))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(unwaitedBranchLocal, "/main", error));
  CHECK_MESSAGE(
      error.find("task handle must be waited before scope end: inner") != std::string::npos, error);

  const std::string waitedBranchLocal = R"(
[effects(task), return<i32>]
work() {
  return(5i32)
}

[effects(task), return<i32>]
helper([bool] cond) {
  if(cond, then() {
    [Task<i32>] inner{[spawn] work()}
    wait(inner)
  }, else() {
    [Task<i32>] inner{[spawn] work()}
    wait(inner)
  })
  return(0i32)
}

[effects(task), return<i32>]
main() {
  return(helper(true))
}
)";
  error.clear();
  CHECK_MESSAGE(validateProgram(waitedBranchLocal, "/main", error), error);
  CHECK(error.empty());
}

TEST_CASE("task handles cannot escape through non-Name wrapper expressions") {
  const std::string base = R"(
[effects(task), return<i32>]
work() {
  return(7i32)
}

[struct]
Holder() {
  [i32] x{0i32}
}

[effects(none) return<void>]
consume([Task<i32>] t) {
}

[effects(none) return<void>]
consumeValue([i32] v) {
}
)";

  std::string error;
  CHECK_FALSE(validateProgram(base + R"(
[effects(task), return<Task<i32>>]
main() {
  [Task<i32>] t{[spawn] work()}
  return(move(t))
}
)",
                              "/main",
                              error));
  CHECK_MESSAGE(error.find("task handles cannot escape their spawning function: t") !=
                    std::string::npos,
                error);

  error.clear();
  CHECK_FALSE(validateProgram(base + R"(
[effects(task), return<Task<i32>>]
main() {
  return([spawn] work())
}
)",
                              "/main",
                              error));
  CHECK_MESSAGE(
      error.find("task handles cannot escape their spawning function") != std::string::npos, error);

  error.clear();
  CHECK_FALSE(validateProgram(base + R"(
[effects(task), return<i32>]
main() {
  [Task<i32>] t{[spawn] work()}
  consume(move(t))
  return(wait(t))
}
)",
                              "/main",
                              error));
  CHECK_MESSAGE(error.find("task handles cannot escape their spawning function: t") !=
                    std::string::npos,
                error);

  error.clear();
  CHECK_FALSE(validateProgram(base + R"(
[effects(task), return<i32>]
main() {
  consume(Task<i32>{[spawn] work()})
  return(0i32)
}
)",
                              "/main",
                              error));
  CHECK_MESSAGE(
      error.find("task handles cannot escape their spawning function") != std::string::npos, error);

  error.clear();
  CHECK_FALSE(validateProgram(base + R"(
[effects(task), return<i32>]
helper([bool] cond) {
  [Task<i32>] a{[spawn] work()}
  [Task<i32>] b{[spawn] work()}
  consume(if(cond, then() { a }, else() { b }))
  return(plus(wait(a), wait(b)))
}

[effects(task), return<i32>]
main() {
  return(helper(true))
}
)",
                              "/main",
                              error));
  CHECK_MESSAGE(error.find("task handles cannot escape their spawning function: a") !=
                    std::string::npos,
                error);

  // Consuming or returning `wait(t)` yields the task result, not the handle.
  error.clear();
  CHECK_MESSAGE(validateProgram(base + R"(
[effects(task), return<i32>]
main() {
  [Task<i32>] t{[spawn] work()}
  consumeValue(wait(t))
  return(0i32)
}
)",
                                "/main",
                                error),
                error);
  CHECK(error.empty());
}

TEST_SUITE_END();
