#include "third_party/doctest.h"

#include "test_semantics_helpers.h"

TEST_SUITE_BEGIN("primestruct.semantics.text_views");

// A `string` converts to a StringView where one is expected (docs/spec/strings-and-views.md, Current surface of the
// text view).

TEST_CASE("a string converts to a StringView parameter, field, binding, assignment and return") {
  const std::string source = R"(
import /std/text/view/*

[struct]
Label {
  [StringView] text{StringView{}}
}

[struct]
Counter {
  [i32] base{0i32}

  [return<i32>]
  add([StringView] text) {
    return(plus(this.base, text.count()))
  }
}

[return<i32>]
width([StringView] text) {
  return(text.count())
}

[return<i32>]
total([StringView] first, [args<StringView>] rest) {
  return(plus(first.count(), rest.count()))
}

[return<StringView>]
fallback() {
  return("none")
}

[return<int>]
main() {
  [string] word{"four"}
  [StringView] bound{"seven"}
  [StringView mut] later{StringView{}}
  later = word
  [Label] label{Label{[text] "label"}}
  [Counter] counter{Counter{}}
  [i32] sum{plus(width("hello"), width(word))}
  return(plus(plus(sum, counter.add("ab")), total("a", "b", word)))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a non-text argument for a StringView parameter is rejected") {
  const std::string source = R"(
import /std/text/view/*

[return<i32>]
width([StringView] text) {
  return(text.count())
}

[return<int>]
main() {
  return(width(42i32))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("argument type mismatch for /width parameter text: expected /std/text/view/StringView "
                           "got i32") != std::string::npos,
                error);
}

TEST_CASE("an owned String still needs view() for a StringView parameter") {
  const std::string source = R"(
import /std/text/*
import /std/text/view/*

[return<i32> effects(none)]
width([StringView] text) {
  return(text.count())
}

[return<int> effects(heap_alloc)]
main() {
  [String] owned{stringFrom("abc")}
  return(width(owned))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("expected /std/text/view/StringView got /std/text/String") != std::string::npos, error);
}

TEST_CASE("a user struct named StringView does not take a string") {
  const std::string source = R"(
import /std/text/view/*

namespace app {
  [public struct]
  StringView() {
    [public i32] size{0i32}
  }

  [public return<i32>]
  width([StringView] text) {
    return(text.size)
  }
}

[return<int>]
main() {
  return(/app/width("abc"))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("argument type mismatch for /app/width parameter text: expected /app/StringView") !=
                    std::string::npos,
                error);
}

TEST_CASE("a string overload is the exact match next to a StringView overload") {
  const std::string source = R"(
import /std/text/view/*

[return<i32>]
describe([string] text) {
  return(1i32)
}

[return<i32>]
describe([StringView] text) {
  return(10i32)
}

[return<int>]
main() {
  [StringView] view{"view"}
  return(plus(describe("text"), describe(view)))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a literal takes the StringView overload when no overload takes the string") {
  const std::string source = R"(
import /std/text/view/*

[return<i32>]
pick([i32] x) {
  return(x)
}

[return<i32>]
pick([StringView] x) {
  return(x.count())
}

[return<int>]
main() {
  [string] word{"four"}
  return(plus(plus(pick("yy"), pick(word)), pick(textOf("z"))))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a literal finds no overload when none takes a StringView") {
  const std::string source = R"(
import /std/text/view/*

[return<i32>]
pick([i32] x) {
  return(x)
}

[return<i32>]
pick([f32] x) {
  return(2i32)
}

[return<int>]
main() {
  return(pick("yy"))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(error.find("no viable overload for /pick") != std::string::npos, error);
}

TEST_CASE("a string converts at a StringView field of a generic struct only") {
  const std::string head = R"(
import /std/text/view/*

[struct]
Route<T>() {
  [StringView] method{StringView{}}
  [T] state{}
}

[return<int>]
main() {
)";
  std::string error;
  const std::string accepted = head + R"(
  [string] name{"GET"}
  [Route<i32>] byValue{Route<i32>{[method] name, [state] 3i32}}
  [Route<i32>] byLiteral{Route<i32>{[method] "POST", [state] 4i32}}
  return(plus(byValue.state, byLiteral.state))
}
)";
  CHECK_MESSAGE(validateProgram(accepted, "/main", error), error);
  const std::string rejected = head + R"(
  [Route<i32>] bad{Route<i32>{[method] 5i32, [state] 3i32}}
  return(bad.state)
}
)";
  CHECK_FALSE(validateProgram(rejected, "/main", error));
  CHECK_MESSAGE(error.find("parameter method: expected /std/text/view/StringView got i32") !=
                    std::string::npos,
                error);
}

TEST_CASE("a block expression that yields a struct local is an argument of that struct type") {
  const std::string head = R"(
import /std/text/*

[struct]
Other() {
  [i32] size{0i32}
}

[return<i32>]
first_byte([String] text) {
  return(convert<i32>(text.byteAt(0i32)))
}

[return<int>]
main() {
)";
  std::string error;
  const std::string accepted = head + R"(
  return(first_byte(block() { [String] e{String{}} e }))
}
)";
  CHECK_MESSAGE(validateProgram(accepted, "/main", error), error);
  const std::string rejected = head + R"(
  return(first_byte(block() { [Other] o{Other{}} o }))
}
)";
  CHECK_FALSE(validateProgram(rejected, "/main", error));
  CHECK_MESSAGE(
      error.find("argument type mismatch for /first_byte parameter text: expected /std/text/String "
                 "got /Other") != std::string::npos,
      error);
}

TEST_CASE("an indexed non-text element for a StringView parameter is rejected") {
  const std::string source = R"(
import /std/text/view/*

[struct]
Item {
  [i32] size{1i32}
}

[return<i32>]
width([StringView] text) {
  return(text.count())
}

[return<int>]
main() {
  [array<i32>] numbers{array<i32>{1i32}}
  [array<Item>] items{array<Item>{Item{}}}
  return(plus(width(numbers[0i32]), width(items[0i32].size)))
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK_MESSAGE(
      error.find(
          "argument type mismatch for /width parameter text: expected /std/text/view/StringView "
          "got i32") != std::string::npos,
      error);
}

TEST_CASE("an indexed string element and an element's string field convert to a StringView") {
  const std::string source = R"(
import /std/text/view/*

[struct]
Branch {
  [string] name{"bb"}
}

[return<i32>]
width([StringView] text) {
  return(text.count())
}

[return<int>]
main() {
  [array<Branch>] branches{array<Branch>{Branch{}}}
  [array<string>] words{array<string>{"abc"}}
  [StringView] view{branches[0i32].name}
  return(plus(plus(width(branches[0i32].name), width(words[0i32])), view.count()))
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a string literal copied into a String binding needs heap_alloc") {
  const std::string body = "  [String] word{\"hey\"}\n  return(word.count())\n}\n";
  const std::string accepted =
      "import /std/text/*\n\n[effects(heap_alloc) return<int>]\nmain() {\n" + body;
  std::string error;
  CHECK_MESSAGE(validateProgram(accepted, "/main", error), error);
  const std::string rejected =
      "import /std/text/*\n\n[effects(none) return<int>]\nmain() {\n" + body;
  error.clear();
  CHECK_FALSE(validateProgram(rejected, "/main", error));
  CHECK(error.find("/std/text/stringFrom requires heap_alloc effect in /main") !=
        std::string::npos);
}

TEST_CASE("a string literal assigned to a String field needs heap_alloc") {
  const std::string head =
      "import /std/text/*\n\n[struct]\nHolder() {\n  [String mut] text{String{}}\n}\n\n";
  const std::string body =
      "  [Holder mut] h{Holder{}}\n  h.text = \"abcd\"\n  return(h.text.count())\n}\n";
  const std::string accepted = head + "[effects(heap_alloc) return<int>]\nmain() {\n" + body;
  std::string error;
  CHECK_MESSAGE(validateProgram(accepted, "/main", error), error);
  const std::string rejected = head + "[effects(none) return<int>]\nmain() {\n" + body;
  error.clear();
  CHECK_FALSE(validateProgram(rejected, "/main", error));
  CHECK(error.find("/std/text/stringFrom requires heap_alloc effect in /main") !=
        std::string::npos);
}

// The receiver is a view of a `String` field of a struct the program imports by its short name.
const std::string ImportedFieldViewHead = R"(
import /std/http/*
import /std/http/client/*
import /std/text/*
import /std/text/view/*

[unsafe int effects(heap_alloc)]
main() {
  [ClientResponse mut] response{ClientResponse{}}
  response.body = stringFrom("https://a/account/1")
)";

TEST_CASE("a literal converts to a StringView argument on a view of an imported struct's field") {
  const std::string source = ImportedFieldViewHead + R"(
  if(response.body.view().endsWith("/account/1")) {
    return(1)
  }
  return(0)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a non-text argument on a view of an imported struct's field is rejected") {
  const std::string source = ImportedFieldViewHead + R"(
  if(response.body.view().endsWith(5)) {
    return(1)
  }
  return(0)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find(
            "argument type mismatch for /std/text/view/StringView/endsWith parameter suffix") !=
        std::string::npos);
}

// A vector instance keeps the spelling of its element type from the first instantiation (`/std/text/String`), a
// binding the spelling it was written with (`String`); an index of the vector must not depend on which came first.
namespace {
const char *const StringVectorIndexHead = R"(
import /std/text/*
import /std/collections/*
import /std/ui/native/*

[struct]
Greeter() {
  [i32] n{0}
}

[effects(heap_alloc)]
count_in([vector<i32> mut] values) {
  return(values.count())
}

[return<int> effects(heap_alloc)]
main() {
  [AppHandlers<Greeter> mut] handlers{AppHandlers<Greeter>{[state] Greeter{}}}
  [vector<String> mut] names{vector<String>{}}
  names.push(stringFrom("a"))
)";
} // namespace

TEST_CASE("a vector of strings indexes beside an AppHandlers instance") {
  const std::string source = std::string(StringVectorIndexHead) + R"(
  [String] shown{names[0]}
  return(0)
}
)";
  std::string error;
  CHECK_MESSAGE(validateProgram(source, "/main", error), error);
}

TEST_CASE("a vector of strings is not a vector of integers beside an AppHandlers instance") {
  const std::string source = std::string(StringVectorIndexHead) + R"(
  [i32] total{count_in(names)}
  return(0)
}
)";
  std::string error;
  CHECK_FALSE(validateProgram(source, "/main", error));
  CHECK(error.find("argument type mismatch for /count_in parameter values") != std::string::npos);
}

TEST_SUITE_END();
