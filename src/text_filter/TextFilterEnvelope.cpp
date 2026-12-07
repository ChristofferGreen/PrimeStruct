#include "TextFilterTokenTreePasses.h"

#include "primec/support/TransformRegistry.h"
#include "primec/support/TransformRules.h"
#include "primec/testing/TextFilterHelpers.h"

#include <algorithm>
#include <unordered_set>
#include <utility>

namespace primec::text_filter_detail {
namespace {

enum class ListPhase {
  Auto,
  Text,
  Semantic
};

bool isReservedKeywordName(const std::string &name) {
  return name == "mut" || name == "return" || name == "include" || name == "import" ||
         name == "namespace" || name == "true" || name == "false" || name == "if" ||
         name == "else" || name == "loop" || name == "while" || name == "for";
}

bool containsFilterName(const std::vector<std::string> &filters, const std::string &name) {
  for (const auto &filter : filters) {
    if (filter == name) {
      return true;
    }
  }
  return false;
}

bool filtersEqual(const std::vector<std::string> &left, const std::vector<std::string> &right) {
  return left == right;
}

void clearIsolationFlags(std::vector<TokenTreeNode> &nodes) {
  for (TokenTreeNode &node : nodes) {
    node.isolated = false;
    if (node.isGroup()) {
      clearIsolationFlags(node.children);
    }
  }
}

// Takes `node` out of a sequence the envelope scan consumes: a group's children move, but its kind,
// delimiters and a leaf's token stay, because the scan looks back at the node before the current one
// (`isTransformListBoundaryAt`, `isCallParenAt`, `isConstructionBraceAt`).
TokenTreeNode takeScannedNode(TokenTreeNode &node) {
  if (node.isLeaf()) {
    return node;
  }
  TokenTreeNode taken = copyGroupShell(node);
  taken.children = std::move(node.children);
  return taken;
}

bool scanBalancedAngleSpan(const std::vector<TokenTreeNode> &nodes,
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
    } else if (tok.kind == TokenKind::LParen || tok.kind == TokenKind::RParen ||
               tok.kind == TokenKind::LBrace || tok.kind == TokenKind::RBrace ||
               tok.kind == TokenKind::LBracket || tok.kind == TokenKind::RBracket) {
      return false;
    }
    ++pos;
  }
  return false;
}

void appendTextTransform(const std::string &name, ListPhase phase, std::vector<std::string> &out) {
  if (phase == ListPhase::Semantic) {
    return;
  }
  if (phase == ListPhase::Text) {
    if (primec::isTextTransformName(name)) {
      out.push_back(name);
    }
    return;
  }
  if (primec::isTextTransformName(name) && !primec::isSemanticTransformName(name)) {
    out.push_back(name);
  }
}

void scanTransformEntries(const std::vector<TokenTreeNode> &nodes,
                          ListPhase phase,
                          std::vector<std::string> &textTransforms) {
  std::size_t pos = 0;
  while (pos < nodes.size()) {
    pos = skipCommentNodes(nodes, pos);
    while (pos < nodes.size() && nodes[pos].isLeaf() &&
           (nodes[pos].token.kind == TokenKind::Comma ||
            nodes[pos].token.kind == TokenKind::Semicolon ||
            nodes[pos].token.kind == TokenKind::Comment)) {
      ++pos;
    }
    if (pos >= nodes.size()) {
      return;
    }
    if (!nodes[pos].isLeaf() || nodes[pos].token.kind != TokenKind::Identifier) {
      ++pos;
      continue;
    }
    std::string name = nodes[pos].token.text;
    ++pos;
    if (name == "implicit" && pos + 1 < nodes.size() && nodes[pos].isLeaf() &&
        nodes[pos].token.kind == TokenKind::Minus && nodes[pos + 1].isLeaf() &&
        nodes[pos + 1].token.kind == TokenKind::Identifier &&
        text_filter::tokensAdjacent(nodes[pos - 1].token, nodes[pos].token) &&
        text_filter::tokensAdjacent(nodes[pos].token, nodes[pos + 1].token) &&
        (nodes[pos + 1].token.text == "i32" || nodes[pos + 1].token.text == "utf8")) {
      name.push_back('-');
      name += nodes[pos + 1].token.text;
      pos += 2;
    }
    std::size_t scan = skipCommentNodes(nodes, pos);
    if ((name == "text" || name == "semantic") && scan < nodes.size() &&
        nodes[scan].isGroup(TokenDelimiterKind::Paren)) {
      scanTransformEntries(nodes[scan].children,
                           name == "text" ? ListPhase::Text : ListPhase::Semantic,
                           textTransforms);
      pos = scan + 1;
      continue;
    }
    appendTextTransform(name, phase, textTransforms);
    scan = skipCommentNodes(nodes, pos);
    if (scan < nodes.size() && nodes[scan].isLeaf() && nodes[scan].token.kind == TokenKind::LAngle) {
      std::size_t close = 0;
      if (scanBalancedAngleSpan(nodes, scan, close)) {
        scan = close + 1;
      }
    }
    pos = skipCommentNodes(nodes, scan);
    if (pos < nodes.size() && nodes[pos].isGroup(TokenDelimiterKind::Paren)) {
      ++pos;
    }
  }
}

