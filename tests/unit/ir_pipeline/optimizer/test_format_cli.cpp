#include "RaiseLintTestSupport.h"

#include "primec/pipeline/SourceFormatter.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.format_cli");

// `primec --format` (docs/guides/CodeExamples.md, Formatter): the canonical layout of a source file, checked against the
// canonical form of the program before anything is printed or written. The tests run the primec binary from the build
// directory.

namespace {

using primec::SourceFormatResult;
using raise_lint_test::has;
using raise_lint_test::readFile;
using raise_lint_test::runCommand;
using raise_lint_test::RunResult;
using raise_lint_test::writeSource;

std::filesystem::path repoRoot() {
  return std::filesystem::current_path().parent_path();
}

// A program in an untidy layout: uneven indentation, spaces inside brackets and before commas, a call with a space
// before its parenthesis, operators without spaces, several blank lines and two definitions with none between them.
const char *const MessySource = "[return<int> effects(none)]\n"
                                "add_all( [int] a ,[int] b )   {\n"
                                "      [int] total{a+b}\n"
                                "\n\n\n"
                                "   return( total * 2 )\n"
                                "}\n"
                                "[return<int>]\n"
                                "main ( ) {\n"
                                "return(add_all( 1,2 ))\n"
                                "}\n";

const char *const TidySource = "[return<int> effects(none)]\n"
                               "add_all([int] a, [int] b) {\n"
                               "  [int] total{a + b}\n"
                               "\n"
                               "  return(total * 2)\n"
                               "}\n"
                               "\n"
                               "[return<int>]\n"
                               "main() {\n"
                               "  return(add_all(1, 2))\n"
                               "}\n";

// The `"hash"` entries of an outline: the canonical-form hashes of every definition, which do not depend on layout.
std::string hashesOf(const std::string &path) {
  const RunResult run = runCommand("./primec --emit=outline '" + path + "'");
  std::string hashes;
  size_t at = 0;
  while ((at = run.out.find("\"hash\": ", at)) != std::string::npos) {
    const size_t end = run.out.find('\n', at);
    hashes += run.out.substr(at, end - at) + "\n";
    at = end;
  }
  return hashes;
}

} // namespace

TEST_CASE("--format prints the canonical layout of an untidy file and leaves the file alone") {
  const std::string path = writeSource("format/messy.prime", MessySource);
  const RunResult run = runCommand("./primec --format '" + path + "'");
  CHECK(run.exitCode == 0);
  CHECK(run.out == TidySource);
  CHECK(readFile(path) == MessySource);
}

TEST_CASE("--format --write rewrites the file, keeps its canonical hashes and is idempotent") {
  const std::string path = writeSource("format/write.prime", MessySource);
  const std::string before = hashesOf(path);
  REQUIRE_FALSE(before.empty());
  const RunResult written = runCommand("./primec --format --write '" + path + "'");
  CHECK(written.exitCode == 0);
  CHECK(written.out.empty());
  CHECK(readFile(path) == TidySource);
  CHECK(hashesOf(path) == before);
  const RunResult again = runCommand("./primec --format '" + path + "'");
  CHECK(again.exitCode == 0);
  CHECK(again.out == TidySource);
}

TEST_CASE("--format of source that does not compile is a diagnostic and writes nothing") {
  const std::string source = "[return<int>]\nmain() {\n  return(undefined_name(1))\n}\n";
  const std::string path = writeSource("format/invalid.prime", source);
  const RunResult run = runCommand("./primec --format --write '" + path + "'");
  CHECK(run.exitCode == 2);
  CHECK(run.out.empty());
  CHECK_FALSE(run.err.empty());
  CHECK(readFile(path) == source);
}

TEST_CASE("--format keeps comments in place, preserves canonical hashes and is idempotent") {
  const std::string source = "// File header.\n"
                             "\n"
                             "// Adds.\n"
                             "[return<int>]\n"
                             "add( [int] a ,[int] b ) {\n"
                             "  // body comment\n"
                             "  return( a+b ) // sum\n"
                             "} // end add\n"
                             "/* Next item. */\n"
                             "[return<int>]\n"
                             "main ( ) {\n"
                             "  return( add(/* first */ 1 , /* second */ 2 ) )\n"
                             "}\n";
  const std::string expected = "// File header.\n"
                               "\n"
                               "// Adds.\n"
                               "[return<int>]\n"
                               "add([int] a, [int] b) {\n"
                               "  // body comment\n"
                               "  return(a + b) // sum\n"
                               "} // end add\n"
                               "\n"
                               "/* Next item. */\n"
                               "[return<int>]\n"
                               "main() {\n"
                               "  return(add(/* first */ 1, /* second */ 2))\n"
                               "}\n";
  const std::string path = writeSource("format/comment.prime", source);
  const std::string before = hashesOf(path);
  REQUIRE_FALSE(before.empty());
  const RunResult run = runCommand("./primec --format --write '" + path + "'");
  CHECK(run.exitCode == 0);
  CHECK(run.out.empty());
  CHECK(readFile(path) == expected);
  CHECK(hashesOf(path) == before);
  const RunResult again = runCommand("./primec --format '" + path + "'");
  CHECK(again.exitCode == 0);
  CHECK(again.out == expected);
}

