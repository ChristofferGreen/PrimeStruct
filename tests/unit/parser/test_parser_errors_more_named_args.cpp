#include "test_parser_errors_more_helpers.h"

TEST_SUITE_BEGIN("primestruct.parser.errors.named_args");

TEST_CASE("named args for builtin fail in parser") {
  const std::string source = R"(
[return<int>]
main() {
  return(plus([left] 1i32, [right] 2i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("named arguments not supported for builtin calls") != std::string::npos);
}

TEST_CASE("named args for slash builtin fail in parser") {
  const std::string source = R"(
[return<int>]
main() {
  return(/plus([left] 1i32, [right] 2i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("named arguments not supported for builtin calls") != std::string::npos);
}

TEST_CASE("named args for collection builtin fail in parser") {
  const std::string source = R"(
[return<int>]
main() {
  return(array<i32>([first] 1i32, [second] 2i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("named arguments not supported for builtin calls") != std::string::npos);
}

TEST_CASE("named args for pathspace builtins fail in parser") {
  const std::string source = R"(
[return<void> effects(pathspace_notify, pathspace_insert, pathspace_take)]
main() {
  notify([path] "/events/test"utf8, [value] 1i32)
  insert([path] "/events/test"utf8, [value] 1i32)
  take([path] "/events/test"utf8)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("named arguments not supported for builtin calls") != std::string::npos);
}

TEST_CASE("named args reject slash identifiers") {
  const std::string source = R"(
[return<int>]
main() {
  return(add([/foo] 1i32, 2i32))
}
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK_FALSE(parser.parse(program, error));
  CHECK(error.find("named argument must be a simple identifier") != std::string::npos);
}

TEST_CASE("execution positional argument after named parses") {
  const std::string source = R"(
[return<int>]
main() {
  return(1i32)
}

execute_task([a] 1i32, 2i32)
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK(parser.parse(program, error));
  CHECK(error.empty());
}

TEST_CASE("execution named arguments cannot target builtins") {
  const std::string source = R"(
[return<int>]
main() {
  return(1i32)
}

[return<void>]
execute_task([array<i32>] items) {
  return()
}

execute_task([items] array<i32>([first] 1i32))
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("named arguments not supported for builtin calls") != std::string::npos);
}

TEST_CASE("execution positional after named with collections parses") {
  const std::string source = R"(
[return<int>]
main() {
  return(1i32)
}

execute_task([items] array<i32>(1i32, 2i32), map<i32, i32>(1i32, 2i32))
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK(parser.parse(program, error));
  CHECK(error.empty());
}

TEST_CASE("positional argument after named parses") {
  const std::string source = R"(
[return<int>]
foo([i32] a, [i32] b) {
  return(a)
}

[return<int>]
main() {
  return(foo([a] 1i32, 2i32))
}
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK(parser.parse(program, error));
  CHECK(error.empty());
}

TEST_CASE("a lambda whose capture list starts with mut parses as a call argument") {
  const std::string source = R"(
[return<int>]
main() {
  return(apply([mut calls{0i32}, bias]([i32] x) { return(x) }, [a] 2i32))
}
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  REQUIRE(parser.parse(program, error));
  const auto &call = program.definitions[0].statements[0].args()[0];
  REQUIRE(call.args().size() == 2);
  CHECK(call.args()[0].isLambda);
  REQUIRE_FALSE(call.args()[0].lambdaCaptures().empty());
  CHECK_FALSE(call.argNames()[0].has_value());
  REQUIRE(call.argNames()[1].has_value());
  CHECK(*call.argNames()[1] == "a");
}

TEST_CASE("a keyword label still fails to parse") {
  const std::string source = R"(
[return<int>]
main() {
  return(apply([mut] 1i32))
}
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK_FALSE(parser.parse(program, error));
  CHECK(error.find("reserved keyword cannot be used as identifier") != std::string::npos);
}

TEST_CASE("a lambda return type stated twice fails to parse") {
  const std::string source = R"(
[return<int>]
main() {
  return(apply([return<i32>, return<i32>]([i32] x) { return(x) }))
}
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK_FALSE(parser.parse(program, error));
  CHECK(error.find("lambda return type is stated more than once") != std::string::npos);
}

TEST_CASE("lambda effects stated twice or mixing none fail to parse") {
  auto parseError = [](const std::string &source) {
    primec::Lexer lexer(source);
    primec::Parser parser(lexer.tokenize());
    primec::Program program;
    std::string error;
    CHECK_FALSE(parser.parse(program, error));
    return error;
  };
  CHECK(parseError(R"(
main() {
  [effects(io_out), effects(io_err)]() { print_line(1) }
}
)")
            .find("lambda effects are stated more than once") != std::string::npos);
  CHECK(parseError(R"(
main() {
  [effects(none, io_out)]() { print_line(1) }
}
)")
            .find("effects(none) cannot be combined with other effects") != std::string::npos);
}

TEST_CASE("a lambda return type without a type fails to parse") {
  const std::string source = R"(
[return<int>]
main() {
  return(apply([return]([i32] x) { return(x) }))
}
)";
  primec::Lexer lexer(source);
  primec::Parser parser(lexer.tokenize());
  primec::Program program;
  std::string error;
  CHECK_FALSE(parser.parse(program, error));
  CHECK(error.find("lambda return type requires a template argument") != std::string::npos);
}

TEST_SUITE_END();