bool isArgumentLabelList(const TokenTreeNode &bracketGroup) {
  if (!bracketGroup.isGroup(TokenDelimiterKind::Bracket)) {
    return false;
  }
  std::size_t pos = skipCommentNodes(bracketGroup.children, 0);
  if (pos >= bracketGroup.children.size() || !bracketGroup.children[pos].isLeaf() ||
      bracketGroup.children[pos].token.kind != TokenKind::Identifier) {
    return false;
  }
  const std::string &name = bracketGroup.children[pos].token.text;
  pos = skipCommentNodes(bracketGroup.children, pos + 1);
  return pos == bracketGroup.children.size() && !primec::isTextTransformName(name) &&
         !primec::isSemanticTransformName(name);
}

bool isTransformListBoundaryAt(const std::vector<TokenTreeNode> &nodes, std::size_t index) {
  if (index == 0) {
    return true;
  }
  const TokenTreeNode &prev = nodes[index - 1];
  if (prev.isLeaf() &&
      (prev.token.kind == TokenKind::Comma || prev.token.kind == TokenKind::Semicolon ||
       prev.token.kind == TokenKind::Comment || prev.token.kind == TokenKind::LParen ||
       prev.token.kind == TokenKind::LBrace)) {
    return true;
  }
  const Token *prevEnd = lastTokenInNode(prev);
  const Token *curStart = firstTokenInNode(nodes[index]);
  if (prevEnd == nullptr || curStart == nullptr) {
    return true;
  }
  return !text_filter::tokensAdjacent(*prevEnd, *curStart);
}

bool isCallParenAt(const std::vector<TokenTreeNode> &nodes, std::size_t openIndex) {
  if (openIndex == 0 || !nodes[openIndex].isGroup(TokenDelimiterKind::Paren)) {
    return false;
  }
  const TokenTreeNode &prev = nodes[openIndex - 1];
  const Token *prevTok = lastTokenInNode(prev);
  if (prevTok == nullptr || !text_filter::tokensAdjacent(*prevTok, nodes[openIndex].openToken())) {
    return false;
  }
  if (!prev.isLeaf() ||
      (prev.token.kind != TokenKind::Identifier && prev.token.kind != TokenKind::RAngle)) {
    return false;
  }
  const std::size_t after = skipCommentNodes(nodes, openIndex + 1);
  return after >= nodes.size() || !nodes[after].isGroup(TokenDelimiterKind::Brace);
}

bool isConstructionBraceAt(const std::vector<TokenTreeNode> &nodes, std::size_t openIndex) {
  if (openIndex == 0 || !nodes[openIndex].isGroup(TokenDelimiterKind::Brace)) {
    return false;
  }
  const TokenTreeNode &prev = nodes[openIndex - 1];
  const Token *prevTok = lastTokenInNode(prev);
  if (prevTok == nullptr || !text_filter::tokensAdjacent(*prevTok, nodes[openIndex].openToken())) {
    return false;
  }
  if (!prev.isLeaf()) {
    return false;
  }
  if (prev.token.kind == TokenKind::RAngle) {
    return true;
  }
  if (prev.token.kind != TokenKind::Identifier) {
    return false;
  }
  if (prev.token.text == "else") {
    return false;
  }
  if (openIndex >= 2 && nodes[openIndex - 2].isLeaf() &&
      (nodes[openIndex - 2].token.kind == TokenKind::KeywordNamespace ||
       (nodes[openIndex - 2].token.kind == TokenKind::Identifier &&
        nodes[openIndex - 2].token.text == "namespace"))) {
    return false;
  }
  return true;
}

bool scanLambdaEnvelopeAt(const std::vector<TokenTreeNode> &nodes,
                          std::size_t listIndex,
                          std::size_t &braceIndexOut) {
  if (listIndex >= nodes.size() || !nodes[listIndex].isGroup(TokenDelimiterKind::Bracket)) {
    return false;
  }
  std::size_t pos = skipCommentNodes(nodes, listIndex + 1);
  if (pos >= nodes.size()) {
    return false;
  }
  if (nodes[pos].isLeaf() && nodes[pos].token.kind == TokenKind::LAngle) {
    std::size_t closeAngle = 0;
    if (!scanBalancedAngleSpan(nodes, pos, closeAngle)) {
      return false;
    }
    pos = skipCommentNodes(nodes, closeAngle + 1);
  }
  if (pos >= nodes.size() || !nodes[pos].isGroup(TokenDelimiterKind::Paren)) {
    return false;
  }
  pos = skipCommentNodes(nodes, pos + 1);
  if (pos >= nodes.size() || !nodes[pos].isGroup(TokenDelimiterKind::Brace)) {
    return false;
  }
  braceIndexOut = pos;
  return true;
}

bool scanEnvelopeAfterListAt(const std::vector<TokenTreeNode> &nodes,
                             std::size_t start,
                             std::size_t &endIndexOut,
                             std::string &nameOut) {
  std::size_t pos = skipCommentNodes(nodes, start);
  if (pos >= nodes.size() || !nodes[pos].isLeaf() ||
      nodes[pos].token.kind != TokenKind::Identifier) {
    return false;
  }
  nameOut = nodes[pos].token.text;
  pos = skipCommentNodes(nodes, pos + 1);
  if (pos < nodes.size() && nodes[pos].isLeaf() && nodes[pos].token.kind == TokenKind::LAngle) {
    std::size_t closeAngle = 0;
    if (!scanBalancedAngleSpan(nodes, pos, closeAngle)) {
      return false;
    }
    pos = skipCommentNodes(nodes, closeAngle + 1);
  }
  if (pos >= nodes.size()) {
    return false;
  }
  if (nodes[pos].isGroup(TokenDelimiterKind::Brace)) {
    endIndexOut = pos;
    return true;
  }
  if (!nodes[pos].isGroup(TokenDelimiterKind::Paren)) {
    return false;
  }
  const std::size_t parenIndex = pos;
  const std::size_t afterParams = skipCommentNodes(nodes, parenIndex + 1);
  if (afterParams < nodes.size() && nodes[afterParams].isGroup(TokenDelimiterKind::Brace)) {
    endIndexOut = afterParams;
    return true;
  }
  endIndexOut = parenIndex;
  return true;
}