TEST_CASE("the formatter spaces binary operators, keeps unary ones and breaks no string") {
  const SourceFormatResult result = primec::formatSourceText(
      "f(){\n[int] a{x*2+y/3-z}\n[int] b{-x}\n[string] s{\"a  *  b\"}\nreturn(a)\n}\n");
  REQUIRE(result.error.empty());
  CHECK(result.text ==
        "f() {\n  [int] a{x * 2 + y / 3 - z}\n  [int] b{-x}\n  [string] s{\"a  *  b\"}\n"
        "  return(a)\n}\n");
}

TEST_CASE(
    "the formatter keeps one blank line between definitions and never more than one anywhere") {
  const SourceFormatResult result =
      primec::formatSourceText("a() {\n}\nb() {\n\n\n\n  return(1)\n}\n\n\n\nc() {\n}\n");
  REQUIRE(result.error.empty());
  CHECK(result.text == "a() {\n}\n\nb() {\n\n  return(1)\n}\n\nc() {\n}\n");
}

TEST_CASE("the formatter keeps comments in functions, structs, and match arms and reports "
          "unlexable files") {
  const std::string source = "// Leading doc.\n"
                             "\n"
                             "[struct]\n"
                             "Pair {\n"
                             "  // first field\n"
                             "  [int] a // trailing field\n"
                             "  /* standalone block */\n"
                             "  [int] b\n"
                             "}\n"
                             "[return<int>]\n"
                             "pick([int] n) {\n"
                             "  return(match(n,\n"
                             "    // arm zero\n"
                             "    0, /* zero */ 1,\n"
                             "    // default arm\n"
                             "    2 // fallback\n"
                             "  ))\n"
                             "  // before closing brace\n"
                             "}\n";
  const SourceFormatResult once = primec::formatSourceText(source);
  REQUIRE(once.error.empty());
  CHECK(once.text == "// Leading doc.\n"
                     "\n"
                     "[struct]\n"
                     "Pair {\n"
                     "  // first field\n"
                     "  [int] a // trailing field\n"
                     "  /* standalone block */\n"
                     "  [int] b\n"
                     "}\n"
                     "\n"
                     "[return<int>]\n"
                     "pick([int] n) {\n"
                     "  return(match(n,\n"
                     "      // arm zero\n"
                     "      0, /* zero */ 1,\n"
                     "      // default arm\n"
                     "      2 // fallback\n"
                     "    ))\n"
                     "  // before closing brace\n"
                     "}\n");
  const SourceFormatResult twice = primec::formatSourceText(once.text);
  REQUIRE(twice.error.empty());
  CHECK(twice.text == once.text);
  const SourceFormatResult invalid = primec::formatSourceText("a() {\n  \"unterminated\n}\n");
  CHECK_FALSE(invalid.error.empty());
}

TEST_CASE(
    "the formatter is idempotent over the example files that docs/guides/CodeExamples.md names") {
  std::vector<std::filesystem::path> files;
  for (const std::filesystem::path &directory : {repoRoot() / "examples" / "2.Inference",
                                                 repoRoot() / "examples" / "4.Transforms",
                                                 repoRoot() / "apps" / "todo_web",
                                                 repoRoot() / "apps" / "hello_button",
                                                 repoRoot() / "examples" / "native_ui"}) {
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
      if (entry.path().extension() == ".prime") {
        files.push_back(entry.path());
      }
    }
  }
  std::sort(files.begin(), files.end());
  REQUIRE_FALSE(files.empty());
  int formatted = 0;
  for (const std::filesystem::path &file : files) {
    INFO(file.string());
    const std::string text = readFile(file);
    const SourceFormatResult once = primec::formatSourceText(text);
    CHECK(once.error.empty());
    if (!once.error.empty()) {
      continue;
    }
    ++formatted;
    const SourceFormatResult twice = primec::formatSourceText(once.text);
    CHECK(twice.error.empty());
    CHECK(twice.text == once.text);
  }
  CHECK(formatted > 0);
}

TEST_CASE("--format of a documented example keeps its canonical form") {
  // The command compiles the program with the formatted text and refuses when the canonical form differs, so a
  // zero status is the hash check.
  for (const char *name :
       {"2.Inference/generic_identity.prime", "2.Inference/infer_method_call.prime"}) {
    INFO(name);
    const RunResult run =
        runCommand("./primec --format '" + (repoRoot() / "examples" / name).string() + "'");
    CHECK(run.exitCode == 0);
  }
}

