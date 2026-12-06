#include "primec/frontend/Lexer.h"

#include "third_party/doctest.h"

namespace {
std::vector<primec::Token> lex(const std::string &source) {
  primec::Lexer lexer(source);
  return lexer.tokenize();
}
} // namespace

TEST_SUITE_BEGIN("primestruct.lexer");

TEST_CASE("lexes namespace keyword and identifiers") {
  const auto tokens = lex("namespace demo { }");
  REQUIRE(tokens.size() >= 4);
  CHECK(tokens[0].kind == primec::TokenKind::KeywordNamespace);
  CHECK(tokens[1].kind == primec::TokenKind::Identifier);
  CHECK(tokens[1].text == "demo");
  CHECK(tokens[2].kind == primec::TokenKind::LBrace);
  CHECK(tokens[3].kind == primec::TokenKind::RBrace);
}

TEST_CASE("lexes import keyword") {
  const auto tokens = lex("import std");
  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[0].kind == primec::TokenKind::KeywordImport);
  CHECK(tokens[1].kind == primec::TokenKind::Identifier);
}

TEST_CASE("lexes slash paths as identifiers") {
  const auto tokens = lex("/foo/bar");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::Identifier);
  CHECK(tokens[0].text == "/foo/bar");
}

TEST_CASE("lexes raw string literal suffixes") {
  const auto tokens = lex("\"hello world\"raw_utf8");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::String);
  CHECK(tokens[0].text == "\"hello world\"raw_utf8");
}

TEST_CASE("lexes string literal with underscore suffix") {
  const auto tokens = lex("\"hello\"_custom");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::String);
  CHECK(tokens[0].text == "\"hello\"_custom");
}

TEST_CASE("lexes single-quoted string literals") {
  const auto tokens = lex("'hello world'utf8");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::String);
  CHECK(tokens[0].text == "'hello world'utf8");
}

TEST_CASE("lexes string literals with escapes") {
  const auto tokens = lex("\"hello\\nworld\"");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::String);
  CHECK(tokens[0].text == "\"hello\\nworld\"");
}

TEST_CASE("lexes unterminated string literal as invalid token") {
  const auto tokens = lex("\"hello");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::Invalid);
  CHECK(tokens[0].text.find("unterminated string literal") != std::string::npos);
}

TEST_CASE("lexes numeric literals with suffixes and exponents") {
  const auto tokens = lex("123i32 0x2Ai32 -5i32 9i64 10u64 1.25f 2.5f32 3.0f64 1e-3 1e+3f");
  REQUIRE(tokens.size() >= 10);
  CHECK(tokens[0].text == "123i32");
  CHECK(tokens[1].text == "0x2Ai32");
  CHECK(tokens[2].text == "-5i32");
  CHECK(tokens[3].text == "9i64");
  CHECK(tokens[4].text == "10u64");
  CHECK(tokens[5].text == "1.25f");
  CHECK(tokens[6].text == "2.5f32");
  CHECK(tokens[7].text == "3.0f64");
  CHECK(tokens[8].text == "1e-3");
  CHECK(tokens[9].text == "1e+3f");
}

TEST_CASE("lexes leading dot float literals") {
  const auto tokens = lex(".5f32 -.5f32 .5");
  REQUIRE(tokens.size() >= 3);
  CHECK(tokens[0].kind == primec::TokenKind::Number);
  CHECK(tokens[0].text == ".5f32");
  CHECK(tokens[1].kind == primec::TokenKind::Number);
  CHECK(tokens[1].text == "-.5f32");
  CHECK(tokens[2].kind == primec::TokenKind::Number);
  CHECK(tokens[2].text == ".5");
}

TEST_CASE("lexes numeric literals with underscore separators") {
  const auto tokens = lex("1_000i32 0xAB_CDi32 1_234.5f32 0xFF_FFu64");
  REQUIRE(tokens.size() >= 4);
  CHECK(tokens[0].kind == primec::TokenKind::Number);
  CHECK(tokens[0].text == "1_000i32");
  CHECK(tokens[1].kind == primec::TokenKind::Number);
  CHECK(tokens[1].text == "0xAB_CDi32");
  CHECK(tokens[2].kind == primec::TokenKind::Number);
  CHECK(tokens[2].text == "1_234.5f32");
  CHECK(tokens[3].kind == primec::TokenKind::Number);
  CHECK(tokens[3].text == "0xFF_FFu64");
}

