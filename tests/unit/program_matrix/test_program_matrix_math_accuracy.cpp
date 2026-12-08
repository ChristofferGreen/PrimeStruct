#include "program_matrix.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.program_matrix.math_accuracy");

// `pow`, `exp`, `exp2`, `log`, `log2` and `log10` on f64 are within 4 ulp of the C library
// (docs/spec/host-and-core-library.md, accuracy of the math builtins). Each program compares its results with the
// C library's, written into the source as exact f64 literals, and exits with the number that are further off.
namespace {

std::string f64Literal(double value) {
  char text[64];
  std::snprintf(text, sizeof(text), "%.17g", value);
  std::string literal = text;
  if (literal.find_first_of(".en") == std::string::npos) {
    literal += ".0";
  }
  return literal + "f64";
}

struct Check {
  std::string expr;
  double want;
};

void runAccuracyProgram(const std::string &name,
                        const std::vector<Check> &checks,
                        const std::string &extra = "") {
  std::string body = extra;
  for (const Check &check : checks) {
    body += "  bad = bad + off(" + check.expr + ", " + f64Literal(check.want) + ")\n";
  }
  program_matrix::ProgramCase program;
  program.name = name;
  program.source = R"(
import /std/math/*

// 1 when `got` is more than 2 |want| 2^-52 (at most 4 ulp) from `want`.
[i32 effects(none)]
off([f64] got, [f64] want) {
  if(is_nan(got)) {
    return(1)
  }
  [f64 mut] diff{got - want}
  if(diff < 0.0f64) {
    diff = -diff
  }
  [f64 mut] size{want}
  if(size < 0.0f64) {
    size = -size
  }
  if(diff > size * 4.440892098500626e-16f64) {
    return(1)
  }
  return(0)
}

[i32 effects(none)]
main() {
  [i32 mut] bad{0}
)" + body + R"(  return(bad)
}
)";
  program.exitCode = 0;
  program.onlyConfigs = {"vm-O0", "vm-O2", "native-O0", "native-O2"};
  program_matrix::runProgramMatrix(program);
}

} // namespace

TEST_CASE("pow is within 4 ulp of the C library") {
  std::vector<Check> checks;
  for (const double base :
       {0.001, 0.37, 0.5, 0.999, 1.5, 2.0, 3.0, 10.0, 14.826904, 16.0, 123.456, 1.0e10}) {
    for (const double exponent : {-3.5, -1.0, -0.5, 0.2629, 0.5, 1.0, 2.0, 3.0, 7.25, 30.5}) {
      const double want = std::pow(base, exponent);
      if (std::isnormal(want)) {
        checks.push_back({"pow(" + f64Literal(base) + ", " + f64Literal(exponent) + ")", want});
      }
    }
  }
  // A negative base takes whole exponents; an odd one keeps the sign. Other exponents give NaN.
  for (const double base : {-0.5, -1.0, -2.0, -14.826904}) {
    for (const double exponent : {-3.0, 2.0, 3.0, 7.0, 30.0}) {
      checks.push_back({"pow(" + f64Literal(base) + ", " + f64Literal(exponent) + ")",
                        std::pow(base, exponent)});
    }
  }
  const std::string nanChecks = R"(  if(!is_nan(pow(-2.0f64, 0.5f64))) {
    bad = bad + 1
  }
)";
  runAccuracyProgram("math_accuracy_pow", checks, nanChecks);
}

TEST_CASE("exp, exp2, log, log2 and log10 are within 4 ulp of the C library") {
  std::vector<Check> checks;
  for (const double x :
       {-700.5, -30.25, -1.0, -0.3, 1.0e-9, 0.5, 1.0, 1.8722, 2.0, 10.0, 88.7, 700.25}) {
    checks.push_back({"exp(" + f64Literal(x) + ")", std::exp(x)});
  }
  for (const double x : {-1000.5, -3.0, -0.5, 0.25, 3.0, 10.5, 1000.75}) {
    checks.push_back({"exp2(" + f64Literal(x) + ")", std::exp2(x)});
  }
  for (const double x :
       {1.0e-300, 1.0e-5, 0.3, 0.999999, 1.000001, 2.0, 2.718281828459045, 16.0, 1.0e10, 1.0e300}) {
    checks.push_back({"log(" + f64Literal(x) + ")", std::log(x)});
    checks.push_back({"log2(" + f64Literal(x) + ")", std::log2(x)});
    checks.push_back({"log10(" + f64Literal(x) + ")", std::log10(x)});
  }
  runAccuracyProgram("math_accuracy_exp_log", checks);
}

TEST_SUITE_END();
