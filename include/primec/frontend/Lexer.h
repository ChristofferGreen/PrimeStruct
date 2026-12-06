#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "primec/frontend/Token.h"

namespace primec {

class Lexer {
public:
  explicit Lexer(const std::string &source);
  // `implicitLiteralEnds` lists, ascending, the offsets in `source` just past each number whose `i32` suffix the
  // text filter wrote (`TextFilterPipeline::applyWithImplicitLiterals`); the list must outlive the lexer.
  Lexer(const std::string &source, const std::vector<std::uint32_t> &implicitLiteralEnds);

  std::vector<Token> tokenize();

private:
  bool isIdentifierStart(char c) const;
  bool isIdentifierBody(char c) const;
  void skipWhitespace();
  void advance();

  Token readIdentifier();
  Token readNumber();
  Token readString(char quote);
  Token readComment();
  Token readPunct();

  const std::string &source_;
  const std::vector<std::uint32_t> *implicitLiteralEnds_ = nullptr;
  size_t pos_ = 0;
  int line_ = 1;
  int column_ = 1;
  bool inImport_ = false;
};

} // namespace primec