bool isBindingParamBracket(const std::vector<TokenTreeNode> &parenChildren, std::size_t index) {
  if (index >= parenChildren.size() || !parenChildren[index].isGroup(TokenDelimiterKind::Bracket)) {
    return false;
  }
  const std::vector<TokenTreeNode> &bracketNodes = parenChildren[index].children;
  std::size_t bPos = skipCommentNodes(bracketNodes, 0);
  if (bPos >= bracketNodes.size() || !bracketNodes[bPos].isLeaf() ||
      bracketNodes[bPos].token.kind != TokenKind::Identifier) {
    return true;
  }
  bPos = skipCommentNodes(bracketNodes, bPos + 1);
  if (bPos < bracketNodes.size()) {
    return true;
  }

  const std::size_t afterIdx = skipCommentNodes(parenChildren, index + 1);
  if (afterIdx >= parenChildren.size()) {
    return true;
  }
  const TokenTreeNode &after = parenChildren[afterIdx];
  if (after.isGroup()) {
    return true;
  }
  if (after.token.kind == TokenKind::Number || after.token.kind == TokenKind::String) {
    return false;
  }
  if (after.token.kind == TokenKind::Identifier) {
    if (after.token.text == "true" || after.token.text == "false") {
      return false;
    }
    const std::size_t followIdx = skipCommentNodes(parenChildren, afterIdx + 1);
    if (followIdx < parenChildren.size()) {
      const TokenTreeNode &follow = parenChildren[followIdx];
      if (follow.isGroup(TokenDelimiterKind::Paren) ||
          follow.isGroup(TokenDelimiterKind::Bracket)) {
        return false;
      }
      if (follow.isGroup(TokenDelimiterKind::Brace)) {
        return true;
      }
      if (follow.isLeaf() &&
          (follow.token.kind == TokenKind::Dot || follow.token.kind == TokenKind::LAngle ||
           follow.token.kind == TokenKind::LParen || follow.token.kind == TokenKind::LBracket)) {
        return false;
      }
      if (follow.isLeaf() && follow.token.kind == TokenKind::LBrace) {
        return true;
      }
    }
    return true;
  }
  return true;
}

bool isDefinitionParamList(const TokenTreeNode &parenGroup) {
  if (!parenGroup.isGroup(TokenDelimiterKind::Paren)) {
    return false;
  }
  bool sawContent = false;
  bool sawBinding = false;
  enum class DepthToken { LParen, Comma, Other };
  DepthToken prevAtDepth1 = DepthToken::LParen;

  const std::vector<TokenTreeNode> &children = parenGroup.children;
  for (std::size_t pos = 0; pos < children.size(); ++pos) {
    const TokenTreeNode &node = children[pos];
    if (node.isLeaf() && node.token.kind == TokenKind::Comment) {
      continue;
    }
    if (node.isLeaf() &&
        (node.token.kind == TokenKind::Comma || node.token.kind == TokenKind::Semicolon)) {
      prevAtDepth1 = DepthToken::Comma;
      continue;
    }
    if (node.isGroup(TokenDelimiterKind::Bracket)) {
      sawContent = true;
      if ((prevAtDepth1 == DepthToken::LParen || prevAtDepth1 == DepthToken::Comma) &&
          isBindingParamBracket(children, pos)) {
        sawBinding = true;
      }
      prevAtDepth1 = DepthToken::Other;
      continue;
    }
    sawContent = true;
    prevAtDepth1 = DepthToken::Other;
  }
  return sawBinding || !sawContent;
}

bool parseDefinitionBlockAt(const std::vector<TokenTreeNode> &nodes,
                            std::size_t start,
                            std::size_t &braceIndexOut,
                            std::string &nameOut) {
  std::size_t pos = skipCommentNodes(nodes, start);
  if (pos >= nodes.size() || !nodes[pos].isLeaf() ||
      nodes[pos].token.kind != TokenKind::Identifier) {
    return false;
  }
  const std::string &name = nodes[pos].token.text;
  if (isReservedKeywordName(name)) {
    return false;
  }
  pos = skipCommentNodes(nodes, pos + 1);
  if (pos < nodes.size() && nodes[pos].isLeaf() && nodes[pos].token.kind == TokenKind::LAngle) {
    std::size_t closeAngle = 0;
    if (!scanBalancedAngleSpan(nodes, pos, closeAngle)) {
      return false;
    }
    pos = skipCommentNodes(nodes, closeAngle + 1);
  }
  if (pos >= nodes.size() || !nodes[pos].isGroup(TokenDelimiterKind::Paren)) {
    return false;
  }
  if (!isDefinitionParamList(nodes[pos])) {
    return false;
  }
  pos = skipCommentNodes(nodes, pos + 1);
  if (pos >= nodes.size() || !nodes[pos].isGroup(TokenDelimiterKind::Brace)) {
    return false;
  }
  nameOut = name;
  braceIndexOut = pos;
  return true;
}

