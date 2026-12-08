#include "primec/frontend/TokenTree.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <utility>

namespace primec {
namespace {

bool openDelimiterFor(TokenKind kind, TokenDelimiterKind &out) {
  switch (kind) {
    case TokenKind::LParen:
      out = TokenDelimiterKind::Paren;
      return true;
    case TokenKind::LBracket:
      out = TokenDelimiterKind::Bracket;
      return true;
    case TokenKind::LBrace:
      out = TokenDelimiterKind::Brace;
      return true;
    default:
      return false;
  }
}

bool closeDelimiterFor(TokenKind kind, TokenDelimiterKind &out) {
  switch (kind) {
    case TokenKind::RParen:
      out = TokenDelimiterKind::Paren;
      return true;
    case TokenKind::RBracket:
      out = TokenDelimiterKind::Bracket;
      return true;
    case TokenKind::RBrace:
      out = TokenDelimiterKind::Brace;
      return true;
    default:
      return false;
  }
}

struct OpenFrame {
  TokenDelimiterKind delimiter = TokenDelimiterKind::Paren;
  Token openToken = {};
  std::vector<TokenTreeNode> children = {};
};

std::size_t countFlattenTokens(const std::vector<TokenTreeNode> &nodes, bool includeComments) {
  std::size_t count = 0;
  for (const TokenTreeNode &node : nodes) {
    if (node.isLeaf()) {
      count += (includeComments || node.token.kind != TokenKind::Comment) ? 1 : 0;
      continue;
    }
    count += 2 + countFlattenTokens(node.children, includeComments);
  }
  return count;
}

void appendFlattenNodes(const std::vector<TokenTreeNode> &nodes,
                        bool includeComments,
                        std::vector<Token> &out) {
  for (const TokenTreeNode &node : nodes) {
    if (node.isLeaf()) {
      if (includeComments || node.token.kind != TokenKind::Comment) {
        out.push_back(node.token);
      }
      continue;
    }
    out.push_back(node.openToken());
    appendFlattenNodes(node.children, includeComments, out);
    out.push_back(node.closeToken());
  }
}

bool needsFallbackSpaceBetween(const Token *prev, const Token &next) {
  if (prev == nullptr) {
    return false;
  }
  if (prev->kind == TokenKind::LParen || prev->kind == TokenKind::LBracket ||
      prev->kind == TokenKind::LAngle || prev->kind == TokenKind::Dot ||
      prev->kind == TokenKind::Bang || prev->kind == TokenKind::Ampersand ||
      prev->kind == TokenKind::Tilde) {
    return false;
  }
  if (next.kind == TokenKind::RParen || next.kind == TokenKind::RBracket ||
      next.kind == TokenKind::RAngle || next.kind == TokenKind::Comma ||
      next.kind == TokenKind::Semicolon || next.kind == TokenKind::Dot ||
      next.kind == TokenKind::LParen || next.kind == TokenKind::LBracket ||
      next.kind == TokenKind::Question || next.kind == TokenKind::Ellipsis) {
    return false;
  }
  return true;
}

struct TokenTreeFormatter {
  std::string_view originalSource;
  std::string out;
  std::size_t cursor = 0;
  bool skipGapForNext = false;
  int currentLine = 1;
  int currentColumn = 1;
  const Token *prevToken = nullptr;

  void emitLineAndColumnGapFallback(const Token &tok) {
    if (tok.line > currentLine) {
      const int lines = tok.line - currentLine;
      out.append(static_cast<std::size_t>(lines), '\n');
      currentLine = tok.line;
      currentColumn = 1;
      if (tok.column > 1) {
        out.append(static_cast<std::size_t>(tok.column - 1), ' ');
        currentColumn = tok.column;
      }
      return;
    }
    if (tok.line == currentLine && tok.column > currentColumn && tok.span.expandedFrom == 0 &&
        (prevToken == nullptr || prevToken->span.expandedFrom == 0)) {
      out.append(static_cast<std::size_t>(tok.column - currentColumn), ' ');
      currentColumn = tok.column;
      return;
    }
    if (needsFallbackSpaceBetween(prevToken, tok)) {
      out.push_back(' ');
      ++currentColumn;
    }
  }

