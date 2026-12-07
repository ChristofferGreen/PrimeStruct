#pragma once

#include <cstdint>
#include <memory>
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

// The opening and closing delimiter tokens of a group node.
struct TokenTreeGroupDelimiters {
  Token openToken = {};
  Token closeToken = {};
};

// A token-tree node is a leaf token or a delimited group. Most nodes are leaves, so a group's two
// delimiter tokens live behind a pointer: a leaf is less than half the size it would be with them
// inline, and every pass that copies or rebuilds a tree copies that many fewer bytes.
struct TokenTreeNode {
  enum class Kind {
    Leaf,
    Group
  };

  Kind kind = Kind::Leaf;
  TokenDelimiterKind delimiter = TokenDelimiterKind::Paren;
  // Transient pass-scoping flag used while applying envelope transforms; always false on returned trees.
  bool isolated = false;
  Token token = {};
  std::vector<TokenTreeNode> children = {};

  TokenTreeNode() = default;
  TokenTreeNode(const TokenTreeNode &other)
      : kind(other.kind), delimiter(other.delimiter), isolated(other.isolated), token(other.token),
        children(other.children), groupDelimiters_(other.groupDelimiters_ == nullptr
                                                       ? nullptr
                                                       : std::make_unique<TokenTreeGroupDelimiters>(
                                                             *other.groupDelimiters_)) {
  }
  TokenTreeNode(TokenTreeNode &&) noexcept = default;
  TokenTreeNode &operator=(const TokenTreeNode &other) {
    if (this != &other) {
      TokenTreeNode copy(other);
      *this = std::move(copy);
    }
    return *this;
  }
  TokenTreeNode &operator=(TokenTreeNode &&) noexcept = default;
  ~TokenTreeNode() = default;

  bool isLeaf() const { return kind == Kind::Leaf; }
  bool isGroup() const { return kind == Kind::Group; }
  bool isGroup(TokenDelimiterKind expected) const {
    return kind == Kind::Group && delimiter == expected;
  }

  // The group's delimiter tokens; a node without them (a leaf) reads empty tokens, and writing one
  // gives the node its delimiter storage.
  const Token &openToken() const {
    return groupDelimiters_ ? groupDelimiters_->openToken : emptyToken();
  }
  const Token &closeToken() const {
    return groupDelimiters_ ? groupDelimiters_->closeToken : emptyToken();
  }
  Token &openToken() {
    return mutableGroupDelimiters().openToken;
  }
  Token &closeToken() {
    return mutableGroupDelimiters().closeToken;
  }

private:
  static const Token &emptyToken() {
    static const Token Empty{};
    return Empty;
  }
  TokenTreeGroupDelimiters &mutableGroupDelimiters() {
    if (groupDelimiters_ == nullptr) {
      groupDelimiters_ = std::make_unique<TokenTreeGroupDelimiters>();
    }
    return *groupDelimiters_;
  }

  std::unique_ptr<TokenTreeGroupDelimiters> groupDelimiters_;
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

// Frees the nodes of `tree` and their storage (`clear()` would keep the capacity).
inline void releaseTokenTree(TokenTree &tree) {
  std::vector<TokenTreeNode>().swap(tree.nodes);
}

// Flattens `tree` into a linear token sequence for `Parser`, ending with `TokenKind::End`; comment
// leaves are dropped unless `includeComments` is set.
std::vector<Token> flattenTokenTree(const TokenTree &tree, bool includeComments = true);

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
  node.openToken() = std::move(openToken);
  node.closeToken() = std::move(closeToken);
  node.children = std::move(children);
  return node;
}

// Copies `node` without its children, for passes that rebuild a group's children from the original.
inline TokenTreeNode copyGroupShell(const TokenTreeNode &node) {
  TokenTreeNode shell;
  shell.kind = node.kind;
  shell.token = node.token;
  shell.delimiter = node.delimiter;
  if (node.isGroup()) {
    shell.openToken() = node.openToken();
    shell.closeToken() = node.closeToken();
  }
  shell.isolated = node.isolated;
  return shell;
}

inline const Token *firstTokenInNode(const TokenTreeNode &node) {
  if (node.isLeaf()) {
    return &node.token;
  }
  return &node.openToken();
}

inline const Token *lastTokenInNode(const TokenTreeNode &node) {
  if (node.isLeaf()) {
    return &node.token;
  }
  return &node.closeToken();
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
