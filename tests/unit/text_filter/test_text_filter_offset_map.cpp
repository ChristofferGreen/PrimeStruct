#include "primec/frontend/Lexer.h"
#include "primec/frontend/TokenTree.h"
#include "primec/support/TextFilterPipeline.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.text_filters.offset_map");

// TokenTree Span tracking: every token produced by TextFilterPipeline carries a Span
// (`unitId`, `start`, `end`, `expandedFrom`) linking rewritten nodes directly back to the
// user's original source bytes without a second pass or offset map.

namespace {

bool lineAndColumnOf(const std::string &text, const std::string &needle, int &line, int &column) {
  const std::size_t found = text.find(needle);
  if (found == std::string::npos) {
    return false;
  }
  line = 1 + static_cast<int>(
                 std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(found), '\n'));
  std::size_t lineStart = 0;
  if (found > 0) {
    const std::size_t newline = text.rfind('\n', found - 1);
    lineStart = newline == std::string::npos ? 0 : newline + 1;
  }
  column = static_cast<int>(found - lineStart) + 1;
  return true;
}

void checkTokenSpansValid(const std::string &source,
                          const primec::TokenTree &tree,
                          std::uint32_t expectedUnitId = 0) {
  const std::vector<primec::Token> tokens = primec::flattenTokenTree(tree);
  std::uint32_t previousCopiedEnd = 0;
  for (const primec::Token &tok : tokens) {
    if (tok.kind == primec::TokenKind::End) {
      continue;
    }
    CHECK(tok.span.unitId == expectedUnitId);
    CHECK(tok.span.end <= source.size());
    CHECK(tok.span.start <= tok.span.end);
    if (tok.span.expandedFrom != 0 || tok.implicitSuffix) {
      continue;
    }
    REQUIRE_MESSAGE(source.substr(tok.span.start, tok.span.end - tok.span.start) == tok.text,
                    "token text mismatch for `" << tok.text << "` at " << tok.span.start << ".."
                                                << tok.span.end);
    REQUIRE_MESSAGE(tok.span.start >= previousCopiedEnd,
                    "out-of-order span at " << tok.span.start << " after " << previousCopiedEnd);
    previousCopiedEnd = tok.span.end;
  }
}

std::string readFile(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

std::filesystem::path repoRoot() {
  const auto cwd = std::filesystem::current_path();
  const auto marker = std::filesystem::path("stdlib") / "std" / "collections" / "map.prime";
  if (std::filesystem::exists(cwd / marker)) {
    return cwd;
  }
  return cwd.parent_path();
}

} // namespace

TEST_CASE("text without rewrites preserves every token span verbatim") {
  const std::string source = "main() {\n  [i32] a{1i32}\n  return(a)\n}\n";
  primec::TokenTree tree;
  std::string error;
  REQUIRE(primec::TextFilterPipeline().applyToTokenTree(source, tree, error));
  CHECK(error.empty());
  CHECK(primec::formatTokenTree(tree, source) == source);
  checkTokenSpansValid(source, tree);
}

TEST_CASE("an operand of a rewritten operator retains its user line column and span") {
  const std::string source =
      "[return<int>]\nmain() {\n  [i32] b{a + 2i32 * nope}\n  return(b)\n}\n";
  primec::TokenTree tree;
  std::string error;
  REQUIRE(primec::TextFilterPipeline().applyToTokenTree(source, tree, error));
  CHECK(error.empty());

  const std::string formatted = primec::formatTokenTree(tree, source);
  CHECK(formatted.find("plus(a, multiply(2i32, nope))") != std::string::npos);

  int expectedLine = 0;
  int expectedColumn = 0;
  REQUIRE(lineAndColumnOf(source, "nope", expectedLine, expectedColumn));
  const std::size_t expectedStart = source.find("nope");

  const std::vector<primec::Token> flat = primec::flattenTokenTree(tree);
  auto nopeIt = std::find_if(
      flat.begin(), flat.end(), [](const primec::Token &tok) { return tok.text == "nope"; });
  REQUIRE(nopeIt != flat.end());
  CHECK(nopeIt->line == expectedLine);
  CHECK(nopeIt->column == expectedColumn);
  CHECK(nopeIt->span.start == expectedStart);
  CHECK(nopeIt->span.end == expectedStart + 4);
  CHECK(nopeIt->span.expandedFrom == 0);
}

TEST_CASE("tokens after a rewritten span on the same line keep their user spans") {
  const std::string source = "main() {\n  call(a * 2i32, tail)\n}\n";
  primec::TokenTree tree;
  std::string error;
  REQUIRE(primec::TextFilterPipeline().applyToTokenTree(source, tree, error));

  int expectedLine = 0;
  int expectedColumn = 0;
  REQUIRE(lineAndColumnOf(source, "tail", expectedLine, expectedColumn));
  const std::size_t expectedStart = source.find("tail");

  const std::vector<primec::Token> flat = primec::flattenTokenTree(tree);
  auto tailIt = std::find_if(
      flat.begin(), flat.end(), [](const primec::Token &tok) { return tok.text == "tail"; });
  REQUIRE(tailIt != flat.end());
  CHECK(tailIt->line == expectedLine);
  CHECK(tailIt->column == expectedColumn);
  CHECK(tailIt->span.start == expectedStart);
  CHECK(tailIt->span.end == expectedStart + 4);
  CHECK(tailIt->span.expandedFrom == 0);
}