  void appendTokenText(std::string_view text) {
    out.append(text);
    for (char c : text) {
      if (c == '\n') {
        ++currentLine;
        currentColumn = 1;
      } else {
        ++currentColumn;
      }
    }
  }

  // An invalid token carries the lexer's message as its text (for the parser to
  // report); the formatted source keeps the bytes it was lexed from instead.
  std::string_view leafText(const Token &tok) const {
    if (tok.kind != TokenKind::Invalid || originalSource.empty() || tok.span.expandedFrom != 0 ||
        tok.span.start > tok.span.end || tok.span.end > originalSource.size()) {
      return tok.text;
    }
    return originalSource.substr(tok.span.start, tok.span.end - tok.span.start);
  }

  void emitGapToSpan(const Token &tok) {
    if (!originalSource.empty()) {
      const std::size_t target = std::min<std::size_t>(tok.span.start, originalSource.size());
      if (target > cursor) {
        if (!skipGapForNext) {
          appendTokenText(originalSource.substr(cursor, target - cursor));
        } else {
          int newlines = 0;
          for (std::size_t idx = cursor; idx < target; ++idx) {
            if (originalSource[idx] == '\n') {
              ++newlines;
            }
          }
          if (newlines > 0) {
            out.append(static_cast<std::size_t>(newlines), '\n');
            currentLine += newlines;
            currentColumn = 1;
            const int indentCols = std::max(0, tok.column - 1);
            if (indentCols > 0) {
              out.append(static_cast<std::size_t>(indentCols), ' ');
              currentColumn += indentCols;
            }
          }
        }
      }
      cursor = std::max(cursor, target);
      skipGapForNext = false;
      return;
    }
    emitLineAndColumnGapFallback(tok);
    skipGapForNext = false;
  }

