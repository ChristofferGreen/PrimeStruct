#include "TextFilterTokenTreePasses.h"
#include "TextFilterHelpers.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/StringLiteral.h"
#include "primec/support/Ascii.h"

#include <algorithm>
#include <cctype>

namespace primec::text_filter {

bool tokensAdjacent(const Token &left, const Token &right) {
  if (left.span.end > left.span.start && right.span.end > right.span.start) {
    return left.span.unitId == right.span.unitId && left.span.end == right.span.start;
  }
  if (left.line != right.line || left.column <= 0 || right.column <= 0) {
    return false;
  }
  return left.column + static_cast<int>(left.text.size()) == right.column;
}

namespace {

bool isTemplateArgBodyChar(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '/';
}

bool isTemplateArgToken(const Token &token) {
  if (token.kind == TokenKind::Identifier) {
    if (token.text.empty()) {
      return false;
    }
    for (char c : token.text) {
      if (!isTemplateArgBodyChar(c)) {
        return false;
      }
    }
    return true;
  }
  if (token.kind == TokenKind::Number) {
    if (token.text.empty()) {
      return false;
    }
    for (char c : token.text) {
      if (!isTemplateArgBodyChar(c)) {
        return false;
      }
    }
    return true;
  }
  return false;
}

bool findTemplateListCloseNodes(const std::vector<TokenTreeNode> &nodes,
                                std::size_t index,
                                std::size_t &closeOut) {
  if (index >= nodes.size() || nodes[index].isolated || !nodes[index].isLeaf() ||
      nodes[index].token.kind != TokenKind::LAngle) {
    return false;
  }
  std::size_t pos = index + 1;
  int depth = 0;
  bool sawToken = false;
  bool expectToken = true;
  while (pos < nodes.size()) {
    const TokenTreeNode &node = nodes[pos];
    if (node.isolated) {
      return false;
    }
    if (node.isGroup()) {
      if (node.delimiter == TokenDelimiterKind::Bracket) {
        if (expectToken) {
          return false;
        }
        ++pos;
        expectToken = false;
        continue;
      }
      return false;
    }
    const Token &tok = node.token;
    if (tok.kind == TokenKind::Comment) {
      ++pos;
      continue;
    }
    if (tok.kind == TokenKind::Comma) {
      expectToken = true;
      ++pos;
      continue;
    }
    if (tok.kind == TokenKind::Ellipsis) {
      if (expectToken) {
        return false;
      }
      ++pos;
      expectToken = false;
      continue;
    }
    if (tok.kind == TokenKind::LAngle) {
      if (expectToken) {
        return false;
      }
      ++depth;
      expectToken = true;
      ++pos;
      continue;
    }
    if (tok.kind == TokenKind::RAngle) {
      if (depth > 0) {
        --depth;
        expectToken = false;
        ++pos;
        continue;
      }
      if (sawToken && !expectToken) {
        closeOut = pos;
        return true;
      }
      return false;
    }
    if (isTemplateArgToken(tok)) {
      sawToken = true;
      expectToken = false;
      ++pos;
      continue;
    }
    return false;
  }
  return false;
}

bool isDecimalIntText(const std::string &text, std::size_t start) {
  if (start >= text.size()) {
    return false;
  }
  for (std::size_t i = start; i < text.size(); ++i) {
    const char c = text[i];
    if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
      continue;
    }
    if (c == '_' && i > start && i + 1 < text.size() &&
        std::isdigit(static_cast<unsigned char>(text[i - 1])) != 0 &&
        std::isdigit(static_cast<unsigned char>(text[i + 1])) != 0) {
      continue;
    }
    return false;
  }
  return true;
}

bool isHexIntText(const std::string &text, std::size_t start) {
  if (text.size() <= start + 2 || text[start] != '0' ||
      (text[start + 1] != 'x' && text[start + 1] != 'X')) {
    return false;
  }
  for (std::size_t i = start + 2; i < text.size(); ++i) {
    const char c = text[i];
    if (isHexDigitChar(c)) {
      continue;
    }
    if (c == '_' && i > start + 2 && i + 1 < text.size() && isHexDigitChar(text[i - 1]) &&
        isHexDigitChar(text[i + 1])) {
      continue;
    }
    return false;
  }
  return true;
}

} // namespace

