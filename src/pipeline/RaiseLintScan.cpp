#include "RaiseLintScan.h"

#include "primec/frontend/Lexer.h"

namespace primec {
namespace {

bool opensGroup(TokenKind kind) {
  return kind == TokenKind::LParen || kind == TokenKind::LBracket || kind == TokenKind::LBrace;
}

bool closesGroup(TokenKind kind) {
  return kind == TokenKind::RParen || kind == TokenKind::RBracket || kind == TokenKind::RBrace;
}

} // namespace

bool RaiseScan::make(const std::string &text, RaiseScan &out) {
  out.text_ = &text;
  out.tokens_.clear();
  Lexer lexer(text);
  LexerOptions options;
  options.includeComments = false;
  bool valid = true;
  lexer.forEachToken(options, [&](Token &&token) {
    if (token.kind == TokenKind::Invalid) {
      valid = false;
    }
    if (token.kind != TokenKind::End) {
      out.tokens_.push_back(std::move(token));
    }
  });
  return valid;
}

std::string RaiseScan::slice(size_t first, size_t last) const {
  return text_->substr(begin(first), end(last) - begin(first));
}

size_t RaiseScan::closing(size_t open) const {
  int depth = 0;
  for (size_t i = open; i < tokens_.size(); ++i) {
    if (opensGroup(tokens_[i].kind)) {
      ++depth;
    } else if (closesGroup(tokens_[i].kind)) {
      --depth;
      if (depth == 0) {
        return i;
      }
    }
  }
  return tokens_.size();
}

std::vector<std::pair<size_t, size_t>> RaiseScan::arguments(size_t open, size_t close) const {
  std::vector<std::pair<size_t, size_t>> ranges;
  if (close <= open + 1) {
    return ranges;
  }
  int depth = 0;
  size_t first = open + 1;
  for (size_t i = open + 1; i < close; ++i) {
    const TokenKind kind = tokens_[i].kind;
    if (opensGroup(kind)) {
      ++depth;
    } else if (closesGroup(kind)) {
      --depth;
    } else if (kind == TokenKind::Comma && depth == 0) {
      if (i == first) {
        return {};
      }
      ranges.emplace_back(first, i - 1);
      first = i + 1;
    }
  }
  if (first >= close) {
    return {};
  }
  ranges.emplace_back(first, close - 1);
  return ranges;
}

void raiseLintPosition(const std::string &text, size_t offset, int &line, int &column) {
  line = 1;
  column = 1;
  for (size_t i = 0; i < offset && i < text.size(); ++i) {
    if (text[i] == '\n') {
      ++line;
      column = 1;
    } else {
      ++column;
    }
  }
}

} // namespace primec
