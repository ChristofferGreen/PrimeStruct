#include "primec/testing/TextFilterHelpers.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/TokenTree.h"
#include "primec/support/TextFilterPipeline.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

TEST_SUITE_BEGIN("primestruct.text_filters.helpers");

namespace {

primec::TokenTree parseSourceTree(const std::string &source, bool tolerateUnclosed = true) {
  primec::Lexer lexer(source);
  const std::vector<primec::Token> tokens =
      lexer.tokenize(primec::LexerOptions{.includeComments = true});
  primec::TokenTree tree;
  std::string error;
  REQUIRE(primec::buildTokenTree(
      tokens, tree, error, primec::TokenTreeBuildOptions{.tolerateUnclosed = tolerateUnclosed}));
  CHECK(error.empty());
  return tree;
}

} // namespace

TEST_CASE("token adjacency checks span offsets and column fallback") {
  using namespace primec::text_filter;
  primec::Token left;
  left.kind = primec::TokenKind::Identifier;
  left.text = "foo";
  left.line = 1;
  left.column = 1;
  left.span = primec::Span{0, 0, 3, 0};

  primec::Token right = left;
  right.text = "bar";
  right.column = 4;
  right.span = primec::Span{0, 3, 6, 0};
  CHECK(tokensAdjacent(left, right));

  right.span = primec::Span{0, 4, 7, 0};
  right.column = 5;
  CHECK_FALSE(tokensAdjacent(left, right));

  right.span = primec::Span{1, 3, 6, 0};
  CHECK_FALSE(tokensAdjacent(left, right));

  // Synthetic/spanless fallback uses line and column widths.
  primec::Token spanlessLeft;
  spanlessLeft.text = "ab";
  spanlessLeft.line = 2;
  spanlessLeft.column = 3;
  primec::Token spanlessRight;
  spanlessRight.text = "cd";
  spanlessRight.line = 2;
  spanlessRight.column = 5;
  CHECK(tokensAdjacent(spanlessLeft, spanlessRight));
  spanlessRight.line = 3;
  CHECK_FALSE(tokensAdjacent(spanlessLeft, spanlessRight));
}

TEST_CASE("token tree groups balanced delimiters and keeps angles as leaves") {
  const std::string source = "fn<T>([i32] a) { return(a < b && array<i32>[1, 2]) }\n";
  primec::Lexer lexer(source);
  const std::vector<primec::Token> rawTokens =
      lexer.tokenize(primec::LexerOptions{.includeComments = true});
  primec::TokenTree tree = parseSourceTree(source);

  REQUIRE(tree.nodes.size() == 6);
  CHECK(tree.nodes[0].isLeaf());
  CHECK(tree.nodes[1].isLeaf());
  CHECK(tree.nodes[1].token.kind == primec::TokenKind::LAngle);
  CHECK(tree.nodes[2].isLeaf());
  CHECK(tree.nodes[3].isLeaf());
  CHECK(tree.nodes[3].token.kind == primec::TokenKind::RAngle);
  CHECK(tree.nodes[4].isGroup(primec::TokenDelimiterKind::Paren));
  CHECK(tree.nodes[5].isGroup(primec::TokenDelimiterKind::Brace));

  const std::vector<primec::Token> flattened = primec::flattenTokenTree(tree);
  REQUIRE(flattened.size() == rawTokens.size());
  for (std::size_t i = 0; i < rawTokens.size(); ++i) {
    CHECK(flattened[i].kind == rawTokens[i].kind);
    CHECK(flattened[i].text == rawTokens[i].text);
    if (flattened[i].kind != primec::TokenKind::End) {
      CHECK(flattened[i].span.start == rawTokens[i].span.start);
      CHECK(flattened[i].span.end == rawTokens[i].span.end);
    }
  }

  // Flattening for the parser drops comment leaves and keeps the rest in order.
  const primec::TokenTree commentTree = parseSourceTree("a /* note */ (b) // tail\n");
  const std::vector<primec::Token> withoutComments =
      primec::flattenTokenTree(commentTree, /*includeComments=*/false);
  REQUIRE(withoutComments.size() == 5);
  CHECK(withoutComments[0].text == "a");
  CHECK(withoutComments[1].kind == primec::TokenKind::LParen);
  CHECK(withoutComments[2].text == "b");
  CHECK(withoutComments[3].kind == primec::TokenKind::RParen);
  CHECK(withoutComments[4].kind == primec::TokenKind::End);

  // A group's delimiter tokens are owned per node: copies are deep, leaves read empty delimiters, and a
  // group shell keeps the delimiters without the children.
  const primec::TokenTreeNode &paren = tree.nodes[4];
  primec::TokenTreeNode parenCopy = paren;
  parenCopy.openToken().text = "changed";
  CHECK(paren.openToken().text == "(");
  CHECK(parenCopy.closeToken().text == ")");
  CHECK(parenCopy.children.size() == paren.children.size());
  CHECK(tree.nodes[0].openToken().text.empty());
  const primec::TokenTreeNode shell = primec::copyGroupShell(paren);
  CHECK(shell.isGroup(primec::TokenDelimiterKind::Paren));
  CHECK(shell.children.empty());
  CHECK(shell.openToken().text == "(");
  CHECK(shell.closeToken().text == ")");
}