bool parseNamespaceBlockAt(const std::vector<TokenTreeNode> &nodes,
                           std::size_t start,
                           std::size_t &braceIndexOut,
                           std::string &nameOut) {
  if (start >= nodes.size() || !nodes[start].isLeaf()) {
    return false;
  }
  const Token &kw = nodes[start].token;
  if (kw.kind != TokenKind::KeywordNamespace &&
      !(kw.kind == TokenKind::Identifier && kw.text == "namespace")) {
    return false;
  }
  std::size_t pos = skipCommentNodes(nodes, start + 1);
  if (pos >= nodes.size() || !nodes[pos].isLeaf() ||
      nodes[pos].token.kind != TokenKind::Identifier) {
    return false;
  }
  const Token &nameTok = nodes[pos].token;
  if (nameTok.text.find('/') != std::string::npos) {
    return false;
  }
  if (pos + 1 < nodes.size() && nodes[pos + 1].isLeaf() &&
      nodes[pos + 1].token.kind == TokenKind::Slash &&
      text_filter::tokensAdjacent(nameTok, nodes[pos + 1].token)) {
    return false;
  }
  pos = skipCommentNodes(nodes, pos + 1);
  if (pos >= nodes.size() || !nodes[pos].isGroup(TokenDelimiterKind::Brace)) {
    return false;
  }
  nameOut = nameTok.text;
  braceIndexOut = pos;
  return true;
}

std::string appendPathSegment(const std::string &prefix, const std::string &name) {
  if (!name.empty() && name[0] == '/') {
    return name;
  }
  if (prefix.empty()) {
    return "/" + name;
  }
  return prefix + "/" + name;
}

bool scanLeadingTransformListNodes(const std::vector<TokenTreeNode> &nodes,
                                   std::vector<std::string> &out) {
  const std::size_t pos = skipCommentNodes(nodes, 0);
  if (pos >= nodes.size() || !nodes[pos].isGroup(TokenDelimiterKind::Bracket)) {
    return false;
  }
  std::size_t lambdaEnd = 0;
  if (scanLambdaEnvelopeAt(nodes, pos, lambdaEnd)) {
    return false;
  }
  out.clear();
  scanTransformEntries(nodes[pos].children, ListPhase::Auto, out);
  return true;
}

bool appendOperatorsInNodes(std::vector<TokenTreeNode> &nodes,
                            std::string &error,
                            bool inCallParens,
                            bool inConstructionBrace) {
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    TokenTreeNode &node = nodes[i];
    if (node.isolated) {
      continue;
    }
    if (node.isLeaf()) {
      if (node.token.kind == TokenKind::Invalid &&
          node.token.text == "unterminated block comment") {
        error = "unterminated block comment";
        return false;
      }
      if (node.token.kind == TokenKind::LBracket &&
          isTransformListBoundaryAt(nodes, i) && !inCallParens && !inConstructionBrace) {
        error = "unterminated transform list";
        return false;
      }
      continue;
    }

    if (node.delimiter == TokenDelimiterKind::Bracket) {
      if (isTransformListBoundaryAt(nodes, i)) {
        std::size_t lambdaEnd = 0;
        if (scanLambdaEnvelopeAt(nodes, i, lambdaEnd)) {
          continue;
        }
        if ((inCallParens || inConstructionBrace) && isArgumentLabelList(node)) {
          continue;
        }
        std::vector<std::string> listTransforms;
        scanTransformEntries(node.children, ListPhase::Auto, listTransforms);
        bool hasAppendOperators = false;
        bool hasOperators = false;
        for (const auto &name : listTransforms) {
          if (name == "append_operators") {
            hasAppendOperators = true;
          } else if (name == "operators") {
            hasOperators = true;
          }
        }
        if (hasAppendOperators && !hasOperators) {
          const Token *lastTok = lastTokenInNodes(node.children);
          const Token origin = lastTok != nullptr ? *lastTok : node.closeToken();
          const std::uint32_t insertOffset = node.closeToken().span.start;
          const std::uint32_t tag = std::max<std::uint32_t>(1u, node.openToken().span.start + 1u);
          node.children.push_back(makeLeafNode(makeSyntheticToken(
              TokenKind::Identifier, "operators", origin, insertOffset, insertOffset, tag)));
        }
      }
      continue;
    }

    const bool childInCallParens =
        (node.delimiter == TokenDelimiterKind::Paren) && isCallParenAt(nodes, i);
    const bool childInConstructionBrace =
        (node.delimiter == TokenDelimiterKind::Brace) && isConstructionBraceAt(nodes, i);
    if (!appendOperatorsInNodes(
            node.children, error, childInCallParens, childInConstructionBrace)) {
      return false;
    }
  }
  return true;
}