TEST_CASE("a comma between digits is a separator token") {
  const auto tokens = lex("1,2");
  REQUIRE(tokens.size() >= 4);
  CHECK(tokens[0].kind == primec::TokenKind::Number);
  CHECK(tokens[0].text == "1");
  CHECK(tokens[1].kind == primec::TokenKind::Comma);
  CHECK(tokens[2].kind == primec::TokenKind::Number);
  CHECK(tokens[2].text == "2");
}

TEST_CASE("lexes a misplaced digit separator as an invalid token at the underscore") {
  struct Case {
    const char *source;
    int column;
  };
  const Case cases[] = {{"1__0", 2},
                        {"1_", 2},
                        {"1._5", 3},
                        {"1.5_5", 4},
                        {"1_000_", 6},
                        {"0x_FF", 3},
                        {"1_i32", 2},
                        {"0xFF_u64", 5}};
  for (const auto &c : cases) {
    CAPTURE(c.source);
    const auto tokens = lex(c.source);
    REQUIRE(tokens.size() >= 1);
    CHECK(tokens[0].kind == primec::TokenKind::Invalid);
    CHECK(tokens[0].text.find("digit separator '_'") == 0);
    CHECK(tokens[0].line == 1);
    CHECK(tokens[0].column == c.column);
  }
}

TEST_CASE("an underscore before the first digit is an identifier") {
  const auto tokens = lex("_1");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::Identifier);
  CHECK(tokens[0].text == "_1");
}

TEST_CASE("lexes numbers with trailing dot and empty hex") {
  const auto tokens = lex("1. 0x");
  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[0].kind == primec::TokenKind::Number);
  CHECK(tokens[0].text == "1.");
  CHECK(tokens[1].kind == primec::TokenKind::Number);
  CHECK(tokens[1].text == "0x");
}

TEST_CASE("skips comments and tracks lines") {
  const auto tokens = lex("alpha // comment\nbeta");
  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[0].kind == primec::TokenKind::Identifier);
  CHECK(tokens[0].text == "alpha");
  CHECK(tokens[0].line == 1);
  CHECK(tokens[1].kind == primec::TokenKind::Identifier);
  CHECK(tokens[1].text == "beta");
  CHECK(tokens[1].line == 2);
  CHECK(tokens[1].column == 1);
}

TEST_CASE("skips block comments") {
  const auto tokens = lex("alpha /* comment */ beta");
  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[0].text == "alpha");
  CHECK(tokens[1].text == "beta");
  CHECK(tokens[1].line == 1);
}

TEST_CASE("skips block comments with newline") {
  const auto tokens = lex("alpha /* comment\nline */ beta");
  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[1].text == "beta");
  CHECK(tokens[1].line == 2);
}

TEST_CASE("lexes punctuation tokens") {
  const auto tokens = lex("[](){}<>,.=*;");
  REQUIRE(tokens.size() >= 13);
  CHECK(tokens[0].kind == primec::TokenKind::LBracket);
  CHECK(tokens[1].kind == primec::TokenKind::RBracket);
  CHECK(tokens[2].kind == primec::TokenKind::LParen);
  CHECK(tokens[3].kind == primec::TokenKind::RParen);
  CHECK(tokens[4].kind == primec::TokenKind::LBrace);
  CHECK(tokens[5].kind == primec::TokenKind::RBrace);
  CHECK(tokens[6].kind == primec::TokenKind::LAngle);
  CHECK(tokens[7].kind == primec::TokenKind::RAngle);
  CHECK(tokens[8].kind == primec::TokenKind::Comma);
  CHECK(tokens[9].kind == primec::TokenKind::Dot);
  CHECK(tokens[10].kind == primec::TokenKind::Equal);
  CHECK(tokens[11].kind == primec::TokenKind::Star);
  CHECK(tokens[12].kind == primec::TokenKind::Semicolon);
}

TEST_CASE("lexes unknown punctuation as end token") {
  const auto tokens = lex("@");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::Invalid);
}

TEST_CASE("lexes minus as binary or unary minus punctuation") {
  const auto tokens = lex("-");
  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[0].kind == primec::TokenKind::Minus);
  CHECK(tokens[0].text == "-");
}

