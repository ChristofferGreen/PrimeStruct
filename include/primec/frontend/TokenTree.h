#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "primec/frontend/Token.h"

namespace primec {

enum class TokenDelimiterKind {
  Paren,   // (...)
  Bracket, // [...]
  Brace    // {...}
};

struct TokenTreeNode {
  enum class Kind {
    Leaf,
    Group
  };

  Kind kind = Kind::Leaf;
  Token token = {};
  TokenDelimiterKind delimiter = TokenDelimiterKind::Paren;
  Token openToken = {};
  Token closeToken = {};
  std::vector<TokenTreeNode> children = {};
  // Transient pass-scoping flag used while applying envelope transforms; always false on returned trees.
  bool isolated = false;

  bool isLeaf() const { return kind == Kind::Leaf; }
  bool isGroup() const { return kind == Kind::Group; }
  bool isGroup(TokenDelimiterKind expected) const {
    return kind == Kind::Group && delimiter == expected;
  }
};

struct TokenTree {
  std::vector<TokenTreeNode> nodes = {};
};

struct TokenTreeBuildOptions {
  // Unbalanced delimiters (such as an unclosed `main( {`) stay as flat `Leaf` tokens so
  // `--dump-stage=pre_ast` and downstream parser diagnostics continue to report them accurately.
  bool tolerateUnclosed = true;
};

bool buildTokenTree(const std::vector<Token> &tokens,
                    TokenTree &out,
                    std::string &error,
                    const TokenTreeBuildOptions &options = {});

// Flattens `tree` into a linear token sequence for `Parser`, ending with `TokenKind::End`.
std::vector<Token> flattenTokenTree(const TokenTree &tree);

// Formats `tree` as source text (for `--dump-stage=pre_ast` and `TextFilterPipeline::apply`).
// When `originalSource` is provided, unmodified spans copy original inter-token whitespace so
// line-indexed consumers keep exact line numbers.
std::string formatTokenTree(const TokenTree &tree, std::string_view originalSource = {});

inline Token makeSyntheticToken(TokenKind kind,
                                std::string text,
                                const Token &origin,
                                std::uint32_t start,
                                std::uint32_t end,
                                std::uint32_t expandedFrom) {
  Token token;
  token.kind = kind;
  token.text = std::move(text);
  token.line = origin.line;
  token.column = origin.column;
  token.span = Span{origin.span.unitId, start, end, expandedFrom};
  return token;
}

inline TokenTreeNode makeLeafNode(Token token) {
  TokenTreeNode node;
  node.kind = TokenTreeNode::Kind::Leaf;
  node.token = std::move(token);
  return node;
}

inline TokenTreeNode makeGroupNode(TokenDelimiterKind delimiter,
                                   Token openToken,
                                   std::vector<TokenTreeNode> children,
                                   Token closeToken) {
  TokenTreeNode node;
  node.kind = TokenTreeNode::Kind::Group;
  node.delimiter = delimiter;
  node.openToken = std::move(openToken);
  node.closeToken = std::move(closeToken);
  node.children = std::move(children);
  return node;
}

inline const Token *firstTokenInNode(const TokenTreeNode &node) {
  if (node.isLeaf()) {
    return &node.token;
  }
  return &node.openToken;
}

inline const Token *lastTokenInNode(const TokenTreeNode &node) {
  if (node.isLeaf()) {
    return &node.token;
  }
  return &node.closeToken;
}

inline const Token *firstTokenInNodes(const std::vector<TokenTreeNode> &nodes) {
  if (nodes.empty()) {
    return nullptr;
  }
  return firstTokenInNode(nodes.front());
}

inline const Token *lastTokenInNodes(const std::vector<TokenTreeNode> &nodes) {
  if (nodes.empty()) {
    return nullptr;
  }
  return lastTokenInNode(nodes.back());
}

} // namespace primec
