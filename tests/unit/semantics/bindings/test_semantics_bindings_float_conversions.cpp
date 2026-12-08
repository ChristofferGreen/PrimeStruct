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

TEST_CASE("a plain integer literal beyond the exact f32 range is a diagnostic at an f32 parameter") {
  std::string error;
  CHECK_FALSE(validateSurface(R"(
[f32 effects(none)] take32([f32] v) { return(v) }
[int effects(none)] main() {
  [f32] y{take32(16777217)}
  return(0)
}
)",
                              error));
  CHECK(error.find("integer literal 16777217 is not exactly representable as f32") != std::string::npos);
}

TEST_SUITE_END();
