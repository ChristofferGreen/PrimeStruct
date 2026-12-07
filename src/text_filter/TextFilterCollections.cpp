#include "TextFilterTokenTreePasses.h"
#include "primec/testing/TextFilterHelpers.h"

#include <algorithm>

namespace primec::text_filter_detail {
namespace {

bool isNonOperandKeywordBefore(const std::vector<TokenTreeNode> &nodes, std::size_t index) {
  if (index == 0) {
    return false;
  }
  const TokenTreeNode &prev = nodes[index - 1];
  if (!prev.isLeaf()) {
    return false;
  }
  const Token &tok = prev.token;
  if (tok.kind == TokenKind::KeywordImport || tok.kind == TokenKind::KeywordNamespace) {
    return true;
  }
  if (tok.kind != TokenKind::Identifier) {
    return false;
  }
  return tok.text == "return" || tok.text == "import" || tok.text == "namespace";
}

bool isCollectionLiteralName(const std::string &name) {
  return name == "array" || name == "vector" || name == "soa";
}

bool scanCollectionTemplateList(const std::vector<TokenTreeNode> &nodes,
                                std::size_t openIndex,
                                std::size_t &closeIndexOut) {
  if (openIndex >= nodes.size() || !nodes[openIndex].isLeaf() ||
      nodes[openIndex].token.kind != TokenKind::LAngle) {
    return false;
  }
  int depth = 1;
  std::size_t pos = openIndex + 1;
  while (pos < nodes.size()) {
    const TokenTreeNode &node = nodes[pos];
    if (node.isGroup()) {
      if (node.delimiter == TokenDelimiterKind::Bracket) {
        ++pos;
        continue;
      }
      return false;
    }
    const Token &tok = node.token;
    if (tok.kind == TokenKind::Invalid && tok.text == "unterminated block comment") {
      return false;
    }
    if (tok.kind == TokenKind::LAngle) {
      ++depth;
    } else if (tok.kind == TokenKind::RAngle) {
      --depth;
      if (depth == 0) {
        closeIndexOut = pos;
        return true;
      }
    } else if (tok.kind == TokenKind::LBrace || tok.kind == TokenKind::RBrace ||
               tok.kind == TokenKind::LBracket || tok.kind == TokenKind::RBracket ||
               tok.kind == TokenKind::LParen || tok.kind == TokenKind::RParen) {
      return false;
    }
    ++pos;
  }
  return false;
}

void aliasPackedByteArrays(std::vector<TokenTreeNode> &nodes) {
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
    if (nodes[i].isGroup()) {
      aliasPackedByteArrays(nodes[i].children);
      continue;
    }
    if (i + 3 < nodes.size() && nodes[i].isLeaf() && !nodes[i + 1].isolated &&
        !nodes[i + 2].isolated && !nodes[i + 3].isolated &&
        nodes[i].token.kind == TokenKind::Identifier && nodes[i].token.text == "array" &&
        (i == 0 || !nodes[i - 1].isLeaf() || nodes[i - 1].token.kind != TokenKind::Dot) &&
        nodes[i + 1].isLeaf() && nodes[i + 1].token.kind == TokenKind::LAngle &&
        nodes[i + 2].isLeaf() && nodes[i + 2].token.kind == TokenKind::Identifier &&
        nodes[i + 2].token.text == "u8" && nodes[i + 3].isLeaf() &&
        nodes[i + 3].token.kind == TokenKind::RAngle &&
        text_filter::tokensAdjacent(nodes[i].token, nodes[i + 1].token) &&
        text_filter::tokensAdjacent(nodes[i + 1].token, nodes[i + 2].token) &&
        text_filter::tokensAdjacent(nodes[i + 2].token, nodes[i + 3].token)) {
      nodes[i].token.text = "vector";
      nodes[i].token.span.expandedFrom =
          std::max<std::uint32_t>(1u, nodes[i].token.span.start + 1u);
    }
  }
}

bool rewriteCollectionsPass(std::vector<TokenTreeNode> &nodes, std::string &error) {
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
      if (!rewriteCollectionsPass(node.children, error)) {
        return false;
      }
      continue;
    }
    if (node.token.kind == TokenKind::Invalid &&
        node.token.text == "unterminated block comment") {
      error = "unterminated block comment";
      return false;
    }
    if (node.token.kind != TokenKind::Identifier || !isCollectionLiteralName(node.token.text)) {
      continue;
    }
    if (i > 0 && nodes[i - 1].isLeaf() && nodes[i - 1].token.kind == TokenKind::Dot) {
      continue;
    }
    if (isNonOperandKeywordBefore(nodes, i)) {
      continue;
    }
    std::size_t pos = skipCommentNodes(nodes, i + 1);
    bool sawTemplateList = false;
    if (pos < nodes.size() && nodes[pos].isLeaf() && nodes[pos].token.kind == TokenKind::LAngle) {
      std::size_t closeAngle = 0;
      if (!scanCollectionTemplateList(nodes, pos, closeAngle)) {
        if (hasUnterminatedBlockComment(nodes)) {
          error = "unterminated block comment";
        } else {
          error = "unterminated template list in collection literal";
        }
        return false;
      }
      sawTemplateList = true;
      pos = skipCommentNodes(nodes, closeAngle + 1);
    }
    if (pos >= nodes.size()) {
      continue;
    }
    TokenTreeNode &afterNode = nodes[pos];
    if (afterNode.isLeaf()) {
      if (afterNode.token.kind == TokenKind::LBrace ||
          (afterNode.token.kind == TokenKind::LBracket && sawTemplateList)) {
        error = "unterminated collection literal";
        return false;
      }
      continue;
    }
    if (afterNode.delimiter == TokenDelimiterKind::Bracket) {
      if (!sawTemplateList) {
        continue;
      }
      afterNode.delimiter = TokenDelimiterKind::Brace;
      afterNode.openToken().kind = TokenKind::LBrace;
      afterNode.openToken().text = "{";
      afterNode.openToken().span.expandedFrom =
          std::max<std::uint32_t>(1u, afterNode.openToken().span.start + 1u);
      afterNode.closeToken().kind = TokenKind::RBrace;
      afterNode.closeToken().text = "}";
      afterNode.closeToken().span.expandedFrom =
          std::max<std::uint32_t>(1u, afterNode.closeToken().span.start + 1u);
      if (!rewriteCollectionsPass(afterNode.children, error)) {
        return false;
      }
      i = pos;
      continue;
    }
    if (afterNode.delimiter == TokenDelimiterKind::Brace) {
      if (!rewriteCollectionsPass(afterNode.children, error)) {
        return false;
      }
      i = pos;
      continue;
    }
  }
  return true;
}

} // namespace

bool applyCollectionsNodes(std::vector<TokenTreeNode> &nodes, std::string &error) {
  error.clear();
  if (hasUnterminatedBlockComment(nodes)) {
    error = "unterminated block comment";
    return false;
  }
  aliasPackedByteArrays(nodes);
  return rewriteCollectionsPass(nodes, error);
}

} // namespace primec::text_filter_detail