TEST_CASE("lexes unterminated block comment as invalid token") {
  const auto tokens = lex("/* nope");
  REQUIRE(tokens.size() >= 1);
  CHECK(tokens[0].kind == primec::TokenKind::Invalid);
  CHECK(tokens[0].text.find("unterminated block comment") != std::string::npos);
}

TEST_CASE("stops non-slash identifiers before line and block comments") {
  const auto lineCommentTokens = lex("foo//comment\nbar");
  REQUIRE(lineCommentTokens.size() >= 3);
  CHECK(lineCommentTokens[0].kind == primec::TokenKind::Identifier);
  CHECK(lineCommentTokens[0].text == "foo");
  CHECK(lineCommentTokens[1].kind == primec::TokenKind::Identifier);
  CHECK(lineCommentTokens[1].text == "bar");
  CHECK(lineCommentTokens[2].kind == primec::TokenKind::End);

  const auto blockCommentTokens = lex("foo/*comment*/bar");
  REQUIRE(blockCommentTokens.size() >= 3);
  CHECK(blockCommentTokens[0].kind == primec::TokenKind::Identifier);
  CHECK(blockCommentTokens[0].text == "foo");
  CHECK(blockCommentTokens[1].kind == primec::TokenKind::Identifier);
  CHECK(blockCommentTokens[1].text == "bar");

  const auto slashBlockCommentTokens = lex("/foo/bar/*comment*/baz");
  REQUIRE(slashBlockCommentTokens.size() >= 3);
  CHECK(slashBlockCommentTokens[0].kind == primec::TokenKind::Identifier);
  CHECK(slashBlockCommentTokens[0].text == "/foo/bar");
  CHECK(slashBlockCommentTokens[1].kind == primec::TokenKind::Identifier);
  CHECK(slashBlockCommentTokens[1].text == "baz");
}

TEST_CASE("preserves wildcard slash star in import context") {
  const auto tokens = lex("import /std/math/*; /util/*\n/* comment */ main");
  REQUIRE(tokens.size() >= 8);
  CHECK(tokens[0].kind == primec::TokenKind::KeywordImport);
  CHECK(tokens[1].kind == primec::TokenKind::Identifier);
  CHECK(tokens[1].text == "/std/math/");
  CHECK(tokens[2].kind == primec::TokenKind::Star);
  CHECK(tokens[3].kind == primec::TokenKind::Semicolon);
  CHECK(tokens[4].kind == primec::TokenKind::Identifier);
  CHECK(tokens[4].text == "/util/");
  CHECK(tokens[5].kind == primec::TokenKind::Star);
  CHECK(tokens[6].kind == primec::TokenKind::Identifier);
  CHECK(tokens[6].text == "main");
}

TEST_CASE("rejects empty exponents and prevents chained float int suffixes") {
  for (const char *badExp : {"1e+", "1e-", "1e", ".5e", "1e-f32"}) {
    CAPTURE(badExp);
    const auto tokens = lex(badExp);
    REQUIRE(tokens.size() >= 1);
    CHECK(tokens[0].kind == primec::TokenKind::Invalid);
    CHECK(tokens[0].text.find("invalid float literal") != std::string::npos);
  }

  const auto chained = lex("1.0fi32");
  REQUIRE(chained.size() >= 3);
  CHECK(chained[0].kind == primec::TokenKind::Number);
  CHECK(chained[0].text == "1.0");
  CHECK(chained[1].kind == primec::TokenKind::Identifier);
  CHECK(chained[1].text == "fi32");

  const auto chainedWidth = lex("1.0f32i32");
  REQUIRE(chainedWidth.size() >= 3);
  CHECK(chainedWidth[0].kind == primec::TokenKind::Number);
  CHECK(chainedWidth[0].text == "1.0");
  CHECK(chainedWidth[1].kind == primec::TokenKind::Identifier);
  CHECK(chainedWidth[1].text == "f32i32");
}