bool looksLikeTemplateList(const std::vector<TokenTreeNode> &nodes,
                           std::size_t index,
                           std::size_t *closeIndexOut) {
  std::size_t close = 0;
  if (!findTemplateListCloseNodes(nodes, index, close)) {
    return false;
  }
  if (closeIndexOut != nullptr) {
    *closeIndexOut = close;
  }
  return true;
}

bool looksLikeTemplateListClose(const std::vector<TokenTreeNode> &nodes, std::size_t closeIndex) {
  if (closeIndex >= nodes.size() || !nodes[closeIndex].isLeaf() ||
      nodes[closeIndex].token.kind != TokenKind::RAngle) {
    return false;
  }
  int depth = 0;
  std::size_t pos = closeIndex;
  while (pos > 0) {
    --pos;
    if (!nodes[pos].isLeaf()) {
      continue;
    }
    const TokenKind kind = nodes[pos].token.kind;
    if (kind == TokenKind::RAngle) {
      ++depth;
      continue;
    }
    if (kind == TokenKind::LAngle) {
      if (depth == 0) {
        std::size_t close = 0;
        return findTemplateListCloseNodes(nodes, pos, close) && close == closeIndex;
      }
      --depth;
      continue;
    }
  }
  return false;
}

std::vector<TokenTreeNode> stripOuterParenGroup(std::vector<TokenTreeNode> nodes) {
  if (nodes.size() == 1 && nodes.front().isGroup(TokenDelimiterKind::Paren)) {
    return std::move(nodes.front().children);
  }
  return nodes;
}

bool maybeAppendI32(Token &token, const Token *nextToken, const Token *afterNext) {
  if (token.kind != TokenKind::Number || token.text.empty()) {
    return false;
  }
  const bool rangeDots = nextToken != nullptr && nextToken->kind == TokenKind::Dot &&
                         afterNext != nullptr && afterNext->kind == TokenKind::Dot &&
                         tokensAdjacent(token, *nextToken) &&
                         tokensAdjacent(*nextToken, *afterNext);
  if (nextToken != nullptr && tokensAdjacent(token, *nextToken) && !rangeDots &&
      (nextToken->kind == TokenKind::Identifier || nextToken->kind == TokenKind::Dot)) {
    return false;
  }
  std::size_t start = 0;
  if (token.text[0] == '-') {
    if (token.text.size() == 1) {
      return false;
    }
    start = 1;
  }
  if (!isDecimalIntText(token.text, start) && !isHexIntText(token.text, start)) {
    return false;
  }
  token.text += "i32";
  token.implicitSuffix = true;
  token.span.expandedFrom = std::max<std::uint32_t>(1u, token.span.start + 1u);
  return true;
}

bool maybeAppendUtf8(Token &token) {
  if (token.kind != TokenKind::String || token.text.empty()) {
    return false;
  }
  std::string literalText;
  std::string suffix;
  if (!splitStringLiteralToken(token.text, literalText, suffix) || !suffix.empty()) {
    return false;
  }
  token.text += "utf8";
  token.span.expandedFrom = std::max<std::uint32_t>(1u, token.span.start + 1u);
  return true;
}

std::string maybeAppendI32(const std::string &token) {
  if (token.empty()) {
    return token;
  }
  std::size_t start = 0;
  if (token[0] == '-') {
    if (token.size() == 1) {
      return token;
    }
    start = 1;
  }
  if (isDecimalIntText(token, start) || isHexIntText(token, start)) {
    return token + "i32";
  }
  return token;
}