bool applyRoundFiltersToTree(std::vector<TokenTreeNode> &nodes,
                             const std::vector<std::string> &roundFilters,
                             std::string &error) {
  for (const auto &filter : roundFilters) {
    if (filter.empty()) {
      continue;
    }
    if (filter == "collections") {
      if (!applyCollectionsNodes(nodes, error)) {
        return false;
      }
    } else if (filter == "operators") {
      if (!applyUnaryOperatorsNodes(nodes, error)) {
        return false;
      }
      if (!applyOperatorsNodes(nodes, error, true)) {
        return false;
      }
    } else if (filter == "implicit-utf8") {
      if (!applyImplicitLiteralsNodes(nodes, true, false, error)) {
        return false;
      }
    } else if (filter == "implicit-i32") {
      if (!applyImplicitLiteralsNodes(nodes, false, true, error)) {
        return false;
      }
    } else if (filter == "append_operators") {
      if (!applyAppendOperatorsNodes(nodes, error)) {
        return false;
      }
    }
  }
  return true;
}

bool applyPerEnvelopeFilterPass(std::vector<TokenTreeNode> &input,
                                std::vector<TokenTreeNode> &output,
                                std::string &error,
                                const std::vector<std::string> &roundFilters,
                                const std::vector<std::string> &activeFilters,
                                const std::vector<TextTransformRule> &rules,
                                bool suppressLeadingOverride,
                                const std::string &baseNamespacePrefix,
                                const std::string &baseDefinitionPrefix,
                                bool allowExplicitRecursion,
                                const std::vector<std::string> &baseFilters);