TEST_CASE("does not consume dot before method identifier after integer") {
  for (const char *expr : {"42.method()", "42.foo()", "42.exp()"}) {
    CAPTURE(expr);
    const auto tokens = lex(expr);
    REQUIRE(tokens.size() >= 5);
    CHECK(tokens[0].kind == primec::TokenKind::Number);
    CHECK(tokens[0].text == "42");
    CHECK(tokens[1].kind == primec::TokenKind::Dot);
    CHECK(tokens[2].kind == primec::TokenKind::Identifier);
    CHECK(tokens[3].kind == primec::TokenKind::LParen);
    CHECK(tokens[4].kind == primec::TokenKind::RParen);
  }

  const auto floatForms = lex("1.f32 1.e2 1.");
  REQUIRE(floatForms.size() >= 4);
  CHECK(floatForms[0].kind == primec::TokenKind::Number);
  CHECK(floatForms[0].text == "1.f32");
  CHECK(floatForms[1].kind == primec::TokenKind::Number);
  CHECK(floatForms[1].text == "1.e2");
  CHECK(floatForms[2].kind == primec::TokenKind::Number);
  CHECK(floatForms[2].text == "1.");
}

TEST_CASE("lexes operator punctuation tokens") {
  const auto tokens = lex("+ - / ! | ++ -- != ||");
  REQUIRE(tokens.size() >= 11);
  CHECK(tokens[0].kind == primec::TokenKind::Plus);
  CHECK(tokens[1].kind == primec::TokenKind::Minus);
  CHECK(tokens[2].kind == primec::TokenKind::Slash);
  CHECK(tokens[3].kind == primec::TokenKind::Bang);
  CHECK(tokens[4].kind == primec::TokenKind::Pipe);
  CHECK(tokens[5].kind == primec::TokenKind::Plus);
  CHECK(tokens[6].kind == primec::TokenKind::Plus);
  CHECK(tokens[7].kind == primec::TokenKind::Minus);
  CHECK(tokens[8].kind == primec::TokenKind::Minus);
  CHECK(tokens[9].kind == primec::TokenKind::Bang);
  CHECK(tokens[10].kind == primec::TokenKind::Equal);
}

TEST_CASE("splits binary slash and minus adjacent to operand end") {
  const auto sub = lex("1-2");
  REQUIRE(sub.size() >= 4);
  CHECK(sub[0].kind == primec::TokenKind::Number);
  CHECK(sub[0].text == "1");
  CHECK(sub[1].kind == primec::TokenKind::Minus);
  CHECK(sub[2].kind == primec::TokenKind::Number);
  CHECK(sub[2].text == "2");

  const auto dec = lex("--1");
  REQUIRE(dec.size() >= 4);
  CHECK(dec[0].kind == primec::TokenKind::Minus);
  CHECK(dec[1].kind == primec::TokenKind::Minus);
  CHECK(dec[2].kind == primec::TokenKind::Number);

  const auto divInline = lex("a/b");
  REQUIRE(divInline.size() >= 4);
  CHECK(divInline[0].kind == primec::TokenKind::Identifier);
  CHECK(divInline[0].text == "a");
  CHECK(divInline[1].kind == primec::TokenKind::Slash);
  CHECK(divInline[2].kind == primec::TokenKind::Identifier);
  CHECK(divInline[2].text == "b");

  const auto pathArg = lex("call(/a/b)");
  REQUIRE(pathArg.size() >= 5);
  CHECK(pathArg[2].kind == primec::TokenKind::Identifier);
  CHECK(pathArg[2].text == "/a/b");
}

TEST_CASE("populates exact byte spans and optional comment tokens") {
  const std::string source = "alpha /*c*/ beta";
  primec::Lexer lexer(source);
  const auto tokens = lexer.tokenize(primec::LexerOptions{.includeComments = true, .unitId = 7});
  REQUIRE(tokens.size() == 4);
  CHECK(tokens[0].kind == primec::TokenKind::Identifier);
  CHECK(tokens[0].span.unitId == 7);
  CHECK(tokens[0].span.start == 0);
  CHECK(tokens[0].span.end == 5);
  CHECK(tokens[0].span.expandedFrom == 0);
  CHECK(tokens[1].kind == primec::TokenKind::Comment);
  CHECK(tokens[1].span.unitId == 7);
  CHECK(source.substr(tokens[1].span.start, tokens[1].span.end - tokens[1].span.start) == "/*c*/");
  CHECK(tokens[2].kind == primec::TokenKind::Identifier);
  CHECK(tokens[2].text == "beta");
  CHECK(source.substr(tokens[2].span.start, tokens[2].span.end - tokens[2].span.start) == "beta");
  CHECK(tokens[3].kind == primec::TokenKind::End);
}

TEST_SUITE_END();