TEST_CASE("synthesized call tokens mark expandedFrom and inherit expression position") {
  const std::string source = "main() {\n  x{a + b}\n}\n";
  primec::TokenTree tree;
  std::string error;
  REQUIRE(primec::TextFilterPipeline().applyToTokenTree(source, tree, error));

  int operandLine = 0;
  int operandColumn = 0;
  REQUIRE(lineAndColumnOf(source, "a + b", operandLine, operandColumn));
  const std::size_t exprStart = source.find("a + b");

  const std::vector<primec::Token> flat = primec::flattenTokenTree(tree);
  auto plusIt = std::find_if(
      flat.begin(), flat.end(), [](const primec::Token &tok) { return tok.text == "plus"; });
  REQUIRE(plusIt != flat.end());
  CHECK(plusIt->line == operandLine);
  CHECK(plusIt->column == operandColumn);
  CHECK(plusIt->span.start == exprStart);
  CHECK(plusIt->span.end == exprStart);
  CHECK(plusIt->span.expandedFrom != 0);
}

TEST_CASE("applyTokenTree propagates custom source unitId across rewrites") {
  const std::string source = "main() {\n  return(1i32 + 2i32)\n}\n";
  primec::Lexer lexer(source);
  const std::vector<primec::Token> rawTokens =
      lexer.tokenize(primec::LexerOptions{.includeComments = true, .unitId = 42});
  primec::TokenTree rawTree;
  std::string error;
  REQUIRE(primec::buildTokenTree(rawTokens, rawTree, error));

  primec::TokenTree transformed;
  REQUIRE(primec::TextFilterPipeline().applyTokenTree(rawTree, transformed, error));
  checkTokenSpansValid(source, transformed, 42);
}

TEST_CASE("every rewrite keeps valid spans matching formatted apply output") {
  const std::vector<std::string> sources = {
      "main() {\n  [i32] v{-x + !flag}\n  y = &z\n  w = *p\n  i++\n  j--\n}\n",
      "main() {\n  [i32] v{values[i + 1] * 3}\n  total = total + rows[0][k]\n}\n",
      "main() {\n  [vector<i32>] v{vector<i32>{1, 2, 3}}\n  [array<i32>] a{array<i32>[4, 5]}\n}\n",
      "main() {\n  print_line(\"text\")\n  [string] s{\"abc\"}\n  [i32] n{1_234}\n}\n",
      "main() {\n  [f32] f{1.5f * 2.0f}\n  [i32] h{0x2A + 7}\n  r = a < b && c >= d || !e\n}\n",
      "[struct]\nBox() {\n  [i32] base{1 + 2}\n}\n\nmain() {\n  [Box] b{Box{[base] 3 * 4}}\n  "
      "return(b.base - -1)\n}\n",
      "main() {\n  [i32] v{pick(x) { a = 1 + 2\n b = 3 * 4 }}\n}\n",
      "// a + b in a comment\nmain() {\n  /* c * d */\n  x = a / b\n  y = f(a + g(b * c), -d)\n}\n",
      "import /std/math/*\n\n[return<int>]\nmain() {\n  [i32] k{max(1 + 2, 3)}\n  return(k)\n}\n",
  };
  for (const std::string &source : sources) {
    INFO(source);
    primec::TokenTree tree;
    std::string treeError;
    REQUIRE(primec::TextFilterPipeline().applyToTokenTree(source, tree, treeError));
    CHECK(treeError.empty());
    checkTokenSpansValid(source, tree);
    std::string plain;
    std::string plainError;
    CHECK(primec::TextFilterPipeline().apply(source, plain, plainError));
    CHECK(plain == primec::formatTokenTree(tree, source));
  }
}

TEST_CASE("token tree spans and formatting stay valid across repository sources") {
  const std::filesystem::path root = repoRoot();
  REQUIRE(std::filesystem::exists(root / "stdlib"));
  std::vector<std::filesystem::path> files;
  for (const char *directory : {"stdlib", "examples"}) {
    for (const auto &entry : std::filesystem::recursive_directory_iterator(root / directory)) {
      if (entry.is_regular_file() && entry.path().extension() == ".prime") {
        files.push_back(entry.path());
      }
    }
  }
  std::sort(files.begin(), files.end());
  REQUIRE(files.size() > 50);
  for (const std::filesystem::path &file : files) {
    const std::string source = readFile(file);
    std::string plain;
    std::string error;
    const bool plainOk = primec::TextFilterPipeline().apply(source, plain, error);
    primec::TokenTree tree;
    std::string treeError;
    const bool treeOk = primec::TextFilterPipeline().applyToTokenTree(source, tree, treeError);
    INFO(file.string());
    REQUIRE(plainOk == treeOk);
    if (!plainOk) {
      continue;
    }
    REQUIRE(plain == primec::formatTokenTree(tree, source));
    checkTokenSpansValid(source, tree);
  }
}

TEST_SUITE_END();