TEST_CASE("token tree tolerates unbalanced delimiters cleanly") {
  const std::string source = "main( {\n  return(1i32)\n}\n";
  primec::Lexer lexer(source);
  const std::vector<primec::Token> rawTokens =
      lexer.tokenize(primec::LexerOptions{.includeComments = true});

  primec::TokenTree strictTree;
  std::string strictError;
  CHECK_FALSE(primec::buildTokenTree(rawTokens,
                                     strictTree,
                                     strictError,
                                     primec::TokenTreeBuildOptions{.tolerateUnclosed = false}));
  CHECK_FALSE(strictError.empty());

  const primec::TokenTree tolerant = parseSourceTree(source, true);
  REQUIRE(tolerant.nodes.size() == 3);
  CHECK(tolerant.nodes[0].isLeaf());
  CHECK(tolerant.nodes[1].isLeaf());
  CHECK(tolerant.nodes[1].token.kind == primec::TokenKind::LParen);
  CHECK(tolerant.nodes[2].isGroup(primec::TokenDelimiterKind::Brace));
  CHECK(primec::formatTokenTree(tolerant, source) == source);
}

TEST_CASE("template list heuristics inspect token tree nodes") {
  using namespace primec::text_filter;
  {
    const primec::TokenTree tree = parseSourceTree("convert<i32>");
    REQUIRE(tree.nodes.size() == 4);
    std::size_t close = 0;
    CHECK(looksLikeTemplateList(tree.nodes, 1, &close));
    CHECK(close == 3);
    CHECK(looksLikeTemplateListClose(tree.nodes, 3));
  }
  {
    const primec::TokenTree invalid = parseSourceTree("convert<>");
    CHECK_FALSE(looksLikeTemplateList(invalid.nodes, 1));
  }
  {
    const primec::TokenTree notTemplate = parseSourceTree("value>");
    CHECK_FALSE(looksLikeTemplateListClose(notTemplate.nodes, 1));
    CHECK_FALSE(looksLikeTemplateListClose(notTemplate.nodes, 0));
    CHECK_FALSE(looksLikeTemplateListClose(notTemplate.nodes, notTemplate.nodes.size()));
  }
  {
    const primec::TokenTree nested = parseSourceTree("convert<map<i32, array<i32>>>");
    std::size_t close = 0;
    CHECK(looksLikeTemplateList(nested.nodes, 1, &close));
    CHECK(close == nested.nodes.size() - 1);
    CHECK(looksLikeTemplateListClose(nested.nodes, close));
  }
  {
    const primec::TokenTree packed = parseSourceTree("get<Ts[Index], Ts...>()");
    std::size_t close = 0;
    CHECK(looksLikeTemplateList(packed.nodes, 1, &close));
    CHECK(looksLikeTemplateListClose(packed.nodes, close));
  }
  {
    const primec::TokenTree leadingNested = parseSourceTree("convert<<i32>>");
    CHECK_FALSE(looksLikeTemplateList(leadingNested.nodes, 1));
  }
}

TEST_CASE("strip outer paren group removes single wrapping paren node") {
  using namespace primec::text_filter;
  const primec::TokenTree single = parseSourceTree("(a)");
  const auto unwrapped = stripOuterParenGroup(single.nodes);
  REQUIRE(unwrapped.size() == 1);
  CHECK(unwrapped[0].isLeaf());
  CHECK(unwrapped[0].token.text == "a");

  const primec::TokenTree adjacent = parseSourceTree("(a)(b)");
  const auto kept = stripOuterParenGroup(adjacent.nodes);
  REQUIRE(kept.size() == 2);
  CHECK(kept[0].isGroup(primec::TokenDelimiterKind::Paren));
  CHECK(kept[1].isGroup(primec::TokenDelimiterKind::Paren));
}

