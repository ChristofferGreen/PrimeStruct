#pragma once

#include <cstdint>
#include <string>

namespace primec {

struct Span {
  std::uint32_t unitId = 0;
  std::uint32_t start = 0;
  std::uint32_t end = 0;
  std::uint32_t expandedFrom = 0;
};

enum class TokenKind {
  Identifier,
  Number,
  String,
  LBracket,
  RBracket,
  LParen,
  RParen,
  LBrace,
  RBrace,
  LAngle,
  RAngle,
  Comma,
  Ellipsis,
  Dot,
  Equal,
  Star,
  Ampersand,
  Plus,
  Minus,
  Slash,
  Bang,
  Pipe,
  Caret,
  Tilde,
  Colon,
  Question,
  Semicolon,
  Comment,
  KeywordNamespace,
  KeywordImport,
  Invalid,
  End
};

struct Token {
  TokenKind kind = TokenKind::End;
  std::string text;
  int line = 1;
  int column = 1;
  // A number whose `i32` suffix the `implicit-i32` text filter wrote.
  bool implicitSuffix = false;
  Span span = {};
};

} // namespace primec
