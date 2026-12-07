#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "primec/frontend/Token.h"

namespace primec {

struct LexerOptions {
  bool includeComments = false;
  std::uint32_t unitId = 0;
};

class Lexer {
public:
  explicit Lexer(const std::string &source);

  std::vector<Token> tokenize();
  std::vector<Token> tokenize(const LexerOptions &options);
  // The tokens of `tokenize(options)`, End included, handed to `sink` one at a time instead of
  // kept: a scan that looks at a few tokens does not hold a token per source word.
  void forEachToken(const LexerOptions &options, const std::function<void(Token &&)> &sink);

private:
  template <typename Sink> void lexInto(const LexerOptions &options, Sink &&sink);

  bool isIdentifierStart(char c) const;
  void skipWhitespace();
  void advance();

  Token readIdentifier(std::uint32_t unitId);
  Token readNumber(std::uint32_t unitId);
  Token readString(char quote, std::uint32_t unitId);
  Token readComment(std::uint32_t unitId);
  Token readPunct(std::uint32_t unitId);

  const std::string &source_;
  size_t pos_ = 0;
  int line_ = 1;
  int column_ = 1;
  bool inImport_ = false;
};

} // namespace primec