TEST_CASE("literal suffix helpers update integer and string tokens") {
  using namespace primec::text_filter;
  CHECK(maybeAppendI32("123") == "123i32");
  CHECK(maybeAppendI32("1_234") == "1_234i32");
  CHECK(maybeAppendI32("-7") == "-7i32");
  CHECK(maybeAppendI32("0x2A") == "0x2Ai32");
  CHECK(maybeAppendI32("0X2A") == "0X2Ai32");
  CHECK(maybeAppendI32("0xDE_AD") == "0xDE_ADi32");
  CHECK(maybeAppendI32("0XDE_AD") == "0XDE_ADi32");
  CHECK(maybeAppendI32("-0x2A") == "-0x2Ai32");
  CHECK(maybeAppendI32("-0xDE_AD") == "-0xDE_ADi32");
  CHECK(maybeAppendI32("1__234") == "1__234");
  CHECK(maybeAppendI32("1e+1_000") == "1e+1_000");
  CHECK(maybeAppendI32("0xDE__AD") == "0xDE__AD");
  CHECK(maybeAppendI32("0XDE__AD") == "0XDE__AD");
  CHECK(maybeAppendI32("1,234") == "1,234");
  CHECK(maybeAppendI32("1foo") == "1foo");
  CHECK(maybeAppendI32("-") == "-");
  CHECK(maybeAppendI32("") == "");

  primec::Token tok;
  tok.kind = primec::TokenKind::Number;
  tok.text = "42";
  tok.span = primec::Span{0, 0, 2, 0};
  primec::Token identNext;
  identNext.kind = primec::TokenKind::Identifier;
  identNext.text = "foo";
  identNext.span = primec::Span{0, 2, 5, 0};
  CHECK_FALSE(maybeAppendI32(tok, &identNext));
  CHECK(tok.text == "42");
  CHECK_FALSE(tok.implicitSuffix);

  CHECK(maybeAppendI32(tok, nullptr));
  CHECK(tok.text == "42i32");
  CHECK(tok.implicitSuffix);

  CHECK(maybeAppendUtf8("\"hi\"") == "\"hi\"utf8");
  CHECK(maybeAppendUtf8("\"hi\"ascii") == "\"hi\"ascii");
  CHECK(maybeAppendUtf8("value") == "value");
  CHECK(maybeAppendUtf8("") == "");

  primec::Token strTok;
  strTok.kind = primec::TokenKind::String;
  strTok.text = "'x'";
  CHECK(maybeAppendUtf8(strTok));
  CHECK(strTok.text == "'x'utf8");
}

TEST_CASE("token tree unary logical not and prefix chains") {
  primec::TextFilterPipeline pipeline;
  primec::TokenTree tree;
  std::string error;

  REQUIRE(pipeline.applyToTokenTree(
      "main(){ return(!flag + !!other + !-x + &ptr + *p) }\n", tree, error));
  CHECK(error.empty());
  const std::string formatted = primec::formatTokenTree(tree);
  CHECK(formatted.find("not(flag)") != std::string::npos);
  CHECK(formatted.find("not(not(other))") != std::string::npos);
  CHECK(formatted.find("not(negate(x))") != std::string::npos);
  CHECK(formatted.find("location(ptr)") != std::string::npos);
  CHECK(formatted.find("dereference(p)") != std::string::npos);
}

TEST_CASE("token tree unary operators leave invalid shapes alone") {
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;

  CHECK(pipeline.apply("main(){ return(a!b + ! + & + * + a&&b) }\n", output, error));
  CHECK(output.find("a!b") != std::string::npos);
  CHECK(output.find("and(") != std::string::npos);
  CHECK(output.find("location") == std::string::npos);
  CHECK(output.find("dereference") == std::string::npos);

  CHECK(pipeline.apply("main(){ return(f(!) + g(-)) }\n", output, error));
  CHECK(output.find("f(!)") != std::string::npos);
  CHECK(output.find("g(-)") != std::string::npos);
}

TEST_CASE("token tree unary prefix mutation and postfix mutation") {
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;

  CHECK(pipeline.apply("main(){ ++value value-- (v)++ (v)-- --x[0].f }\n", output, error));
  CHECK(error.empty());
  CHECK(output.find("increment(value)") != std::string::npos);
  CHECK(output.find("decrement(value)") != std::string::npos);
  CHECK(output.find("increment(v)") != std::string::npos);
  CHECK(output.find("decrement(v)") != std::string::npos);
  CHECK(output.find("decrement(x[0].f)") != std::string::npos);

  std::string noTouch;
  CHECK(pipeline.apply("main(){ /*x*/++ a++b /*y*/-- x--y ++ -- }\n", noTouch, error));
  CHECK(noTouch.find("increment") == std::string::npos);
  CHECK(noTouch.find("decrement") == std::string::npos);
}

