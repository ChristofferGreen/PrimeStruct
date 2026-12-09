#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

// `[pure]` asserts the purity level `pure` (docs/spec/transforms.md): the check reads the level the program outline shows,
// and a definition that is not pure is rejected with the write or the call that makes it so.

TEST_SUITE_BEGIN("primestruct.semantics.calls_flow.pure");

namespace {

void checkAccepted(const std::string &source) {
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

void checkRejected(const std::string &source, const std::string &message) {
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find(message) != std::string::npos, error);
}

const std::string Main = R"(
[return<int>]
main() {
  return(0i32)
}
)";

} // namespace

TEST_CASE("a pure function, one that changes a local and one that hands a local to a writer are "
          "accepted") {
  checkAccepted(R"(
[return<void> effects(none)]
bump([i32 mut] value) {
  assign(value, plus(value, 1i32))
}

[pure return<i32>]
double_it([i32] value) {
  return(multiply(value, 2i32))
}

[pure return<i32>]
counted([i32] value) {
  [i32 mut] total{value}
  bump(total)
  assign(total, plus(total, 1i32))
  return(total)
}

[pure return<i32>]
chained([i32] value) {
  return(double_it(counted(value)))
}
)" + Main);
}

TEST_CASE("pure with effects(none) is accepted and pure with another effects set is an error") {
  checkAccepted(R"(
[pure return<i32> effects(none)]
double_it([i32] value) {
  return(multiply(value, 2i32))
}
)" + Main);
  checkRejected(R"(
[pure return<i32> effects(io_out)]
double_it([i32] value) {
  return(multiply(value, 2i32))
}
)" + Main,
                "pure conflicts with effects(io_out) on /double_it");
}

TEST_CASE(
    "a pure function that writes through a mut parameter is rejected and the write is named") {
  checkRejected(R"(
[pure return<void>]
bump([i32 mut] value) {
  assign(value, plus(value, 1i32))
}
)" + Main,
                "pure definition /bump writes through the parameter `value`");
}

TEST_CASE(
    "a pure function that hands its mut parameter to a writer is rejected and the call is named") {
  checkRejected(
      R"(
[return<void> effects(none)]
bump([i32 mut] value) {
  assign(value, plus(value, 1i32))
}

[pure return<void>]
bump_twice([i32 mut] value) {
  bump(value)
  bump(value)
}
)" + Main,
      "pure definition /bump_twice hands the parameter `value` to /bump, which writes through it");
}

TEST_CASE("a pure method of a mut struct that writes this is rejected") {
  checkRejected(R"(
[struct]
Counter() {
  [i32 mut] count{0i32}

  [pure mut return<void>]
  advance() {
    assign(this.count, plus(this.count, 1i32))
  }
}
)" + Main,
                "writes through the parameter `this`");
}

TEST_CASE("a pure function that prints, allocates or calls an impure function is rejected by the "
          "effect check") {
  checkRejected(R"(
[pure return<i32>]
shout([i32] value) {
  print_line(value)
  return(value)
}
)" + Main,
                "print_line requires io_out effect");
  checkRejected(R"(
[return<i32>]
report([i32] value) {
  print_line(value)
  return(value)
}

[pure return<i32>]
relay([i32] value) {
  return(report(value))
}
)" + Main,
                "effect in /relay");
}

TEST_CASE("pure is refused on a namespace, a struct and with arguments, and a repeat is an error") {
  checkRejected(R"(
[namespace pure]
tools() {
}
)" + Main,
                "pure is not supported on a namespace yet: /tools");
  checkRejected(R"(
[struct pure]
Point() {
  [i32] x{0i32}
}
)" + Main,
                "pure is only valid on functions and methods: /Point");
  checkRejected(R"(
[pure pure return<i32>]
double_it([i32] value) {
  return(multiply(value, 2i32))
}
)" + Main,
                "duplicate pure transform on /double_it");
}

TEST_SUITE_END();
