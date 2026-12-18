#include "primec/frontend/Lexer.h"
#include "primec/support/Ascii.h"

#include <cctype>

namespace primec {
namespace {

bool isAsciiWhitespace(char c) {
  switch (c) {
  case ' ':
  case '\t':
  case '\n':
  case '\r':
  case '\f':
  case '\v':
    return true;
  default:
    return false;
  }
}

bool isStringSuffixStart(char c) {
  return isAsciiAlpha(c) || c == '_';
}

bool isStringSuffixBody(char c) {
  return isAsciiAlpha(c) || isAsciiDigit(c) || c == '_';
}

bool isNonSlashIdentifierBody(char c) {
  return isAsciiAlpha(c) || isAsciiDigit(c) || c == '_';
}

bool isSlashIdentifierBody(char c) {
  return isAsciiAlpha(c) || isAsciiDigit(c) || c == '_' || c == '/';
}

bool isOperandEndToken(TokenKind kind) {
  switch (kind) {
  case TokenKind::Identifier:
  case TokenKind::Number:
  case TokenKind::String:
  case TokenKind::RParen:
  case TokenKind::RBracket:
  case TokenKind::RBrace:
  case TokenKind::Question:
    return true;
  default:
    return false;
  }
}

Token makeToken(TokenKind kind,
                std::string text,
                int line,
                int column,
                std::uint32_t unitId,
                size_t start,
                size_t end) {
  Token tok;
  tok.kind = kind;
  tok.text = std::move(text);
  tok.line = line;
  tok.column = column;
  tok.span = Span{unitId, static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(end), 0};
  return tok;
}

} // namespace

Lexer::Lexer(const std::string &source) : source_(source) {
}

std::vector<Token> Lexer::tokenize() {
  return tokenize(LexerOptions{});
}

template <typename Sink> void Lexer::lexInto(const LexerOptions &options, Sink &&sink) {
  pos_ = 0;
  line_ = 1;
  column_ = 1;
  inImport_ = false;
  bool prevWasOperandEnd = false;
  size_t prevOperandEndPos = 0;

  auto updateImportContext = [&](const Token &tok) {
    if (tok.kind == TokenKind::KeywordImport) {
      inImport_ = true;
      return;
    }
    if (!inImport_) {
      return;
    }
    if (tok.kind == TokenKind::Comma || tok.kind == TokenKind::Semicolon ||
        tok.kind == TokenKind::Star || tok.kind == TokenKind::Comment) {
      return;
    }
    if (tok.kind == TokenKind::Identifier && !tok.text.empty() && tok.text.front() == '/') {
      return;
    }
    inImport_ = false;
  };

  auto recordEmittedToken = [&](Token tok) {
    updateImportContext(tok);
    prevWasOperandEnd = isOperandEndToken(tok.kind);
    if (prevWasOperandEnd) {
      prevOperandEndPos = pos_;
    }
    sink(std::move(tok));
  };

  while (true) {
    skipWhitespace();
    if (pos_ >= source_.size()) {
      sink(makeToken(TokenKind::End, "", line_, column_, options.unitId, pos_, pos_));
      break;
    }
    char c = source_[pos_];
    if (c == '"' || c == '\'') {
      recordEmittedToken(readString(c, options.unitId));
    } else if (c == '/' && pos_ + 1 < source_.size() &&
               (source_[pos_ + 1] == '/' || source_[pos_ + 1] == '*')) {
      Token comment = readComment(options.unitId);
      if (comment.kind == TokenKind::Invalid) {
        updateImportContext(comment);
        prevWasOperandEnd = false;
        sink(std::move(comment));
      } else if (options.includeComments) {
        updateImportContext(comment);
        prevWasOperandEnd = false;
        sink(std::move(comment));
      } else {
        prevWasOperandEnd = false;
      }
    } else if (c == '/') {
      const bool adjacentAfterOperand = prevWasOperandEnd && (pos_ == prevOperandEndPos);
      const bool hasPathNext =
          pos_ + 1 < source_.size() && isSlashIdentifierBody(source_[pos_ + 1]);
      if (!adjacentAfterOperand && (hasPathNext || inImport_)) {
        recordEmittedToken(readIdentifier(options.unitId));
      } else {
        recordEmittedToken(readPunct(options.unitId));
      }
    } else if (isIdentifierStart(c)) {
      recordEmittedToken(readIdentifier(options.unitId));
    } else {
      const bool allowSignedNumber = !(prevWasOperandEnd && pos_ == prevOperandEndPos) &&
                                     !(pos_ > 0 && source_[pos_ - 1] == '-');
      const bool startsNumber =
          std::isdigit(static_cast<unsigned char>(c)) ||
          (allowSignedNumber && c == '-' && pos_ + 1 < source_.size() &&
           (std::isdigit(static_cast<unsigned char>(source_[pos_ + 1])) ||
            (source_[pos_ + 1] == '.' && pos_ + 2 < source_.size() &&
             std::isdigit(static_cast<unsigned char>(source_[pos_ + 2]))))) ||
          // The second dot of `..` (a quantifier range) does not start a number: `0..0`.
          (c == '.' && pos_ + 1 < source_.size() && !(pos_ > 0 && source_[pos_ - 1] == '.') &&
           std::isdigit(static_cast<unsigned char>(source_[pos_ + 1])));
      if (startsNumber) {
        recordEmittedToken(readNumber(options.unitId));
      } else {
        recordEmittedToken(readPunct(options.unitId));
      }
    }
  }
}

std::vector<Token> Lexer::tokenize(const LexerOptions &options) {
  std::vector<Token> tokens;
  lexInto(options, [&](Token &&token) { tokens.push_back(std::move(token)); });
  return tokens;
}

void Lexer::forEachToken(const LexerOptions &options, const std::function<void(Token &&)> &sink) {
  lexInto(options, sink);
}

bool Lexer::isIdentifierStart(char c) const {
  return isAsciiAlpha(c) || c == '_';
}

void Lexer::skipWhitespace() {
  while (pos_ < source_.size() && isAsciiWhitespace(source_[pos_])) {
    advance();
  }
}

void Lexer::advance() {
  if (pos_ >= source_.size()) {
    return;
  }
  if (source_[pos_] == '\n') {
    ++line_;
    column_ = 1;
  } else {
    ++column_;
  }
  ++pos_;
}

Token Lexer::readIdentifier(std::uint32_t unitId) {
  int startLine = line_;
  int startColumn = column_;
  size_t start = pos_;
  const bool isSlashPath = source_[start] == '/';
  if (isSlashPath) {
    advance();
    while (pos_ < source_.size() && isSlashIdentifierBody(source_[pos_])) {
      if (source_[pos_] == '/' && pos_ + 1 < source_.size()) {
        const char next = source_[pos_ + 1];
        if (next == '*') {
          // Preserve `import /path/*` as `/path/` + `*`; everywhere else `/*` starts a block comment.
          if (inImport_ && pos_ > start + 1) {
            advance();
            break;
          }
          break;
        }
      }
      advance();
    }
  } else {
    while (pos_ < source_.size() && isNonSlashIdentifierBody(source_[pos_])) {
      advance();
    }
  }
  std::string text = source_.substr(start, pos_ - start);
  if (text == "namespace") {
    return makeToken(
        TokenKind::KeywordNamespace, std::move(text), startLine, startColumn, unitId, start, pos_);
  }
  if (text == "import") {
    return makeToken(
        TokenKind::KeywordImport, std::move(text), startLine, startColumn, unitId, start, pos_);
  }
  return makeToken(
      TokenKind::Identifier, std::move(text), startLine, startColumn, unitId, start, pos_);
}

Token Lexer::readNumber(std::uint32_t unitId) {
  int startLine = line_;
  int startColumn = column_;
  size_t start = pos_;
  if (source_[pos_] == '-') {
    advance();
  }
  bool isHex = false;
  bool sawDot = false;
  bool sawExponent = false;
  auto hasSuffixBoundaryAt = [&](size_t index, size_t len) -> bool {
    return index + len >= source_.size() || !isStringSuffixBody(source_[index + len]);
  };
  if (pos_ + 1 < source_.size() && source_[pos_] == '0' &&
      (source_[pos_ + 1] == 'x' || source_[pos_ + 1] == 'X')) {
    isHex = true;
    advance();
    advance();
    bool sawDigit = false;
    while (pos_ < source_.size()) {
      char c = source_[pos_];
      if (isHexDigitChar(c)) {
        sawDigit = true;
        advance();
        continue;
      }
      if (c == '_' && sawDigit && pos_ + 1 < source_.size() && isHexDigitChar(source_[pos_ + 1])) {
        advance();
        continue;
      }
      break;
    }
  } else {
    bool sawDigit = false;
    while (pos_ < source_.size()) {
      char c = source_[pos_];
      if (std::isdigit(static_cast<unsigned char>(c))) {
        sawDigit = true;
        advance();
        continue;
      }
      if (c == '_' && sawDigit && pos_ + 1 < source_.size() &&
          std::isdigit(static_cast<unsigned char>(source_[pos_ + 1]))) {
        advance();
        continue;
      }
      break;
    }
    auto shouldConsumeDecimalDot = [&]() -> bool {
      if (pos_ >= source_.size() || source_[pos_] != '.') {
        return false;
      }
      if (pos_ + 1 >= source_.size()) {
        return true;
      }
      const char afterDot = source_[pos_ + 1];
      if (std::isdigit(static_cast<unsigned char>(afterDot)) || afterDot == '_') {
        return true;
      }
      if (afterDot == 'e' || afterDot == 'E') {
        size_t expScan = pos_ + 2;
        if (expScan < source_.size() && (source_[expScan] == '+' || source_[expScan] == '-')) {
          ++expScan;
        }
        return expScan < source_.size() &&
               std::isdigit(static_cast<unsigned char>(source_[expScan]));
      }
      if (afterDot == 'f') {
        if (source_.compare(pos_ + 1, 3, "f64") == 0 && hasSuffixBoundaryAt(pos_ + 1, 3)) {
          return true;
        }
        if (source_.compare(pos_ + 1, 3, "f32") == 0 && hasSuffixBoundaryAt(pos_ + 1, 3)) {
          return true;
        }
        if (hasSuffixBoundaryAt(pos_ + 1, 1)) {
          return true;
        }
        return false;
      }
      return !isStringSuffixStart(afterDot) && afterDot != '.';
    };
    if (shouldConsumeDecimalDot()) {
      sawDot = true;
      advance();
      while (pos_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[pos_]))) {
        advance();
      }
    }
    if (pos_ < source_.size() && (source_[pos_] == 'e' || source_[pos_] == 'E')) {
      advance();
      if (pos_ < source_.size() && (source_[pos_] == '+' || source_[pos_] == '-')) {
        advance();
      }
      bool sawExpDigit = false;
      while (pos_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[pos_]))) {
        sawExpDigit = true;
        advance();
      }
      if (!sawExpDigit) {
        while (pos_ < source_.size() && isStringSuffixBody(source_[pos_])) {
          advance();
        }
        return makeToken(TokenKind::Invalid,
                         "invalid float literal: exponent requires digits",
                         startLine,
                         startColumn,
                         unitId,
                         start,
                         pos_);
      }
      sawExponent = true;
    }
  }
  if (pos_ < source_.size() && source_[pos_] == '_') {
    // A separator that did not sit between two digits of the integer part.
    int badLine = line_;
    int badColumn = column_;
    size_t badStart = pos_;
    while (pos_ < source_.size() && (isStringSuffixBody(source_[pos_]) || source_[pos_] == '.')) {
      advance();
    }
    return makeToken(TokenKind::Invalid,
                     "digit separator '_' must be between two digits of the integer part",
                     badLine,
                     badColumn,
                     unitId,
                     badStart,
                     pos_);
  }
  const bool isFloatLiteral = sawDot || sawExponent;
  bool hasFloatSuffix = false;
  if (!isHex) {
    if (source_.compare(pos_, 3, "f64") == 0 && hasSuffixBoundaryAt(pos_, 3)) {
      advance();
      advance();
      advance();
      hasFloatSuffix = true;
    } else if (source_.compare(pos_, 3, "f32") == 0 && hasSuffixBoundaryAt(pos_, 3)) {
      advance();
      advance();
      advance();
      hasFloatSuffix = true;
    } else if (pos_ < source_.size() && source_[pos_] == 'f' && hasSuffixBoundaryAt(pos_, 1)) {
      advance();
      hasFloatSuffix = true;
    }
  }
  if (!isFloatLiteral && !hasFloatSuffix) {
    if ((source_.compare(pos_, 3, "i64") == 0 || source_.compare(pos_, 3, "u64") == 0 ||
         source_.compare(pos_, 3, "i32") == 0 || source_.compare(pos_, 3, "i16") == 0 ||
         source_.compare(pos_, 3, "u16") == 0 || source_.compare(pos_, 3, "u32") == 0) &&
        hasSuffixBoundaryAt(pos_, 3)) {
      advance();
      advance();
      advance();
    } else if ((source_.compare(pos_, 2, "u8") == 0 || source_.compare(pos_, 2, "i8") == 0) &&
               hasSuffixBoundaryAt(pos_, 2)) {
      advance();
      advance();
    }
  }
  return makeToken(TokenKind::Number,
                   source_.substr(start, pos_ - start),
                   startLine,
                   startColumn,
                   unitId,
                   start,
                   pos_);
}