std::string maybeAppendUtf8(const std::string &token) {
  if (token.empty()) {
    return token;
  }
  std::string literalText;
  std::string suffix;
  if (!splitStringLiteralToken(token, literalText, suffix) || !suffix.empty()) {
    return token;
  }
  return token + "utf8";
}

} // namespace primec::text_filter

namespace primec::text_filter_detail {

std::size_t skipCommentNodes(const std::vector<TokenTreeNode> &nodes, std::size_t index) {
  while (index < nodes.size() && nodes[index].isLeaf() &&
         nodes[index].token.kind == TokenKind::Comment) {
    ++index;
  }
  return index;
}

bool hasUnterminatedBlockComment(const std::vector<TokenTreeNode> &nodes) {
  for (const TokenTreeNode &node : nodes) {
    if (node.isolated) {
      continue;
    }
    if (node.isLeaf()) {
      if (node.token.kind == TokenKind::Invalid &&
          node.token.text == "unterminated block comment") {
        return true;
      }
      continue;
    }
    if (hasUnterminatedBlockComment(node.children)) {
      return true;
    }
  }
  return false;
}

bool isImportDirectiveAt(const std::vector<TokenTreeNode> &nodes, std::size_t index) {
  if (index >= nodes.size() || !nodes[index].isLeaf() ||
      nodes[index].token.kind != TokenKind::KeywordImport) {
    return false;
  }
  const std::size_t next = skipCommentNodes(nodes, index + 1);
  return next < nodes.size() && nodes[next].isLeaf() &&
         nodes[next].token.kind == TokenKind::LAngle;
}

std::size_t findImportDirectiveEnd(const std::vector<TokenTreeNode> &nodes, std::size_t index) {
  std::size_t scan = skipCommentNodes(nodes, index + 1);
  if (scan >= nodes.size() || !nodes[scan].isLeaf() ||
      nodes[scan].token.kind != TokenKind::LAngle) {
    return index;
  }
  ++scan;
  while (scan < nodes.size()) {
    if (nodes[scan].isLeaf() && nodes[scan].token.kind == TokenKind::RAngle) {
      return scan + 1;
    }
    ++scan;
  }
  return index;
}

bool applyImplicitLiteralsNodes(std::vector<TokenTreeNode> &nodes,
                                bool enableImplicitUtf8,
                                bool enableImplicitI32,
                                std::string &error) {
  error.clear();
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (nodes[i].isolated) {
      continue;
    }
    if (isImportDirectiveAt(nodes, i)) {
      const std::size_t importEnd = findImportDirectiveEnd(nodes, i);
      if (importEnd > i) {
        i = importEnd - 1;
        continue;
      }
    }
    TokenTreeNode &node = nodes[i];
    if (node.isGroup()) {
      if (!applyImplicitLiteralsNodes(
              node.children, enableImplicitUtf8, enableImplicitI32, error)) {
        return false;
      }
      continue;
    }
    if (node.token.kind == TokenKind::Invalid &&
        node.token.text == "unterminated block comment") {
      error = "unterminated block comment";
      return false;
    }
    if (enableImplicitI32 && node.token.kind == TokenKind::LAngle) {
      std::size_t templateClose = 0;
      if (text_filter::looksLikeTemplateList(nodes, i, &templateClose)) {
        i = templateClose;
        continue;
      }
    }
    if (enableImplicitUtf8 && node.token.kind == TokenKind::String) {
      text_filter::maybeAppendUtf8(node.token);
      continue;
    }
    if (enableImplicitI32 && node.token.kind == TokenKind::Number) {
      const Token *nextTok = (i + 1 < nodes.size()) ? firstTokenInNode(nodes[i + 1]) : nullptr;
      const Token *afterNextTok = (i + 2 < nodes.size()) ? firstTokenInNode(nodes[i + 2]) : nullptr;
      text_filter::maybeAppendI32(node.token, nextTok, afterNextTok);
      continue;
    }
  }
  return true;
}

} // namespace primec::text_filter_detail