namespace {

// The text as a JSON string body: what `--emit-diagnostics` writes for a fix replacement.
std::string jsonEscaped(const std::string &text) {
  std::string out;
  for (const char c : text) {
    if (c == '\n') {
      out += "\\n";
    } else if (c == '"') {
      out += "\\\"";
    } else {
      out += c;
    }
  }
  return out;
}

size_t countOf(const std::string &text, const std::string &needle) {
  size_t count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) {
    ++count;
  }
  return count;
}

} // namespace

TEST_CASE("--lint=format reports an untidy file once, with the formatted text as the fix") {
  const std::string path = writeSource("format/lint_messy.prime", MessySource);
  const RunResult run = runCommand("./primec --lint=format --emit-diagnostics '" + path + "'");
  CHECK(run.exitCode == 0);
  CHECK(run.out.empty());
  CHECK(countOf(run.err, "\"code\":\"PSL0005\"") == 1);
  CHECK(has(run.err, "\"severity\":\"warning\""));
  CHECK(has(run.err, "\"replacement\":\"" + jsonEscaped(TidySource) + "\""));
  CHECK(has(run.err, "\"line\":1,\"column\":1"));
  CHECK(readFile(path) == MessySource);
  const RunResult text = runCommand("./primec --lint=format '" + path + "'");
  CHECK(text.exitCode == 0);
  CHECK(has(text.err, "lint_messy.prime:1:1: warning"));
  CHECK(has(text.err, "[PSL0005]"));
}

TEST_CASE("--lint=format reports nothing for a formatted file or without the flag, and reports "
          "an untidy file with comments") {
  const std::string tidy = writeSource("format/lint_tidy.prime", TidySource);
  const RunResult tidyRun = runCommand("./primec --lint=format --emit-diagnostics '" + tidy + "'");
  CHECK(tidyRun.exitCode == 0);
  CHECK_FALSE(has(tidyRun.err, "PSL0005"));
  const std::string commented = writeSource("format/lint_comment.prime",
                                            "// Adds.\n[return<int>]\nmain( ) {\nreturn(1)\n}\n");
  const RunResult commentRun =
      runCommand("./primec --lint=format --emit-diagnostics '" + commented + "'");
  CHECK(commentRun.exitCode == 0);
  CHECK(countOf(commentRun.err, "\"code\":\"PSL0005\"") == 1);
  CHECK(has(commentRun.err,
            "\"replacement\":\"" +
                jsonEscaped("// Adds.\n[return<int>]\nmain() {\n  return(1)\n}\n") + "\""));
  // The raise lint alone does not report layout.
  const std::string messy = writeSource("format/lint_raise_only.prime", MessySource);
  const RunResult raise = runCommand("./primec --lint=raise --emit-diagnostics '" + messy + "'");
  CHECK_FALSE(has(raise.err, "PSL0005"));
}

TEST_CASE("--format --lint=raise applies raise-lint fixes and canonical layout together") {
  const std::string source = "// Returns a value.\n"
                             "[return<int>]\n"
                             "main ( ) {\n"
                             "return( 1i32+2i32 )\n"
                             "}\n";
  const std::string expected = "// Returns a value.\n"
                               "[return<int>]\n"
                               "main() {\n"
                               "  return(1 + 2)\n"
                               "}\n";
  const std::string path = writeSource("format/combined_raise.prime", source);
  const std::string before = hashesOf(path);
  REQUIRE_FALSE(before.empty());
  const RunResult printed = runCommand("./primec --format --lint=raise '" + path + "'");
  CHECK(printed.exitCode == 0);
  CHECK(printed.out == expected);
  CHECK(readFile(path) == source);
  const RunResult written = runCommand("./primec --format --lint=raise --write '" + path + "'");
  CHECK(written.exitCode == 0);
  CHECK(written.out.empty());
  CHECK(readFile(path) == expected);
  CHECK(hashesOf(path) == before);
  const RunResult again = runCommand("./primec --format --lint=raise '" + path + "'");
  CHECK(again.exitCode == 0);
  CHECK(again.out == expected);
}

TEST_CASE("--lint=format of source that does not compile is a diagnostic") {
  const std::string path = writeSource(
      "format/lint_invalid.prime", "[return<int>]\nmain( ) {\n  return(undefined_name(1))\n}\n");
  const RunResult run = runCommand("./primec --lint=format '" + path + "'");
  CHECK(run.exitCode == 2);
  CHECK_FALSE(has(run.err, "PSL0005"));
}

TEST_SUITE_END();