Token Lexer::readString(char quote, std::uint32_t unitId) {
  int startLine = line_;
  int startColumn = column_;
  size_t start = pos_;
  advance();
  while (pos_ < source_.size()) {
    char c = source_[pos_];
    if (c == '\\' && quote == '"') {
      advance();
      if (pos_ < source_.size()) {
        advance();
      }
      continue;
    }
    if (c == quote) {
      advance();
      if (pos_ < source_.size() && isStringSuffixStart(source_[pos_])) {
        while (pos_ < source_.size() && isStringSuffixBody(source_[pos_])) {
          advance();
        }
      }
      return makeToken(TokenKind::String,
                       source_.substr(start, pos_ - start),
                       startLine,
                       startColumn,
                       unitId,
                       start,
                       pos_);
    }
    advance();
  }
  return makeToken(TokenKind::Invalid,
                   "unterminated string literal",
                   startLine,
                   startColumn,
                   unitId,
                   start,
                   pos_);
}

Token Lexer::readComment(std::uint32_t unitId) {
  int startLine = line_;
  int startColumn = column_;
  size_t start = pos_;
  if (pos_ + 1 >= source_.size() || source_[pos_] != '/') {
    advance();
    return makeToken(TokenKind::End, "", startLine, startColumn, unitId, start, pos_);
  }
  char next = source_[pos_ + 1];
  if (next == '/') {
    advance();
    advance();
    while (pos_ < source_.size() && source_[pos_] != '\n') {
      advance();
    }
    return makeToken(TokenKind::Comment,
                     source_.substr(start, pos_ - start),
                     startLine,
                     startColumn,
                     unitId,
                     start,
                     pos_);
  }
  if (next == '*') {
    advance();
    advance();
    bool closed = false;
    while (pos_ < source_.size()) {
      if (source_[pos_] == '*' && pos_ + 1 < source_.size() && source_[pos_ + 1] == '/') {
        advance();
        advance();
        closed = true;
        break;
      }
      advance();
    }
    if (!closed) {
      return makeToken(TokenKind::Invalid,
                       "unterminated block comment",
                       startLine,
                       startColumn,
                       unitId,
                       start,
                       pos_);
    }
    return makeToken(TokenKind::Comment,
                     source_.substr(start, pos_ - start),
                     startLine,
                     startColumn,
                     unitId,
                     start,
                     pos_);
  }
  advance();
  return makeToken(TokenKind::End, "", startLine, startColumn, unitId, start, pos_);
}