// Scans `input` from `startIndex` into `out`, applying child envelopes; consumes the children of the
// groups it passes.
bool scanSequenceForEnvelopes(std::vector<TokenTreeNode> &input,
                              std::size_t startIndex,
                              std::vector<TokenTreeNode> &out,
                              std::string &error,
                              const std::vector<std::string> &roundFilters,
                              const std::vector<std::string> &activeFilters,
                              const std::vector<TextTransformRule> &rules,
                              bool inBodyContext,
                              bool inCallParens,
                              bool inConstructionBrace,
                              const std::string &namespacePrefix,
                              const std::string &definitionPrefix,
                              bool allowExplicitRecursion,
                              const std::vector<std::string> &baseFilters) {
  const bool lambdasJoinCalls = filtersEqual(activeFilters, baseFilters);
  if (startIndex < input.size()) {
    out.reserve(out.size() + (input.size() - startIndex));
  }
  std::size_t i = startIndex;
  while (i < input.size()) {
    const TokenTreeNode &node = input[i];

    // Namespace blocks extend the namespace prefix without changing envelope depth (`inBodyContext`
    // stays as the enclosing scope's value, mirroring `parseNamespaceBlock` at top level).
    if (node.isLeaf() && !inBodyContext) {
      std::size_t nsBraceIndex = 0;
      std::string nsName;
      if (parseNamespaceBlockAt(input, i, nsBraceIndex, nsName)) {
        for (std::size_t k = i; k < nsBraceIndex; ++k) {
          out.push_back(takeScannedNode(input[k]));
        }
        TokenTreeNode nsBrace = copyGroupShell(input[nsBraceIndex]);
        std::vector<TokenTreeNode> nsBody = std::move(input[nsBraceIndex].children);
        std::vector<TokenTreeNode> scannedChildren;
        if (!scanSequenceForEnvelopes(nsBody,
                                      0,
                                      scannedChildren,
                                      error,
                                      roundFilters,
                                      activeFilters,
                                      rules,
                                      false,
                                      false,
                                      false,
                                      appendPathSegment(namespacePrefix, nsName),
                                      definitionPrefix,
                                      allowExplicitRecursion,
                                      baseFilters)) {
          return false;
        }
        std::vector<TokenTreeNode>().swap(nsBody);
        nsBrace.children = std::move(scannedChildren);
        out.push_back(std::move(nsBrace));
        i = nsBraceIndex + 1;
        continue;
      }
    }

    auto processChildEnvelope = [&](std::size_t envStart,
                                    std::size_t envEnd,
                                    const std::string &envelopeName,
                                    const std::vector<std::string> &explicitTransforms,
                                    bool envelopeIsDefinition,
                                    bool envelopeIsLambda,
                                    const std::string &definitionFullPath) -> bool {
      std::vector<TokenTreeNode> envelopeSlice;
      envelopeSlice.reserve(envEnd - envStart + 1);
      for (std::size_t k = envStart; k <= envEnd; ++k) {
        envelopeSlice.push_back(takeScannedNode(input[k]));
      }

      const std::vector<std::string> *autoFilters = &activeFilters;
      if (envelopeIsDefinition || envelopeIsLambda) {
        autoFilters = &baseFilters;
      }
      if (!rules.empty() && !envelopeIsLambda) {
        const std::string &effectiveDefBase =
            definitionPrefix.empty() ? namespacePrefix : definitionPrefix;
        const std::string &lookupBase = envelopeIsDefinition ? effectiveDefBase : namespacePrefix;
        const std::string fullPath = appendPathSegment(lookupBase, envelopeName);
        if (const auto *ruleFilters = selectRuleTransforms(rules, fullPath)) {
          autoFilters = ruleFilters;
        }
      }
      const std::vector<std::string> &envelopeFilters =
          explicitTransforms.empty() ? *autoFilters : explicitTransforms;
      const bool inheritsFilters = filtersEqual(envelopeFilters, activeFilters);
      const std::string &nextDefPrefix =
          envelopeIsDefinition ? definitionFullPath : definitionPrefix;

      std::vector<TokenTreeNode> filteredEnvelope;
      if (inheritsFilters) {
        if (!applyPerEnvelopeFilterPass(envelopeSlice,
                                        filteredEnvelope,
                                        error,
                                        roundFilters,
                                        envelopeFilters,
                                        rules,
                                        true,
                                        namespacePrefix,
                                        nextDefPrefix,
                                        allowExplicitRecursion,
                                        baseFilters)) {
          return false;
        }
        for (TokenTreeNode &childOut : filteredEnvelope) {
          childOut.isolated = true;
          out.push_back(std::move(childOut));
        }
      } else if (allowExplicitRecursion) {
        if (!applyPerEnvelopeNodes(envelopeSlice,
                                   filteredEnvelope,
                                   error,
                                   envelopeFilters,
                                   rules,
                                   true,
                                   namespacePrefix,
                                   nextDefPrefix,
                                   baseFilters)) {
          return false;
        }
        for (TokenTreeNode &childOut : filteredEnvelope) {
          childOut.isolated = true;
          out.push_back(std::move(childOut));
        }
      } else {
        for (TokenTreeNode &childOut : envelopeSlice) {
          childOut.isolated = true;
          out.push_back(std::move(childOut));
        }
      }
      i = envEnd + 1;
      return true;
    };

    // Transform list / lambda starting with `[...]`.
    if (node.isGroup(TokenDelimiterKind::Bracket) && isTransformListBoundaryAt(input, i)) {
      std::size_t lambdaBraceIdx = 0;
      if (scanLambdaEnvelopeAt(input, i, lambdaBraceIdx)) {
        if (inCallParens && lambdasJoinCalls) {
          for (std::size_t k = i; k < lambdaBraceIdx; ++k) {
            out.push_back(takeScannedNode(input[k]));
          }
          TokenTreeNode lambdaBrace = copyGroupShell(input[lambdaBraceIdx]);
          std::vector<TokenTreeNode> lambdaBody = std::move(input[lambdaBraceIdx].children);
          std::vector<TokenTreeNode> scannedChildren;
          if (!scanSequenceForEnvelopes(lambdaBody,
                                        0,
                                        scannedChildren,
                                        error,
                                        roundFilters,
                                        activeFilters,
                                        rules,
                                        true,
                                        false,
                                        false,
                                        namespacePrefix,
                                        definitionPrefix,
                                        allowExplicitRecursion,
                                        baseFilters)) {
            return false;
          }
          std::vector<TokenTreeNode>().swap(lambdaBody);
          lambdaBrace.children = std::move(scannedChildren);
          out.push_back(std::move(lambdaBrace));
          i = lambdaBraceIdx + 1;
          continue;
        }
        std::vector<std::string> explicitTransforms;
        scanTransformEntries(node.children, ListPhase::Auto, explicitTransforms);
        if (!processChildEnvelope(i, lambdaBraceIdx, "", explicitTransforms, false, true, "")) {
          return false;
        }
        continue;
      }
      const bool argLabel =
          (inCallParens || inConstructionBrace) && isArgumentLabelList(node);
      if (!argLabel) {
        std::size_t envEnd = 0;
        std::string envName;
        if (scanEnvelopeAfterListAt(input, i + 1, envEnd, envName)) {
          std::vector<std::string> explicitTransforms;
          scanTransformEntries(node.children, ListPhase::Auto, explicitTransforms);
          std::size_t defBrace = 0;
          std::string defName;
          const bool isDef = parseDefinitionBlockAt(input, i + 1, defBrace, defName);
          const std::string &effectiveDefBase =
              definitionPrefix.empty() ? namespacePrefix : definitionPrefix;
          const std::string defFullPath =
              isDef ? appendPathSegment(effectiveDefBase, defName) : "";
          if (!processChildEnvelope(
                  i, envEnd, envName, explicitTransforms, isDef, false, defFullPath)) {
            return false;
          }
          continue;
        }
      }
    }

    // Bare definition or (when not inside a body) bare execution without a leading `[...]`.
    if (node.isLeaf() && node.token.kind == TokenKind::Identifier &&
        !isReservedKeywordName(node.token.text)) {
      std::size_t defBrace = 0;
      std::string defName;
      if (parseDefinitionBlockAt(input, i, defBrace, defName)) {
        const std::string &effectiveDefBase =
            definitionPrefix.empty() ? namespacePrefix : definitionPrefix;
        const std::string defFullPath = appendPathSegment(effectiveDefBase, defName);
        if (!processChildEnvelope(i, defBrace, defName, {}, true, false, defFullPath)) {
          return false;
        }
        continue;
      }
      if (!inBodyContext) {
        std::size_t envEnd = 0;
        std::string envName;
        if (scanEnvelopeAfterListAt(input, i, envEnd, envName)) {
          if (!processChildEnvelope(i, envEnd, envName, {}, false, false, "")) {
            return false;
          }
          continue;
        }
      }
    }

    if (node.isGroup()) {
      const bool childCallParens =
          (node.delimiter == TokenDelimiterKind::Paren) && isCallParenAt(input, i);
      const bool childConstructBrace =
          (node.delimiter == TokenDelimiterKind::Brace) && isConstructionBraceAt(input, i);
      TokenTreeNode copy = copyGroupShell(node);
      std::vector<TokenTreeNode> groupChildren = std::move(input[i].children);
      std::vector<TokenTreeNode> scannedChildren;
      if (!scanSequenceForEnvelopes(groupChildren,
                                    0,
                                    scannedChildren,
                                    error,
                                    roundFilters,
                                    activeFilters,
                                    rules,
                                    inBodyContext,
                                    childCallParens,
                                    childConstructBrace,
                                    namespacePrefix,
                                    definitionPrefix,
                                    allowExplicitRecursion,
                                    baseFilters)) {
        return false;
      }
      std::vector<TokenTreeNode>().swap(groupChildren);
      copy.children = std::move(scannedChildren);
      out.push_back(std::move(copy));
      ++i;
      continue;
    }

    out.push_back(node);
    ++i;
  }
  return true;
}

