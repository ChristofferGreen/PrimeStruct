#include "third_party/doctest.h"

#include "../test_semantics_helpers.h"

// A value of another numeric type reaches a float only through `convert<T>(...)`; a plain literal takes the type
// its site expects. These go through the compile pipeline so plain literals are read as the surface writes them.

TEST_SUITE_BEGIN("primestruct.semantics.bindings.float_conversions");

namespace {

bool validateSurface(const std::string &source, std::string &error) {
  const std::vector<std::string> defaults = {"io_out", "io_err"};
  return validateProgramThroughCompilePipeline(source, "/main", defaults, defaults, error);
}

} // namespace

TEST_CASE("an integer or bool argument for a float parameter needs convert") {
  SUBCASE("i32 local for f64") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[f64 effects(none)] take([f64] v) { return(v) }
[int effects(none)] main() {
  [i32] a{1}
  [f64] y{take(a)}
  return(0)
}
)",
                                error));
    CHECK(error.find("argument type mismatch for /take parameter v: expected f64 got i32; write "
                     "convert<f64>(...)") != std::string::npos);
  }
  SUBCASE("suffixed i32 literal for f64") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[f64 effects(none)] take([f64] v) { return(v) }
[int effects(none)] main() {
  [f64] y{take(1i32)}
  return(0)
}
)",
                                error));
    CHECK(error.find("argument type mismatch for /take parameter v: expected f64 got i32") !=
          std::string::npos);
  }
  SUBCASE("i64 local for f32") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[f32 effects(none)] take32([f32] v) { return(v) }
[int effects(none)] main() {
  [i64] a{1}
  [f32] y{take32(a)}
  return(0)
}
)",
                                error));
    CHECK(error.find("argument type mismatch for /take32 parameter v: expected f32 got i64; write "
                     "convert<f32>(...)") != std::string::npos);
  }
  SUBCASE("bool for f64") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[f64 effects(none)] take([f64] v) { return(v) }
[int effects(none)] main() {
  [f64] y{take(true)}
  return(0)
}
)",
                                error));
    CHECK(error.find("argument type mismatch for /take parameter v: expected f64 got bool") !=
          std::string::npos);
  }
}

TEST_CASE("a plain literal or a convert passes a float parameter") {
  std::string error;
  CHECK_MESSAGE(validateSurface(R"(
[f64 effects(none)] take([f64] v) { return(v) }
[f32 effects(none)] take32([f32] v) { return(v) }
[int effects(none)] main() {
  [i32] a{1}
  [f64] x{take(1)}
  [f32] y{take32(1)}
  [f64] z{take(convert<f64>(a))}
  [f32] w{take32(-16777216)}
  return(0)
}
)",
                                error),
                error);
}

TEST_CASE(
    "a plain integer literal beyond the exact f32 range is a diagnostic at an f32 parameter") {
  std::string error;
  CHECK_FALSE(validateSurface(R"(
[f32 effects(none)] take32([f32] v) { return(v) }
[int effects(none)] main() {
  [f32] y{take32(16777217)}
  return(0)
}
)",
                              error));
  CHECK(error.find("integer literal 16777217 is not exactly representable as f32") !=
        std::string::npos);
}

TEST_CASE("a brace-constructor field value of another scalar type needs convert") {
  SUBCASE("positional f32 for an f64 field") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[struct] Holder() { [f64] v{0.0} }
[int effects(none)] main() {
  [f32] a{0.1}
  [Holder] h{Holder{a}}
  return(0)
}
)",
                                error));
    CHECK(error.find(
              "field initializer type mismatch for /Holder field v: expected f64 got f32; write "
              "convert<f64>(...)") != std::string::npos);
  }
  SUBCASE("labeled i32 for an i64 field") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[struct] Holder() { [i64] v{0} }
[int effects(none)] main() {
  [i32] a{1}
  [Holder] h{Holder{[v] a}}
  return(0)
}
)",
                                error));
    CHECK(error.find(
              "field initializer type mismatch for /Holder field v: expected i64 got i32; write "
              "convert<i64>(...)") != std::string::npos);
  }
  SUBCASE("bool for an i32 field") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[struct] Holder() { [i32] v{0} }
[int effects(none)] main() {
  [Holder] h{Holder{true}}
  return(0)
}
)",
                                error));
    CHECK(
        error.find("field initializer type mismatch for /Holder field v: expected i32 got bool") !=
        std::string::npos);
  }
}