Token Lexer::readPunct(std::uint32_t unitId) {
  int startLine = line_;
  int startColumn = column_;
  size_t start = pos_;
  char c = source_[pos_];
  if (c == '.' && pos_ + 2 < source_.size() && source_[pos_ + 1] == '.' && source_[pos_ + 2] == '.') {
    advance();
    advance();
    advance();
    return makeToken(TokenKind::Ellipsis, "...", startLine, startColumn, unitId, start, pos_);
  }
  advance();
  switch (c) {
  case '[':
    return makeToken(TokenKind::LBracket, "[", startLine, startColumn, unitId, start, pos_);
  case ']':
    return makeToken(TokenKind::RBracket, "]", startLine, startColumn, unitId, start, pos_);
  case '(':
    return makeToken(TokenKind::LParen, "(", startLine, startColumn, unitId, start, pos_);
  case ')':
    return makeToken(TokenKind::RParen, ")", startLine, startColumn, unitId, start, pos_);
  case '{':
    return makeToken(TokenKind::LBrace, "{", startLine, startColumn, unitId, start, pos_);
  case '}':
    return makeToken(TokenKind::RBrace, "}", startLine, startColumn, unitId, start, pos_);
  case '<':
    return makeToken(TokenKind::LAngle, "<", startLine, startColumn, unitId, start, pos_);
  case '>':
    return makeToken(TokenKind::RAngle, ">", startLine, startColumn, unitId, start, pos_);
  case ',':
    return makeToken(TokenKind::Comma, ",", startLine, startColumn, unitId, start, pos_);
  case '.':
    return makeToken(TokenKind::Dot, ".", startLine, startColumn, unitId, start, pos_);
  case '=':
    return makeToken(TokenKind::Equal, "=", startLine, startColumn, unitId, start, pos_);
  case '*':
    return makeToken(TokenKind::Star, "*", startLine, startColumn, unitId, start, pos_);
  case '&':
    return makeToken(TokenKind::Ampersand, "&", startLine, startColumn, unitId, start, pos_);
  case '+':
    return makeToken(TokenKind::Plus, "+", startLine, startColumn, unitId, start, pos_);
  case '-':
    return makeToken(TokenKind::Minus, "-", startLine, startColumn, unitId, start, pos_);
  case '/':
    return makeToken(TokenKind::Slash, "/", startLine, startColumn, unitId, start, pos_);
  case '!':
    return makeToken(TokenKind::Bang, "!", startLine, startColumn, unitId, start, pos_);
  case '|':
    return makeToken(TokenKind::Pipe, "|", startLine, startColumn, unitId, start, pos_);
  case '^':
    return makeToken(TokenKind::Caret, "^", startLine, startColumn, unitId, start, pos_);
  case '~':
    return makeToken(TokenKind::Tilde, "~", startLine, startColumn, unitId, start, pos_);
  case ':':
    return makeToken(TokenKind::Colon, ":", startLine, startColumn, unitId, start, pos_);
  case '?':
    return makeToken(TokenKind::Question, "?", startLine, startColumn, unitId, start, pos_);
  case ';':
    return makeToken(TokenKind::Semicolon, ";", startLine, startColumn, unitId, start, pos_);
  default:
    return makeToken(
        TokenKind::Invalid, std::string(1, c), startLine, startColumn, unitId, start, pos_);
  }
}

} // namespace primec