  void emitNodes(const std::vector<TokenTreeNode> &nodes, bool insideBracketGroup = false) {
    for (std::size_t i = 0; i < nodes.size(); ++i) {
      const TokenTreeNode &node = nodes[i];
      if (node.isLeaf()) {
        const Token &tok = node.token;
        if (tok.kind == TokenKind::Comma && tok.span.expandedFrom != 0) {
          appendTokenText(", ");
          skipGapForNext = true;
          prevToken = &tok;
          continue;
        }
        emitGapToSpan(tok);
        if (tok.span.expandedFrom != 0 && tok.span.start == tok.span.end && insideBracketGroup &&
            !out.empty() && !std::isspace(static_cast<unsigned char>(out.back())) &&
            out.back() != '[') {
          appendTokenText(" ");
        }
        appendTokenText(leafText(tok));
        if (!originalSource.empty()) {
          const std::size_t endPos = std::min<std::size_t>(tok.span.end, originalSource.size());
          cursor = std::max(cursor, endPos);
        }
        prevToken = &tok;
        continue;
      }

      const Token &openTok = node.openToken();
      const bool insertedOpenDelimiter =
          openTok.span.expandedFrom != 0 && openTok.span.start == openTok.span.end;
      if (insertedOpenDelimiter) {
        appendTokenText(openTok.text);
        skipGapForNext = true;
      } else {
        emitGapToSpan(openTok);
        appendTokenText(openTok.text);
        if (!originalSource.empty()) {
          const std::size_t openEnd = std::min<std::size_t>(openTok.span.end, originalSource.size());
          cursor = std::max(cursor, openEnd);
        }
      }
      prevToken = &openTok;

      emitNodes(node.children, node.delimiter == TokenDelimiterKind::Bracket);

      const Token &closeTok = node.closeToken();
      if (closeTok.span.expandedFrom != 0) {
        appendTokenText(closeTok.text);
        if (!originalSource.empty()) {
          const std::size_t closeEnd =
              std::min<std::size_t>(closeTok.span.end, originalSource.size());
          cursor = std::max(cursor, closeEnd);
        }
        skipGapForNext = false;
      } else {
        emitGapToSpan(closeTok);
        appendTokenText(closeTok.text);
        if (!originalSource.empty()) {
          const std::size_t closeEnd =
              std::min<std::size_t>(closeTok.span.end, originalSource.size());
          cursor = std::max(cursor, closeEnd);
        }
      }
      prevToken = &closeTok;
    }
  }
};

} // namespace

bool buildTokenTree(const std::vector<Token> &tokens,
                    TokenTree &out,
                    std::string &error,
                    const TokenTreeBuildOptions &options) {
  out.nodes.clear();
  error.clear();

  std::vector<OpenFrame> stack;
  auto currentTarget = [&]() -> std::vector<TokenTreeNode> & {
    return stack.empty() ? out.nodes : stack.back().children;
  };
  auto unwindTopFrameAsFlat = [&]() {
    OpenFrame unclosed = std::move(stack.back());
    stack.pop_back();
    std::vector<TokenTreeNode> &target = currentTarget();
    target.push_back(makeLeafNode(std::move(unclosed.openToken)));
    for (TokenTreeNode &child : unclosed.children) {
      target.push_back(std::move(child));
    }
  };

  for (const Token &token : tokens) {
    if (token.kind == TokenKind::End) {
      break;
    }
    TokenDelimiterKind openKind = TokenDelimiterKind::Paren;
    if (openDelimiterFor(token.kind, openKind)) {
      stack.push_back(OpenFrame{.delimiter = openKind, .openToken = token, .children = {}});
      continue;
    }
    TokenDelimiterKind closeKind = TokenDelimiterKind::Paren;
    if (closeDelimiterFor(token.kind, closeKind)) {
      std::size_t matchIndex = stack.size();
      for (std::size_t i = stack.size(); i > 0; --i) {
        if (stack[i - 1].delimiter == closeKind) {
          matchIndex = i - 1;
          break;
        }
      }
      if (matchIndex == stack.size()) {
        if (!options.tolerateUnclosed) {
          error = "unexpected closing delimiter";
          return false;
        }
        currentTarget().push_back(makeLeafNode(token));
        continue;
      }
      if (matchIndex + 1 != stack.size() && !options.tolerateUnclosed) {
        error = "mismatched delimiter";
        return false;
      }
      while (stack.size() > matchIndex + 1) {
        unwindTopFrameAsFlat();
      }
      OpenFrame matched = std::move(stack.back());
      stack.pop_back();
      currentTarget().push_back(
          makeGroupNode(matched.delimiter, std::move(matched.openToken), std::move(matched.children), token));
      continue;
    }
    currentTarget().push_back(makeLeafNode(token));
  }

  if (!stack.empty() && !options.tolerateUnclosed) {
    error = "unterminated delimiter";
    return false;
  }
  if (!stack.empty()) {
    std::vector<TokenTreeNode> &root = out.nodes;
    // Unwind bottom-up by merging frames from outermost to innermost would lose parent insertion order;
    // popping from top down puts each frame's contents directly into its parent, ending at root.
    while (!stack.empty()) {
      unwindTopFrameAsFlat();
    }
    (void)root;
  }
  return true;
}

std::vector<Token> flattenTokenTree(const TokenTree &tree, bool includeComments) {
  std::vector<Token> tokens;
  tokens.reserve(countFlattenTokens(tree.nodes, includeComments) + 1);
  appendFlattenNodes(tree.nodes, includeComments, tokens);
  Token endToken;
  endToken.kind = TokenKind::End;
  if (!tokens.empty()) {
    const Token &last = tokens.back();
    endToken.line = last.line;
    endToken.column = last.column + static_cast<int>(last.text.size());
    endToken.span = Span{last.span.unitId, last.span.end, last.span.end, 0};
  }
  tokens.push_back(std::move(endToken));
  return tokens;
}

std::string formatTokenTree(const TokenTree &tree, std::string_view originalSource) {
  TokenTreeFormatter formatter;
  formatter.originalSource = originalSource;
  if (!originalSource.empty()) {
    formatter.out.reserve(originalSource.size());
  }
  formatter.emitNodes(tree.nodes);
  if (!originalSource.empty() && formatter.cursor < originalSource.size()) {
    formatter.out.append(originalSource.substr(formatter.cursor));
  }
  return formatter.out;
}

} // namespace primec
