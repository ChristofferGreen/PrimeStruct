#include "third_party/doctest.h"

#include "definitions/SemanticsShaderDefinitions.h"
#include "primec/semantics/Semantics.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"

#include <string>
#include <vector>

using namespace primec;
using namespace primec::semantics;

TEST_SUITE_BEGIN("primestruct.semantics.shaders");

namespace {

bool validateShaderSource(const std::string &source, std::string &error) {
  error.clear();
  Lexer lexer(source);
  Parser parser(lexer.tokenize());
  Program program;
  if (!parser.parse(program, error)) {
    return false;
  }
  Semantics semantics;
  const std::vector<std::string> defaults = {"io_out", "io_err"};
  return semantics.validate(program, "/main", error, defaults, defaults);
}

} // namespace

TEST_CASE("rejects shader with missing or invalid stage argument") {
  std::string error;
  CHECK(!validateShaderSource(R"(
[struct layout(c)] V() { [f32] x{0.0f32} }
[struct layout(c)] U() { [f32] s{1.0f32} }
[struct layout(c)] O() { [f32] x{0.0f32} [f32] y{0.0f32} [f32] z{0.0f32} [f32] w{1.0f32} }
[shader(geometry) return<O> effects(none)]
bad([V] v, [U] u) { return(O{}) }
[return<i32>] main() { return(0i32) }
)",
                              error));
  CHECK(error.find("vertex or fragment") != std::string::npos);

  CHECK(!validateShaderSource(R"(
[struct layout(c)] V() { [f32] x{0.0f32} }
[struct layout(c)] U() { [f32] s{1.0f32} }
[struct layout(c)] O() { [f32] x{0.0f32} [f32] y{0.0f32} [f32] z{0.0f32} [f32] w{1.0f32} }
[shader return<O> effects(none)]
bad([V] v, [U] u) { return(O{}) }
[return<i32>] main() { return(0i32) }
)",
                              error));
  CHECK(error.find("vertex or fragment") != std::string::npos);
}

TEST_CASE("rejects impure shader effects") {
  std::string error;
  CHECK(!validateShaderSource(R"(
[struct layout(c)] V() { [f32] x{0.0f32} }
[struct layout(c)] U() { [f32] s{1.0f32} }
[struct layout(c)] O() { [f32] x{0.0f32} [f32] y{0.0f32} [f32] z{0.0f32} [f32] w{1.0f32} }
[shader(vertex) return<O> effects(heap_alloc)]
bad([V] v, [U] u) { return(O{}) }
[return<i32>] main() { return(0i32) }
)",
                              error));
  CHECK(error.find("effects(none)") != std::string::npos);

  CHECK(!validateShaderSource(R"(
[struct layout(c)] V() { [f32] x{0.0f32} }
[struct layout(c)] U() { [f32] s{1.0f32} }
[struct layout(c)] O() { [f32] x{0.0f32} [f32] y{0.0f32} [f32] z{0.0f32} [f32] w{1.0f32} }
[shader(vertex) return<O>]
bad([V] v, [U] u) { return(O{}) }
[return<i32>] main() { return(0i32) }
)",
                              error));
  CHECK(error.find("effects(none)") != std::string::npos);
}

TEST_CASE("rejects non-layout-c vertex input and short varying output") {
  std::string error;
  CHECK(!validateShaderSource(R"(
[struct] V() { [f32] x{0.0f32} }
[struct layout(c)] U() { [f32] s{1.0f32} }
[struct layout(c)] O() { [f32] x{0.0f32} [f32] y{0.0f32} [f32] z{0.0f32} [f32] w{1.0f32} }
[shader(vertex) return<O> effects(none)]
bad([V] v, [U] u) { return(O{}) }
[return<i32>] main() { return(0i32) }
)",
                              error));
  CHECK(error.find("layout(c)") != std::string::npos);

  CHECK(!validateShaderSource(R"(
[struct layout(c)] V() { [f32] x{0.0f32} }
[struct layout(c)] U() { [f32] s{1.0f32} }
[struct layout(c)] O() { [f32] x{0.0f32} [f32] y{0.0f32} }
[shader(vertex) return<O> effects(none)]
bad([V] v, [U] u) { return(O{}) }
[return<i32>] main() { return(0i32) }
)",
                              error));
  CHECK(error.find("at least 4") != std::string::npos);
}

TEST_CASE("rejects fragment shader with invalid return field count") {
  std::string error;
  CHECK(!validateShaderSource(R"(
[struct layout(c)] Vary() { [f32] x{0.0f32} [f32] y{0.0f32} [f32] z{0.0f32} [f32] w{1.0f32} }
[struct layout(c)] U() { [f32] s{1.0f32} }
[struct layout(c)] BadOut() { [f32] r{0.0f32} [f32] g{0.0f32} }
[shader(fragment) return<BadOut> effects(none)]
bad([Vary] f, [U] u) { return(BadOut{}) }
[return<i32>] main() { return(0i32) }
)",
                              error));
  CHECK(error.find("at least 4") != std::string::npos);
}

TEST_CASE("accepts valid vertex and fragment shaders") {
  std::string error;
  const bool ok = validateShaderSource(R"(
[struct layout(c)] V() {
  [f32] px{0.0f32}
  [f32] py{0.0f32}
  [f32] u{0.0f32}
  [f32] v{0.0f32}
}
[struct layout(c)] U() {
  [f32] scale{1.0f32}
}
[struct layout(c)] Vary() {
  [f32] cx{0.0f32}
  [f32] cy{0.0f32}
  [f32] cz{0.0f32}
  [f32] cw{1.0f32}
  [f32] u{0.0f32}
  [f32] v{0.0f32}
}
[struct layout(c)] Out() {
  [f32] r{0.0f32}
  [f32] g{0.0f32}
  [f32] b{0.0f32}
  [f32] a{1.0f32}
}

[return<f32> effects(none)]
helper([f32] x, [f32] s) {
  return(multiply(x, s))
}

[shader(vertex) return<Vary> effects(none)]
vert([V] v, [U] u) {
  return(Vary{[cx] helper(v.px, u.scale), [cy] helper(v.py, u.scale), [cz] 0.5f32, [cw] 1.0f32, [u] v.u, [v] v.v})
}

[shader(fragment) return<Out> effects(none)]
frag([Vary] f, [U] u) {
  return(Out{[r] multiply(f.u, u.scale), [g] multiply(f.v, u.scale), [b] 0.5f32, [a] 1.0f32})
}

[return<i32>]
main() {
  return(0i32)
}
)",
                                       error);
  INFO(error);
  CHECK(ok);
  CHECK(error.empty());
}

TEST_SUITE_END();