bool applyPerEnvelopeFilterPass(std::vector<TokenTreeNode> &input,
                                std::vector<TokenTreeNode> &output,
                                std::string &error,
                                const std::vector<std::string> &roundFilters,
                                const std::vector<std::string> &activeFilters,
                                const std::vector<TextTransformRule> &rules,
                                bool suppressLeadingOverride,
                                const std::string &baseNamespacePrefix,
                                const std::string &baseDefinitionPrefix,
                                bool allowExplicitRecursion,
                                const std::vector<std::string> &baseFilters) {
  output.clear();
  std::vector<TokenTreeNode> flatWork;
  flatWork.reserve(input.size());

  const std::string &effectiveDefPrefix =
      baseDefinitionPrefix.empty() ? baseNamespacePrefix : baseDefinitionPrefix;
  std::size_t startIdx = 0;

  if (suppressLeadingOverride && !input.empty()) {
    std::size_t k = 0;
    std::size_t lambdaBrace = 0;
    if (input[0].isGroup(TokenDelimiterKind::Bracket) &&
        scanLambdaEnvelopeAt(input, 0, lambdaBrace)) {
      for (; k < lambdaBrace; ++k) {
        flatWork.push_back(input[k]);
      }
      TokenTreeNode &braceCopySource = input[lambdaBrace];
      TokenTreeNode braceCopy = copyGroupShell(braceCopySource);
      std::vector<TokenTreeNode> scannedChildren;
      if (!scanSequenceForEnvelopes(braceCopySource.children,
                                    0,
                                    scannedChildren,
                                    error,
                                    roundFilters,
                                    activeFilters,
                                    rules,
                                    true,
                                    false,
                                    false,
                                    baseNamespacePrefix,
                                    effectiveDefPrefix,
                                    allowExplicitRecursion,
                                    baseFilters)) {
        return false;
      }
      std::vector<TokenTreeNode>().swap(braceCopySource.children);
      braceCopy.children = std::move(scannedChildren);
      flatWork.push_back(std::move(braceCopy));
      startIdx = lambdaBrace + 1;
    } else {
      if (input[0].isGroup(TokenDelimiterKind::Bracket)) {
        flatWork.push_back(input[0]);
        k = 1;
      }
      while (k < input.size() && input[k].isLeaf() && input[k].token.kind == TokenKind::Comment) {
        flatWork.push_back(input[k]);
        ++k;
      }
      if (k < input.size() && input[k].isLeaf() && input[k].token.kind == TokenKind::Identifier) {
        flatWork.push_back(input[k]);
        ++k;
        while (k < input.size() && input[k].isLeaf() && input[k].token.kind == TokenKind::Comment) {
          flatWork.push_back(input[k]);
          ++k;
        }
        if (k < input.size() && input[k].isLeaf() && input[k].token.kind == TokenKind::LAngle) {
          std::size_t closeAngle = 0;
          if (scanBalancedAngleSpan(input, k, closeAngle)) {
            for (std::size_t j = k; j <= closeAngle; ++j) {
              flatWork.push_back(input[j]);
            }
            k = skipCommentNodes(input, closeAngle + 1);
          }
        }
        if (k < input.size() && input[k].isGroup(TokenDelimiterKind::Paren)) {
          const std::size_t parenIdx = k;
          const std::size_t afterParen = skipCommentNodes(input, parenIdx + 1);
          if (afterParen < input.size() && input[afterParen].isGroup(TokenDelimiterKind::Brace)) {
            for (std::size_t j = k; j < afterParen; ++j) {
              flatWork.push_back(input[j]);
            }
            TokenTreeNode &braceCopySource = input[afterParen];
            TokenTreeNode braceCopy = copyGroupShell(braceCopySource);
            std::vector<TokenTreeNode> scannedChildren;
            if (!scanSequenceForEnvelopes(braceCopySource.children,
                                          0,
                                          scannedChildren,
                                          error,
                                          roundFilters,
                                          activeFilters,
                                          rules,
                                          true,
                                          false,
                                          false,
                                          baseNamespacePrefix,
                                          effectiveDefPrefix,
                                          allowExplicitRecursion,
                                          baseFilters)) {
              return false;
            }
            std::vector<TokenTreeNode>().swap(braceCopySource.children);
            braceCopy.children = std::move(scannedChildren);
            flatWork.push_back(std::move(braceCopy));
            startIdx = afterParen + 1;
          } else {
            TokenTreeNode &parenCopySource = input[parenIdx];
            TokenTreeNode parenCopy = copyGroupShell(parenCopySource);
            std::vector<TokenTreeNode> scannedChildren;
            if (!scanSequenceForEnvelopes(parenCopySource.children,
                                          0,
                                          scannedChildren,
                                          error,
                                          roundFilters,
                                          activeFilters,
                                          rules,
                                          true,
                                          true,
                                          false,
                                          baseNamespacePrefix,
                                          effectiveDefPrefix,
                                          allowExplicitRecursion,
                                          baseFilters)) {
              return false;
            }
            std::vector<TokenTreeNode>().swap(parenCopySource.children);
            parenCopy.children = std::move(scannedChildren);
            flatWork.push_back(std::move(parenCopy));
            startIdx = parenIdx + 1;
          }
        } else if (k < input.size() && input[k].isGroup(TokenDelimiterKind::Brace)) {
          TokenTreeNode &braceCopySource = input[k];
          TokenTreeNode braceCopy = copyGroupShell(braceCopySource);
          std::vector<TokenTreeNode> scannedChildren;
          if (!scanSequenceForEnvelopes(braceCopySource.children,
                                        0,
                                        scannedChildren,
                                        error,
                                        roundFilters,
                                        activeFilters,
                                        rules,
                                        true,
                                        false,
                                        false,
                                        baseNamespacePrefix,
                                        effectiveDefPrefix,
                                        allowExplicitRecursion,
                                        baseFilters)) {
            return false;
          }
          std::vector<TokenTreeNode>().swap(braceCopySource.children);
          braceCopy.children = std::move(scannedChildren);
          flatWork.push_back(std::move(braceCopy));
          startIdx = k + 1;
        } else {
          flatWork.clear();
          if (input[0].isGroup(TokenDelimiterKind::Bracket)) {
            flatWork.push_back(input[0]);
            startIdx = 1;
          } else {
            flatWork.push_back(input[0]);
            startIdx = 1;
          }
        }
      } else {
        flatWork.push_back(input[0]);
        startIdx = 1;
      }
    }
  }

  if (startIdx < input.size()) {
    if (!scanSequenceForEnvelopes(input,
                                  startIdx,
                                  flatWork,
                                  error,
                                  roundFilters,
                                  activeFilters,
                                  rules,
                                  suppressLeadingOverride,
                                  false,
                                  false,
                                  baseNamespacePrefix,
                                  effectiveDefPrefix,
                                  allowExplicitRecursion,
                                  baseFilters)) {
      return false;
    }
  }

  if (!roundFilters.empty()) {
    if (!applyRoundFiltersToTree(flatWork, roundFilters, error)) {
      return false;
    }
  }
  clearIsolationFlags(flatWork);
  output = std::move(flatWork);
  return true;
}

} // namespace

