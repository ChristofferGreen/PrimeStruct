#include "RaiseLintTestSupport.h"

#include "primec/pipeline/SourceFormatter.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.format_cli");

// `primec --format` (docs/CodeExamples.md, Formatter): the canonical layout of a source file, checked against the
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

TEST_CASE("--format refuses a file that has a comment and names its position") {
  const std::string source = "// Adds.\n[return<int>]\nmain() {\n  return(1)\n}\n";
  const std::string path = writeSource("format/comment.prime", source);
  const RunResult run = runCommand("./primec --format --write '" + path + "'");
  CHECK(run.exitCode == 2);
  CHECK(run.out.empty());
  CHECK(has(run.err, "comment"));
  CHECK(has(run.err, "comment.prime:1:1"));
  CHECK(readFile(path) == source);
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

TEST_CASE("the formatter names a comment or an unlexable file") {
  const SourceFormatResult comment = primec::formatSourceText("a() {\n  /* x */\n}\n");
  CHECK_FALSE(comment.error.empty());
  CHECK(comment.line == 2);
  const SourceFormatResult invalid = primec::formatSourceText("a() {\n  \"unterminated\n}\n");
  CHECK_FALSE(invalid.error.empty());
}

TEST_CASE("the formatter is idempotent over the example files that docs/CodeExamples.md names") {
  std::vector<std::filesystem::path> files;
  for (const std::filesystem::path &directory : {repoRoot() / "examples" / "2.Inference",
                                                 repoRoot() / "examples" / "4.Transforms",
                                                 repoRoot() / "examples" / "apps" / "todo_web",
                                                 repoRoot() / "examples" / "apps" / "hello_button",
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
    if (!once.error.empty()) {
      // A file with a comment is refused, which is the documented behavior.
      CHECK(has(once.error, "comment"));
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
    CHECK((run.exitCode == 0 || has(run.err, "comment")));
  }
}

TEST_SUITE_END();
