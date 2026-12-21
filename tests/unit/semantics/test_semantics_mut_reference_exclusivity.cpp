#include "third_party/doctest.h"

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.mut_reference_exclusivity");

// Exclusivity of `Reference<T> mut` (docs/spec/pointers-and-references.md): while a `mut` reference to a place is
// live, the place is not borrowed again, not used through its own name, and not passed twice to one call.

namespace {

const char *PairStruct = R"(
[struct]
Pair() {
  [i32 mut] left{0i32}
  [i32 mut] right{0i32}
}

[return<void>]
set_two([Reference<i32> mut] first, [Reference<i32> mut] second) {
  assign(first, 1i32)
  assign(second, 2i32)
}
)";

void checkRejected(const std::string &body, const std::vector<std::string> &expected) {
  std::string error;
  CHECK_FALSE(validateProgram(std::string(PairStruct) + body, "/main", error));
  for (const std::string &fragment : expected) {
    CHECK_MESSAGE(error.find(fragment) != std::string::npos, error);
  }
}

void checkAccepted(const std::string &body) {
  std::string error;
  CHECK_MESSAGE(validateProgram(std::string(PairStruct) + body, "/main", error), error);
}

} // namespace

TEST_CASE("a second borrow of a place a mut reference borrows is rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32> mut] first{location(value)}
  [Reference<i32> mut] second{location(value)}
  assign(first, 2i32)
  assign(second, 3i32)
  return(value)
}
)",
                {"borrow conflict: value (root: value, sink: second)",
                 "already borrowed by reference first"});
}

TEST_CASE("a shared borrow of a place a mut reference borrows is rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32> mut] first{location(value)}
  [Reference<i32>] second{location(value)}
  assign(first, 2i32)
  return(dereference(second))
}
)",
                {"borrow conflict: value (root: value, sink: second)", "reference first"});
}

TEST_CASE("a borrow of a field inside a mut-borrowed struct is rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  [Reference<Pair> mut] whole{location(pair)}
  [Reference<i32> mut] part{location(pair.left)}
  assign(part, 1i32)
  assign(whole.right, 2i32)
  return(0i32)
}
)",
                {"borrow conflict: pair.left", "reference whole"});
}

TEST_CASE("reading a place through its own name while a mut reference is live is rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32> mut] ref{location(value)}
  [i32] seen{value}
  assign(ref, 2i32)
  return(seen)
}
)",
                {"borrowed binding: value (root: value, sink: ref)", "mutable reference ref"});
}

TEST_CASE("reading a borrowed field through the struct name is rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  [Reference<i32> mut] ref{location(pair.left)}
  [i32] seen{pair.left}
  assign(ref, 2i32)
  return(seen)
}
)",
                {"borrowed binding: pair.left (root: pair.left, sink: ref)"});
}

TEST_CASE("using the whole struct while one of its fields is mut borrowed is rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  [Reference<i32> mut] ref{location(pair.left)}
  [Pair] copied{pair}
  assign(ref, 2i32)
  return(copied.left)
}
)",
                {"borrowed binding: pair (root: pair, sink: ref)"});
}

TEST_CASE("writing a borrowed field through the struct name is rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  [Reference<i32> mut] ref{location(pair.left)}
  assign(pair.left, 5i32)
  assign(ref, 2i32)
  return(0i32)
}
)",
                {"borrowed binding: pair.left (root: pair.left, sink: ref)"});
}

TEST_CASE("two overlapping mut arguments to one call are rejected") {
  checkRejected(R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  set_two(location(value), location(value))
  return(value)
}
)",
                {"borrow conflict: value (root: value, sink: first)", "parameter second of the same call"});
}

TEST_CASE("a struct and its field as mut arguments to one call are rejected") {
  checkRejected(R"(
[return<void>]
touch([Reference<Pair> mut] whole, [Reference<i32> mut] part) {
  assign(whole.right, 1i32)
  assign(part, 2i32)
}

[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  touch(location(pair), location(pair.left))
  return(0i32)
}
)",
                {"borrow conflict: pair (root: pair, sink: whole)", "parameter part of the same call"});
}

TEST_CASE("disjoint fields can be borrowed together and passed together") {
  checkAccepted(R"(
[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  [Reference<i32> mut] left{location(pair.left)}
  [Reference<i32> mut] right{location(pair.right)}
  assign(left, 1i32)
  assign(right, 2i32)
  set_two(location(pair.left), location(pair.right))
  return(plus(pair.left, pair.right))
}
)");
}

TEST_CASE("sequential borrows of one place are accepted") {
  checkAccepted(R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32> mut] first{location(value)}
  assign(first, 2i32)
  [Reference<i32> mut] second{location(value)}
  assign(second, plus(dereference(second), 1i32))
  return(value)
}
)");
}

TEST_CASE("the place is usable again after the last use of the mut reference") {
  checkAccepted(R"(
[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  [Reference<i32> mut] ref{location(pair.left)}
  assign(ref, 4i32)
  [i32] seen{pair.left}
  [i32] other{pair.right}
  return(plus(seen, other))
}
)");
}

TEST_CASE("another field is readable while a mut reference borrows one field") {
  checkAccepted(R"(
[return<int>]
main() {
  [Pair mut] pair{Pair{}}
  [Reference<i32> mut] ref{location(pair.left)}
  [i32] other{pair.right}
  assign(ref, plus(other, 1i32))
  return(pair.left)
}
)");
}

TEST_CASE("shared references of one place can overlap") {
  checkAccepted(R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32>] first{location(value)}
  [Reference<i32>] second{location(value)}
  return(plus(dereference(first), dereference(second)))
}
)");
}

TEST_CASE("a by-value argument next to a mut borrow of the same place is accepted") {
  checkAccepted(R"(
[return<void>]
bump([Reference<i32> mut] target, [i32] amount) {
  assign(target, plus(dereference(target), amount))
}

[return<int>]
main() {
  [i32 mut] value{1i32}
  bump(location(value), 2i32)
  return(value)
}
)");
}

TEST_CASE("a reference of the same name declared in a later block is not a use of the earlier one") {
  checkAccepted(R"(
[return<int>]
main() {
  [i32 mut] total{0i32}
  if(true) {
    [i32 mut] first{1i32}
    [Reference<i32> mut] ref{location(first)}
    assign(ref, 2i32)
    assign(total, first)
  }
  if(true) {
    [i32 mut] second{3i32}
    [Reference<i32> mut] ref{location(second)}
    assign(ref, 4i32)
    assign(total, plus(total, second))
  }
  return(total)
}
)");
}

TEST_SUITE_END();