TEST_CASE("a brace-constructor field takes a plain literal, its own type or a convert") {
  std::string error;
  CHECK_MESSAGE(validateSurface(R"(
[struct] Holder() {
  [f64] wide{0.0}
  [f32] narrow{0.0}
  [i64] count{0}
  [u8] small{0}
}
[int effects(none)] main() {
  [f32] a{0.1}
  [i32] n{2}
  [Holder] first{Holder{1, 2, 3, 4}}
  [Holder] second{Holder{[wide] convert<f64>(a), [narrow] a, [count] convert<i64>(n), [small] 200}}
  [Holder] third{Holder{0.5, 0.25}}
  return(0)
}
)",
                                error),
                error);
}

TEST_CASE("an f64 and an f32 operand of a builtin operator need convert") {
  SUBCASE("arithmetic") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[int effects(none)] main() {
  [f32] a{0.1}
  [f64] w{1.0}
  [f64] y{w + a}
  return(0)
}
)",
                                error));
    CHECK(error.find("arithmetic operators do not support mixed f64/f32 operands; write "
                     "convert<f64>(...)") != std::string::npos);
  }
  SUBCASE("comparison") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[int effects(none)] main() {
  [f32] a{0.1}
  [f64] w{1.0}
  if(w == a) {
    return(1)
  }
  return(0)
}
)",
                                error));
    CHECK(
        error.find("comparisons do not support mixed f64/f32 operands; write convert<f64>(...)") !=
        std::string::npos);
  }
  SUBCASE("suffixed f32 literal next to an f64") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[int effects(none)] main() {
  [f64] w{1.0}
  [f64] y{w * 2.0f32}
  return(0)
}
)",
                                error));
    CHECK(error.find("arithmetic operators do not support mixed f64/f32 operands") !=
          std::string::npos);
  }
}

TEST_CASE("a plain float literal or a convert next to an f64 operand compiles") {
  std::string error;
  CHECK_MESSAGE(validateSurface(R"(
[int effects(none)] main() {
  [f32] a{0.1}
  [f64] w{1.0}
  [f64] y{w * 10.0 + convert<f64>(a)}
  [f32] z{a * 0.5 - convert<f32>(w)}
  if(w < 0.5 || y == convert<f64>(a) || z > a) {
    return(1)
  }
  return(0)
}
)",
                                error),
                error);
}

TEST_CASE("a typed integer argument of another width needs convert") {
  SUBCASE("i32 local for i64") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[i64 effects(none)] wide([i64] v) { return(v) }
[int effects(none)] main() {
  [i32] a{1}
  [i64] y{wide(a)}
  return(0)
}
)",
                                error));
    CHECK(error.find("argument type mismatch for /wide parameter v: expected i64 got i32; write "
                     "convert<i64>(...)") != std::string::npos);
  }
  SUBCASE("i64 local for i32") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[i32 effects(none)] narrow([i32] v) { return(v) }
[int effects(none)] main() {
  [i64] a{1}
  [i32] y{narrow(a)}
  return(0)
}
)",
                                error));
    CHECK(error.find("argument type mismatch for /narrow parameter v: expected i32 got i64; write "
                     "convert<i32>(...)") != std::string::npos);
  }
  SUBCASE("f64 local for f32") {
    std::string error;
    CHECK_FALSE(validateSurface(R"(
[f32 effects(none)] half([f32] v) { return(v) }
[int effects(none)] main() {
  [f64] a{0.1}
  [f32] y{half(a)}
  return(0)
}
)",
                                error));
    CHECK(error.find("argument type mismatch for /half parameter v: expected f32 got f64; write "
                     "convert<f32>(...)") != std::string::npos);
  }
}

TEST_CASE("a plain integer literal or a convert passes an integer parameter of another width") {
  std::string error;
  CHECK(validateSurface(R"(
[i64 effects(none)] wide([i64] v) { return(v) }
[int effects(none)] main() {
  [i32] a{1}
  [i64] y{wide(5)}
  [i64] z{wide(-3)}
  [i64] w{wide(convert<i64>(a))}
  return(convert<int>(y + z + w))
}
)",
                        error));
  CHECK(error.empty());
}

TEST_SUITE_END();