TEST_CASE("token tree text scoping supports text(...) and semantic(...) groups") {
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters.clear();

  const std::string source = "[semantic(single_type_to_return) text(operators, implicit-i32)]\n"
                             "main() {\n"
                             "  return(1 + 2)\n"
                             "}\n";
  std::string output;
  std::string error;
  REQUIRE(pipeline.apply(source, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("plus(1i32, 2i32)") != std::string::npos);
}

TEST_CASE("token tree pipeline preserves nested isolation inside expressions") {
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters.clear();

  const std::string source =
      "[operators]\n"
      "main() {\n"
      "  x = apply(1i32 + 2i32, []([i32] v){ return(v+3i32) }, 4i32 + 5i32)\n"
      "}\n";
  primec::TokenTree tree;
  std::string error;
  REQUIRE(pipeline.applyToTokenTree(source, tree, error, options));
  CHECK(error.empty());
  const std::string output = primec::formatTokenTree(tree, source);
  CHECK(
      output.find(
          "assign(x, apply(plus(1i32, 2i32), []([i32] v){ return(v+3i32) }, plus(4i32, 5i32)))") !=
      std::string::npos);
}

TEST_CASE("token tree formatter preserves original line numbers on multiline expressions") {
  primec::TextFilterPipeline pipeline;
  const std::string source = "main() {\n"
                             "  [i32] a{1i32 +\n"
                             "          2i32}\n"
                             "  return(a)\n"
                             "}\n";
  std::string output;
  std::string error;
  REQUIRE(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(1i32, \n          2i32)") != std::string::npos);
  // Line count stays identical to original source so line-indexed tooling stays exact.
  const std::size_t sourceLines =
      static_cast<std::size_t>(std::count(source.begin(), source.end(), '\n'));
  const std::size_t outputLines =
      static_cast<std::size_t>(std::count(output.begin(), output.end(), '\n'));
  CHECK(outputLines == sourceLines);
}

TEST_CASE("token tree same-line and cross-line slash division rules") {
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;

  CHECK(pipeline.apply("main(){ return(a /b) }\n", output, error));
  CHECK(output.find("divide(a, b)") != std::string::npos);

  CHECK(pipeline.apply("main(){\n  foo()\n  /bar()\n}\n", output, error));
  CHECK(output.find("divide") == std::string::npos);

  // A split literal's right operand can split again, and follows a rewritten paren group.
  CHECK(pipeline.apply("main(){ return(a -1 -2) }\n", output, error));
  CHECK(output == "main(){ return(minus(minus(a, 1), 2)) }\n");
  CHECK(pipeline.apply("main(){ x = (y + 1) -2 }\n", output, error));
  CHECK(output == "main(){ assign(x, minus(plus(y, 1), 2)) }\n");
  // A failed expression parse keeps the groups it rewrote: `= [e]` has no right operand, so the call
  // and index groups are rewritten once and then kept as they are.
  CHECK(pipeline.apply("main(){ foo(a + b)[c * d] = [e] }\n", output, error));
  CHECK(output == "main(){ foo(plus(a, b))[multiply(c, d)] = [e] }\n");
}

TEST_CASE("token tree pipeline clears transient isolation flags") {
  primec::TextFilterPipeline pipeline;
  primec::TokenTree tree;
  std::string error;
  REQUIRE(pipeline.applyToTokenTree(
      "[operators] main(){ [collections] return(array<i32>[1, 2]) }\n", tree, error));
  std::function<void(const std::vector<primec::TokenTreeNode> &)> verifyClean =
      [&](const std::vector<primec::TokenTreeNode> &nodes) {
        for (const auto &node : nodes) {
          CHECK_FALSE(node.isolated);
          if (node.isGroup()) {
            verifyClean(node.children);
          }
        }
      };
  verifyClean(tree.nodes);

  // Filtering a tree it may take apart gives the same tree as filtering a tree it must keep.
  const primec::TokenTree source =
      parseSourceTree("main(){ [operators] foo(a + b, -c)[i -1] = pick(x){ y = !z } }\n");
  primec::TokenTree fromConst;
  REQUIRE(pipeline.applyTokenTree(source, fromConst, error));
  primec::TokenTree consumed = source;
  primec::TokenTree fromMoved;
  REQUIRE(pipeline.applyTokenTree(std::move(consumed), fromMoved, error));
  const std::vector<primec::Token> constTokens = primec::flattenTokenTree(fromConst);
  const std::vector<primec::Token> movedTokens = primec::flattenTokenTree(fromMoved);
  REQUIRE(constTokens.size() == movedTokens.size());
  for (std::size_t i = 0; i < constTokens.size(); ++i) {
    CHECK(constTokens[i].text == movedTokens[i].text);
    CHECK(constTokens[i].span.start == movedTokens[i].span.start);
  }
  CHECK(primec::formatTokenTree(fromMoved) == primec::formatTokenTree(fromConst));
}

TEST_SUITE_END();
