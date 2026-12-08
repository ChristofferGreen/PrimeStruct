#include "TextFilterTokenTreePasses.h"
#include "primec/testing/TextFilterHelpers.h"

#include <utility>

namespace primec::text_filter_detail {
namespace {

bool isPrefixKeywordNonOperand(const Token &tok) {
  if (tok.kind == TokenKind::KeywordImport || tok.kind == TokenKind::KeywordNamespace) {
    return true;
  }
  if (tok.kind != TokenKind::Identifier) {
    return false;
  }
  return tok.text == "return" || tok.text == "import" || tok.text == "namespace" ||
         tok.text == "if" || tok.text == "else" || tok.text == "for" || tok.text == "while" ||
         tok.text == "loop";
}

bool isUnaryPrefixPositionAt(const std::vector<TokenTreeNode> &outNodes, const Token &opToken) {
  if (outNodes.empty()) {
    return true;
  }
  const TokenTreeNode &prev = outNodes.back();
  if (prev.isLeaf() && prev.token.kind == TokenKind::Comment) {
    return true;
  }
  const Token *prevEnd = lastTokenInNode(prev);
  if (prevEnd == nullptr || !text_filter::tokensAdjacent(*prevEnd, opToken)) {
    return true;
  }
  if (prev.isGroup()) {
    return false;
  }
  switch (prev.token.kind) {
  case TokenKind::Identifier:
  case TokenKind::Number:
  case TokenKind::String:
  case TokenKind::Question:
    return false;
  default:
    return true;
  }
}

bool canStartRightUnaryOperand(const TokenTreeNode &node) {
  if (node.isGroup()) {
    return true;
  }
  switch (node.token.kind) {
  case TokenKind::Identifier:
  case TokenKind::Number:
  case TokenKind::String:
    return true;
  default:
    return false;
  }
}

bool isLeftMutationOperandEnd(const TokenTreeNode &node) {
  if (node.isGroup()) {
    return true;
  }
  switch (node.token.kind) {
  case TokenKind::Identifier:
  case TokenKind::Number:
  case TokenKind::String:
    return true;
  default:
    return false;
  }
}

TokenTreeNode makeUnaryCallNode(const char *callName,
                                const Token &opOrigin,
                                std::uint32_t rawStart,
                                std::uint32_t rawEnd,
                                std::vector<TokenTreeNode> operandNodes,
                                std::vector<TokenTreeNode> &outHeadAndGroup) {
  const std::uint32_t expandedTag = opOrigin.span.start + 1u;
  outHeadAndGroup.push_back(makeLeafNode(makeSyntheticToken(
      TokenKind::Identifier, callName, opOrigin, rawStart, rawStart, expandedTag)));
  Token openParen =
      makeSyntheticToken(TokenKind::LParen, "(", opOrigin, rawStart, rawStart, expandedTag);
  Token closeParen =
      makeSyntheticToken(TokenKind::RParen, ")", opOrigin, rawEnd, rawEnd, expandedTag);
  return makeGroupNode(TokenDelimiterKind::Paren,
                       std::move(openParen),
                       std::move(operandNodes),
                       std::move(closeParen));
}

void emitUnaryCall(const char *callName,
                   const Token &opOrigin,
                   std::uint32_t rawStart,
                   std::uint32_t rawEnd,
                   std::vector<TokenTreeNode> operandNodes,
                   std::vector<TokenTreeNode> &out) {
  TokenTreeNode group =
      makeUnaryCallNode(callName, opOrigin, rawStart, rawEnd, std::move(operandNodes), out);
  out.push_back(std::move(group));
}

// Moves the postfix chain that continues `operand` out of `nodes`; once a rewrite has an operand it
// always completes, so the moved nodes are never read again.
bool extendPostfixOperandChain(std::vector<TokenTreeNode> &nodes,
                               std::size_t &index,
                               std::vector<TokenTreeNode> &operand,
                               bool allowBraceConstruction,
                               std::string &error) {
  while (index < nodes.size()) {
    const Token *prevEnd = lastTokenInNode(operand.back());
    if (prevEnd == nullptr) {
      break;
    }
    const TokenTreeNode &next = nodes[index];
    if (next.isolated) {
      break;
    }
    const Token *nextStart = firstTokenInNode(next);
    if (nextStart == nullptr || !text_filter::tokensAdjacent(*prevEnd, *nextStart)) {
      break;
    }
    if (next.isGroup()) {
      if (next.delimiter == TokenDelimiterKind::Paren ||
          next.delimiter == TokenDelimiterKind::Bracket ||
          (allowBraceConstruction && next.delimiter == TokenDelimiterKind::Brace)) {
        TokenTreeNode group = std::move(nodes[index]);
        if (!applyUnaryOperatorsNodes(group.children, error)) {
          return false;
        }
        operand.push_back(std::move(group));
        ++index;
        continue;
      }
      break;
    }
    if (next.token.kind == TokenKind::Question) {
      operand.push_back(std::move(nodes[index]));
      ++index;
      continue;
    }
    if (next.token.kind == TokenKind::Dot && index + 1 < nodes.size() &&
        nodes[index + 1].isLeaf() && nodes[index + 1].token.kind == TokenKind::Identifier &&
        text_filter::tokensAdjacent(next.token, nodes[index + 1].token)) {
      operand.push_back(std::move(nodes[index]));
      operand.push_back(std::move(nodes[index + 1]));
      index += 2;
      continue;
    }
    if (next.token.kind == TokenKind::LAngle) {
      std::size_t closeAngle = 0;
      if (text_filter::looksLikeTemplateList(nodes, index, &closeAngle)) {
        for (std::size_t k = index; k <= closeAngle; ++k) {
          operand.push_back(std::move(nodes[k]));
        }
        index = closeAngle + 1;
        continue;
      }
    }
    break;
  }
  return true;
}

bool popLeftMutationOperand(std::vector<TokenTreeNode> &out,
                            std::vector<TokenTreeNode> &operandOut) {
  if (out.empty() || !isLeftMutationOperandEnd(out.back())) {
    return false;
  }
  std::size_t startIdx = out.size() - 1;
  while (startIdx > 0) {
    const TokenTreeNode &cur = out[startIdx];
    const TokenTreeNode &prev = out[startIdx - 1];
    const Token *prevEnd = lastTokenInNode(prev);
    const Token *curStart = firstTokenInNode(cur);
    if (prevEnd == nullptr || curStart == nullptr ||
        !text_filter::tokensAdjacent(*prevEnd, *curStart)) {
      break;
    }
    if (cur.isGroup()) {
      if (prev.isLeaf() && prev.token.kind == TokenKind::Identifier &&
          !isPrefixKeywordNonOperand(prev.token)) {
        --startIdx;
        continue;
      }
      if (prev.isLeaf() && prev.token.kind == TokenKind::RAngle) {
        std::size_t angleScan = startIdx - 1;
        bool matched = false;
        int depth = 1;
        while (angleScan > 0) {
          --angleScan;
          if (out[angleScan].isLeaf()) {
            if (out[angleScan].token.kind == TokenKind::RAngle) {
              ++depth;
            } else if (out[angleScan].token.kind == TokenKind::LAngle && --depth == 0) {
              matched = true;
              break;
            }
          }
        }
        if (matched && angleScan > 0 && out[angleScan - 1].isLeaf() &&
            out[angleScan - 1].token.kind == TokenKind::Identifier) {
          startIdx = angleScan - 1;
          continue;
        }
      }
      break;
    }
    if (cur.token.kind == TokenKind::Identifier && prev.isLeaf() &&
        prev.token.kind == TokenKind::Dot && startIdx >= 2) {
      const Token *beforeDotEnd = lastTokenInNode(out[startIdx - 2]);
      if (beforeDotEnd != nullptr && text_filter::tokensAdjacent(*beforeDotEnd, prev.token)) {
        startIdx -= 2;
        continue;
      }
    }
    if (cur.token.kind == TokenKind::Dot && prev.isGroup()) {
      --startIdx;
      continue;
    }
    if (cur.token.kind == TokenKind::Question) {
      --startIdx;
      continue;
    }
    break;
  }
  operandOut.assign(std::make_move_iterator(out.begin() + static_cast<std::ptrdiff_t>(startIdx)),
                    std::make_move_iterator(out.end()));
  out.erase(out.begin() + static_cast<std::ptrdiff_t>(startIdx), out.end());
  return true;
}

bool tryRewriteMutation(std::vector<TokenTreeNode> &nodes,
                        std::size_t &index,
                        std::vector<TokenTreeNode> &out,
                        TokenKind opKind,
                        const char *callName,
                        std::string &error) {
  if (index + 1 >= nodes.size() || !nodes[index].isLeaf() || !nodes[index + 1].isLeaf() ||
      nodes[index].isolated || nodes[index + 1].isolated) {
    return false;
  }
  const Token &op1 = nodes[index].token;
  const Token &op2 = nodes[index + 1].token;
  if (op1.kind != opKind || op2.kind != opKind || !text_filter::tokensAdjacent(op1, op2)) {
    return false;
  }

  if (isUnaryPrefixPositionAt(out, op1)) {
    if (index + 2 >= nodes.size() || nodes[index + 2].isolated) {
      return false;
    }
    TokenTreeNode &rightNode = nodes[index + 2];
    const Token *rightFirst = firstTokenInNode(rightNode);
    if (rightFirst == nullptr || !text_filter::tokensAdjacent(op2, *rightFirst)) {
      return false;
    }
    if (rightNode.isGroup(TokenDelimiterKind::Paren)) {
      std::size_t afterGroup = index + 3;
      std::vector<TokenTreeNode> chain;
      TokenTreeNode paren = std::move(rightNode);
      if (!applyUnaryOperatorsNodes(paren.children, error)) {
        return false;
      }
      chain.push_back(std::move(paren));
      if (!extendPostfixOperandChain(nodes, afterGroup, chain, false, error)) {
        return false;
      }
      if (chain.size() == 1) {
        out.push_back(makeLeafNode(makeSyntheticToken(TokenKind::Identifier,
                                                      callName,
                                                      op1,
                                                      op1.span.start,
                                                      op2.span.end,
                                                      op1.span.start + 1u)));
        out.push_back(std::move(chain.front()));
        index = afterGroup - 1;
        return true;
      }
      const Token *endTok = lastTokenInNodes(chain);
      emitUnaryCall(callName, op1, op1.span.start, endTok->span.end, std::move(chain), out);
      index = afterGroup - 1;
      return true;
    }
    if (!rightNode.isLeaf() || !canStartRightUnaryOperand(rightNode)) {
      return false;
    }
    std::vector<TokenTreeNode> operand;
    operand.push_back(std::move(rightNode));
    std::size_t afterOperand = index + 3;
    if (!extendPostfixOperandChain(nodes, afterOperand, operand, false, error)) {
      return false;
    }
    const Token *endTok = lastTokenInNodes(operand);
    emitUnaryCall(callName, op1, op1.span.start, endTok->span.end, std::move(operand), out);
    index = afterOperand - 1;
    return true;
  }

  if (out.empty()) {
    return false;
  }
  const Token *prevEnd = lastTokenInNode(out.back());
  if (prevEnd == nullptr || !text_filter::tokensAdjacent(*prevEnd, op1)) {
    return false;
  }
  if (index + 2 < nodes.size() && !nodes[index + 2].isolated) {
    const Token *afterStart = firstTokenInNode(nodes[index + 2]);
    if (afterStart != nullptr && text_filter::tokensAdjacent(op2, *afterStart) &&
        canStartRightUnaryOperand(nodes[index + 2])) {
      return false;
    }
  }
  std::vector<TokenTreeNode> leftOperand;
  if (!popLeftMutationOperand(out, leftOperand)) {
    return false;
  }
  const Token *leftStart = firstTokenInNodes(leftOperand);
  const std::uint32_t rawStart = leftStart != nullptr ? leftStart->span.start : op1.span.start;
  const Token origin = leftStart != nullptr ? *leftStart : op1;
  leftOperand = text_filter::stripOuterParenGroup(std::move(leftOperand));
  emitUnaryCall(callName, origin, rawStart, op2.span.end, std::move(leftOperand), out);
  index += 1;
  return true;
}

bool tryRewriteNot(std::vector<TokenTreeNode> &nodes,
                   std::size_t &index,
                   std::vector<TokenTreeNode> &out,
                   std::string &error) {
  if (!nodes[index].isLeaf() || nodes[index].token.kind != TokenKind::Bang) {
    return false;
  }
  const Token &firstBang = nodes[index].token;
  if (!out.empty() && out.back().isLeaf() &&
      (out.back().token.kind == TokenKind::Identifier ||
       out.back().token.kind == TokenKind::Number) &&
      text_filter::tokensAdjacent(out.back().token, firstBang)) {
    return false;
  }
  if (index + 1 < nodes.size() && nodes[index + 1].isLeaf() &&
      nodes[index + 1].token.kind == TokenKind::Equal &&
      text_filter::tokensAdjacent(firstBang, nodes[index + 1].token)) {
    return false;
  }

  std::size_t bangEnd = index;
  while (bangEnd + 1 < nodes.size() && !nodes[bangEnd + 1].isolated &&
         nodes[bangEnd + 1].isLeaf() && nodes[bangEnd + 1].token.kind == TokenKind::Bang &&
         text_filter::tokensAdjacent(nodes[bangEnd].token, nodes[bangEnd + 1].token)) {
    if (bangEnd + 2 < nodes.size() && !nodes[bangEnd + 2].isolated && nodes[bangEnd + 2].isLeaf() &&
        nodes[bangEnd + 2].token.kind == TokenKind::Equal &&
        text_filter::tokensAdjacent(nodes[bangEnd + 1].token, nodes[bangEnd + 2].token)) {
      break;
    }
    ++bangEnd;
  }
  const std::size_t rightStart = bangEnd + 1;
  if (rightStart >= nodes.size() || nodes[rightStart].isolated) {
    return false;
  }
  const Token &lastBang = nodes[bangEnd].token;
  const Token *rightFirst = firstTokenInNode(nodes[rightStart]);
  if (rightFirst == nullptr || !text_filter::tokensAdjacent(lastBang, *rightFirst)) {
    return false;
  }

  std::vector<TokenTreeNode> operand;
  std::size_t afterOperand = rightStart;
  // The end of the last source node of the operand, read before the operand loses its outer parens.
  std::uint32_t operandSourceEnd = 0;
  if (nodes[rightStart].isLeaf() && nodes[rightStart].token.kind == TokenKind::Minus) {
    if (rightStart + 1 >= nodes.size() || nodes[rightStart + 1].isolated) {
      return false;
    }
    const Token *afterMinusFirst = firstTokenInNode(nodes[rightStart + 1]);
    if (afterMinusFirst == nullptr ||
        !text_filter::tokensAdjacent(nodes[rightStart].token, *afterMinusFirst) ||
        (!nodes[rightStart + 1].isGroup(TokenDelimiterKind::Paren) &&
         (!nodes[rightStart + 1].isLeaf() ||
          nodes[rightStart + 1].token.kind != TokenKind::Identifier))) {
      return false;
    }
    std::vector<TokenTreeNode> innerSlice;
    afterOperand = rightStart + 2;
    if (nodes[rightStart + 1].isGroup(TokenDelimiterKind::Paren)) {
      TokenTreeNode paren = std::move(nodes[rightStart + 1]);
      if (!applyUnaryOperatorsNodes(paren.children, error)) {
        return false;
      }
      innerSlice.push_back(std::move(paren));
    } else {
      innerSlice.push_back(std::move(nodes[rightStart + 1]));
    }
    if (!extendPostfixOperandChain(nodes, afterOperand, innerSlice, true, error)) {
      return false;
    }
    operandSourceEnd = lastTokenInNode(innerSlice.back())->span.end;
    const Token *innerEnd = lastTokenInNodes(innerSlice);
    const std::uint32_t negateEnd =
        innerEnd != nullptr ? innerEnd->span.end : nodes[rightStart].token.span.end;
    innerSlice = text_filter::stripOuterParenGroup(std::move(innerSlice));
    emitUnaryCall("negate",
                  nodes[rightStart].token,
                  nodes[rightStart].token.span.start,
                  negateEnd,
                  std::move(innerSlice),
                  operand);
  } else {
    if (!canStartRightUnaryOperand(nodes[rightStart])) {
      return false;
    }
    if (nodes[rightStart].isGroup()) {
      TokenTreeNode group = std::move(nodes[rightStart]);
      if (!applyUnaryOperatorsNodes(group.children, error)) {
        return false;
      }
      operand.push_back(std::move(group));
    } else {
      operand.push_back(std::move(nodes[rightStart]));
    }
    afterOperand = rightStart + 1;
    if (!extendPostfixOperandChain(nodes, afterOperand, operand, true, error)) {
      return false;
    }
    operandSourceEnd = lastTokenInNode(operand.back())->span.end;
    operand = text_filter::stripOuterParenGroup(std::move(operand));
  }

  const Token *endTok = lastTokenInNodes(operand);
  std::uint32_t rawEnd = endTok != nullptr ? endTok->span.end : lastBang.span.end;
  if (rightStart < afterOperand) {
    rawEnd = std::max(rawEnd, operandSourceEnd);
  }
  std::vector<TokenTreeNode> wrapped = std::move(operand);
  for (std::size_t k = bangEnd + 1; k > index; --k) {
    const Token &bangTok = nodes[k - 1].token;
    std::vector<TokenTreeNode> nextLevel;
    emitUnaryCall("not", bangTok, bangTok.span.start, rawEnd, std::move(wrapped), nextLevel);
    wrapped = std::move(nextLevel);
  }
  for (TokenTreeNode &node : wrapped) {
    out.push_back(std::move(node));
  }
  index = afterOperand - 1;
  return true;
}

bool tryRewriteSimplePrefix(std::vector<TokenTreeNode> &nodes,
                            std::size_t &index,
                            std::vector<TokenTreeNode> &out,
                            TokenKind opKind,
                            const char *callName,
                            bool disallowAdjacentSameOp,
                            std::string &error) {
  if (!nodes[index].isLeaf() || nodes[index].token.kind != opKind) {
    return false;
  }
  const Token &opTok = nodes[index].token;
  if (disallowAdjacentSameOp) {
    if (!out.empty() && out.back().isLeaf() && out.back().token.kind == opKind &&
        text_filter::tokensAdjacent(out.back().token, opTok)) {
      return false;
    }
    if (index + 1 < nodes.size() && nodes[index + 1].isLeaf() &&
        nodes[index + 1].token.kind == opKind &&
        text_filter::tokensAdjacent(opTok, nodes[index + 1].token)) {
      return false;
    }
  }
  if (!isUnaryPrefixPositionAt(out, opTok) || index + 1 >= nodes.size() ||
      nodes[index + 1].isolated) {
    return false;
  }
  TokenTreeNode &right = nodes[index + 1];
  const Token *rightFirst = firstTokenInNode(right);
  if (rightFirst == nullptr || !text_filter::tokensAdjacent(opTok, *rightFirst)) {
    return false;
  }
  if (right.isGroup(TokenDelimiterKind::Paren)) {
    std::vector<TokenTreeNode> chain;
    TokenTreeNode paren = std::move(right);
    if (!applyUnaryOperatorsNodes(paren.children, error)) {
      return false;
    }
    chain.push_back(std::move(paren));
    std::size_t afterOperand = index + 2;
    if (!extendPostfixOperandChain(nodes, afterOperand, chain, false, error)) {
      return false;
    }
    if (chain.size() == 1) {
      out.push_back(makeLeafNode(makeSyntheticToken(TokenKind::Identifier,
                                                    callName,
                                                    opTok,
                                                    opTok.span.start,
                                                    opTok.span.end,
                                                    opTok.span.start + 1u)));
      out.push_back(std::move(chain.front()));
      index = afterOperand - 1;
      return true;
    }
    const Token *endTok = lastTokenInNodes(chain);
    emitUnaryCall(callName,
                  opTok,
                  opTok.span.start,
                  endTok != nullptr ? endTok->span.end : opTok.span.end,
                  std::move(chain),
                  out);
    index = afterOperand - 1;
    return true;
  }
  // `~` also takes a number (`~0`); the other prefix operators have no use for one (`-1` is a literal).
  const bool numberOperand =
      opKind == TokenKind::Tilde && right.isLeaf() && right.token.kind == TokenKind::Number;
  if (!right.isLeaf() || (right.token.kind != TokenKind::Identifier && !numberOperand)) {
    return false;
  }
  std::vector<TokenTreeNode> operand;
  operand.push_back(std::move(right));
  std::size_t afterOperand = index + 2;
  if (!extendPostfixOperandChain(nodes, afterOperand, operand, true, error)) {
    return false;
  }
  const Token *endTok = lastTokenInNodes(operand);
  emitUnaryCall(callName,
                opTok,
                opTok.span.start,
                endTok != nullptr ? endTok->span.end : opTok.span.end,
                std::move(operand),
                out);
  index = afterOperand - 1;
  return true;
}

} // namespace

bool applyUnaryOperatorsNodes(std::vector<TokenTreeNode> &nodes, std::string &error) {
  error.clear();
  std::vector<TokenTreeNode> out;
  out.reserve(nodes.size());

  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (nodes[i].isolated) {
      out.push_back(std::move(nodes[i]));
      continue;
    }
    if (isImportDirectiveAt(nodes, i)) {
      const std::size_t importEnd = findImportDirectiveEnd(nodes, i);
      if (importEnd > i) {
        for (std::size_t k = i; k < importEnd; ++k) {
          out.push_back(std::move(nodes[k]));
        }
        i = importEnd - 1;
        continue;
      }
    }
    TokenTreeNode &node = nodes[i];
    if (node.isGroup()) {
      if (!applyUnaryOperatorsNodes(node.children, error)) {
        return false;
      }
      out.push_back(std::move(node));
      continue;
    }
    if (node.token.kind == TokenKind::Invalid && node.token.text == "unterminated block comment") {
      error = "unterminated block comment";
      return false;
    }
    if (tryRewriteMutation(nodes, i, out, TokenKind::Plus, "increment", error)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (tryRewriteMutation(nodes, i, out, TokenKind::Minus, "decrement", error)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (tryRewriteSimplePrefix(nodes, i, out, TokenKind::Ampersand, "location", true, error)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (tryRewriteSimplePrefix(nodes, i, out, TokenKind::Star, "dereference", false, error)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (tryRewriteNot(nodes, i, out, error)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (tryRewriteSimplePrefix(nodes, i, out, TokenKind::Minus, "negate", false, error)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (tryRewriteSimplePrefix(nodes, i, out, TokenKind::Tilde, "bit_not", false, error)) {
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    out.push_back(std::move(node));
  }

  nodes = std::move(out);
  return true;
}

} // namespace primec::text_filter_detail