bool applyAppendOperatorsNodes(std::vector<TokenTreeNode> &nodes, std::string &error) {
  error.clear();
  if (hasUnterminatedBlockComment(nodes)) {
    error = "unterminated block comment";
    return false;
  }
  return appendOperatorsInNodes(nodes, error, false, false);
}

bool applyPerEnvelopeNodes(std::vector<TokenTreeNode> &input,
                           std::vector<TokenTreeNode> &output,
                           std::string &error,
                           const std::vector<std::string> &filters,
                           const std::vector<TextTransformRule> &rules,
                           bool suppressLeadingOverride,
                           const std::string &baseNamespacePrefix,
                           const std::string &baseDefinitionPrefix,
                           const std::vector<std::string> &baseFilters) {
  std::vector<std::string> activeFilters = filters;
  if (activeFilters.empty()) {
    return applyPerEnvelopeFilterPass(input,
                                      output,
                                      error,
                                      activeFilters,
                                      activeFilters,
                                      rules,
                                      suppressLeadingOverride,
                                      baseNamespacePrefix,
                                      baseDefinitionPrefix,
                                      true,
                                      baseFilters);
  }

  std::unordered_set<std::string> applied;
  // The first round reads `input` directly; later rounds read the previous round's output.
  std::vector<TokenTreeNode> current;
  std::vector<TokenTreeNode> *roundInput = &input;
  bool allowExplicitRecursion = true;
  std::size_t consideredCount = 0;
  while (consideredCount < activeFilters.size()) {
    std::vector<std::string> roundFilters;
    for (std::size_t i = consideredCount; i < activeFilters.size(); ++i) {
      if (applied.insert(activeFilters[i]).second) {
        roundFilters.push_back(activeFilters[i]);
      }
    }
    consideredCount = activeFilters.size();
    if (roundFilters.empty()) {
      continue;
    }
    std::vector<TokenTreeNode> next;
    if (!applyPerEnvelopeFilterPass(*roundInput,
                                    next,
                                    error,
                                    roundFilters,
                                    activeFilters,
                                    rules,
                                    suppressLeadingOverride,
                                    baseNamespacePrefix,
                                    baseDefinitionPrefix,
                                    allowExplicitRecursion,
                                    baseFilters)) {
      return false;
    }
    // A round consumes its input; free it before the next round reads this one's output.
    std::vector<TokenTreeNode>().swap(*roundInput);
    current = std::move(next);
    roundInput = &current;
    allowExplicitRecursion = false;
    std::vector<std::string> listTransforms;
    if (scanLeadingTransformListNodes(current, listTransforms)) {
      for (const auto &name : listTransforms) {
        if (applied.find(name) != applied.end()) {
          continue;
        }
        if (!containsFilterName(activeFilters, name)) {
          activeFilters.push_back(name);
        }
      }
    }
  }
  if (roundInput == &input) {
    output = std::move(input);
  } else {
    output = std::move(current);
  }
  return true;
}

} // namespace primec::text_filter_detail
