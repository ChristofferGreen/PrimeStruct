#pragma once

#include <cstdint>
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

private:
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
