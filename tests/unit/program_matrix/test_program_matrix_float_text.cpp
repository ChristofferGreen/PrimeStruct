#include "program_matrix.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.program_matrix.float_text");

// `String` formats an f64 with `__pstext_format_f64`: the VM answers it with `std::to_chars`, and a Wasm module with
// helper functions of its own (WasmEmitterFloatFormat.cpp). Each case prints the length and a hash of the text of every
// value in ten styles, and the expected output is made here with `std::to_chars`, the library the VM calls.

namespace {

struct Style {
  int style;
  int precision;
};

const std::vector<Style> Styles = {
    {0, 0}, {3, 0}, {1, 0}, {1, 2}, {1, 10}, {1, 100}, {2, 0}, {2, 3}, {2, 15}, {2, 40}};

std::string literalOf(double value) {
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "%.17e", value);
  return std::string(buffer) + "f64";
}

uint64_t splitmix(uint64_t &state) {
  state += 0x9e3779b97f4a7c15ull;
  uint64_t z = state;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

double fromBits(uint64_t bits) {
  double value = 0;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

int32_t foldText(const std::string &text) {
  uint32_t h = 17;
  for (const unsigned char c : text) {
    h = h * 31u + c;
  }
  return static_cast<int32_t>(h);
}

std::string textOf(double value, const Style &style) {
  char buffer[1200];
  std::to_chars_result made{buffer, std::errc::invalid_argument};
  if (style.style == 0) {
    made = std::to_chars(buffer, buffer + sizeof(buffer), value);
  } else if (style.style == 3) {
    made = std::to_chars(buffer, buffer + sizeof(buffer), static_cast<float>(value));
  } else {
    made =
        std::to_chars(buffer,
                      buffer + sizeof(buffer),
                      value,
                      style.style == 1 ? std::chars_format::fixed : std::chars_format::scientific,
                      style.precision);
  }
  return std::string(buffer, made.ptr);
}

// A value is `None` when the program makes it (infinity and not-a-number have no literal).
struct Value {
  std::string expression;
  double value;
};

std::string programFor(const std::vector<Value> &values) {
  std::string body = "import /std/text/*\n\n"
                     "[return<void> effects(io_out)]\nshow([/std/text/String] s) {\n"
                     "  [i32 mut] h{17i32}\n"
                     "  for([i32 mut] i{0i32}, i < s.count(), i++) {\n    h = h * 31i32 + "
                     "convert<i32>(s.byteAt(i))\n  }\n"
                     "  print_line(s.count())\n  print_line(h)\n}\n\n"
                     "[return<void> effects(heap_alloc, io_out)]\nformat_all([f64] value) {\n"
                     "  for([i32 mut] si{0i32}, si < " +
                     std::to_string(Styles.size()) +
                     "i32, si++) {\n    [i32 mut] style{0i32}\n    [i32 mut] precision{0i32}\n";
  for (size_t i = 0; i < Styles.size(); ++i) {
    body += "    if(si == " + std::to_string(i) +
            "i32) {\n      style = " + std::to_string(Styles[i].style) +
            "i32\n      precision = " + std::to_string(Styles[i].precision) + "i32\n    }\n";
  }
  body += "    [String mut] made{stringWithCapacity(0i32)}\n    made.appendF64Style(value, style, "
          "precision)\n    show(made)\n  }\n}\n\n"
          "[return<int> effects(heap_alloc, io_out)]\nmain() {\n  [f64 mut] zero{0.0f64}\n";
  for (const Value &value : values) {
    body += "  format_all(" + value.expression + ")\n";
  }
  return body + "  return(0i32)\n}\n";
}

std::string expectedFor(const std::vector<Value> &values) {
  std::string out;
  for (const Value &value : values) {
    for (const Style &style : Styles) {
      const std::string text = textOf(value.value, style);
      out += std::to_string(text.size()) + "\n" + std::to_string(foldText(text)) + "\n";
    }
  }
  return out;
}

Value literal(double value) {
  return Value{literalOf(value), value};
}

void runFloatCase(const char *name, const std::vector<Value> &values) {
  program_matrix::ProgramCase program;
  program.name = name;
  // The native backends have no float text yet.
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2", "wasm-wasi"};
  program.source = programFor(values);
  program.exitCode = 0;
  program.stdoutText = expectedFor(values);
  program_matrix::runProgramMatrix(program);
}

} // namespace

TEST_CASE("float text of edge values matches std::to_chars on every backend") {
  std::vector<Value> values;
  const std::vector<double> edges = {0.0,
                                     1.0,
                                     0.1,
                                     0.5,
                                     1.5,
                                     2.5,
                                     0.125,
                                     0.375,
                                     9.5,
                                     99.5,
                                     0.05,
                                     0.25,
                                     0.3,
                                     9.9999999,
                                     999.9999,
                                     0.9999,
                                     0.99999,
                                     1e-5,
                                     1e-4,
                                     0.0001,
                                     0.00001234,
                                     1e15,
                                     1e16,
                                     1e17,
                                     1e21,
                                     1e22,
                                     1e23,
                                     9007199254740992.0,
                                     123456789012345678.0,
                                     16777216.0,
                                     16777217.0,
                                     33554432.0,
                                     1180591620717411303424.0,
                                     1.2345678901234568e20,
                                     123456789.125,
                                     3.4028234663852886e38,
                                     1.17549435e-38,
                                     1.401298464324817e-45,
                                     5e-324,
                                     4.9406564584124654e-324,
                                     2.2250738585072014e-308,
                                     2.225073858507201e-308,
                                     1.7976931348623157e308,
                                     2.0e-323,
                                     1.5e-323,
                                     100.0,
                                     1000000.0,
                                     12345.678,
                                     0.000123,
                                     5.0e-5,
                                     4294967296.0,
                                     18446744073709551616.0,
                                     1e100,
                                     1e-100,
                                     2.5e-5,
                                     7.0e22,
                                     8.41e21};
  for (const double value : edges) {
    values.push_back(literal(value));
    values.push_back(literal(-value));
  }
  values.push_back(Value{"-0.0f64", -0.0});
  values.push_back(Value{"1.0f64 / zero", std::numeric_limits<double>::infinity()});
  values.push_back(Value{"-1.0f64 / zero", -std::numeric_limits<double>::infinity()});
  runFloatCase("float_text_edge_values", values);
}

TEST_CASE("float text of random bit patterns matches std::to_chars on every backend") {
  std::vector<Value> values;
  uint64_t state = 0x5eed1234ull;
  while (values.size() < 90) {
    const double value = fromBits(splitmix(state));
    if (std::isfinite(value)) {
      values.push_back(literal(value));
    }
  }
  runFloatCase("float_text_random_bits", values);
}

TEST_CASE("float text of short decimals and ties matches std::to_chars on every backend") {
  std::vector<Value> values;
  uint64_t state = 0xdec1ull;
  for (int i = 0; i < 60; ++i) {
    const int64_t digits = static_cast<int64_t>(splitmix(state) % 100000000ull);
    const int exponent = static_cast<int>(splitmix(state) % 41) - 20;
    values.push_back(literal(static_cast<double>(digits) * std::pow(10.0, exponent)));
  }
  for (int i = 0; i < 40; ++i) {
    // exactly representable halves and quarters: ties of the fixed and scientific styles
    values.push_back(literal(static_cast<double>(splitmix(state) % 4000) / 8.0));
  }
  runFloatCase("float_text_decimals_and_ties", values);
}

TEST_SUITE_END();
