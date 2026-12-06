#include "TextFilterTokenTreePasses.h"
#include "primec/testing/TextFilterHelpers.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

namespace primec::text_filter_detail {
namespace {

struct BinaryOperatorMatch {
  const char *name = nullptr;
  int precedence = 0;
  bool rightAssociative = false;
  std::size_t consumedNodes = 1;
  bool splitsNegativeLiteral = false;
  bool splitsSlashIdentifier = false;
  Token originToken = {};
};

bool isNonOperandKeyword(const TokenTreeNode &node) {
  if (!node.isLeaf()) {
    return false;
  }
  const Token &tok = node.token;
  if (tok.kind == TokenKind::KeywordImport || tok.kind == TokenKind::KeywordNamespace) {
    return true;
  }
  if (tok.kind != TokenKind::Identifier) {
    return false;
  }
  return tok.text == "return" || tok.text == "import" || tok.text == "namespace" ||
         tok.text == "if" || tok.text == "else" || tok.text == "for" ||
         tok.text == "while" || tok.text == "loop";
}

bool matchBinaryOperator(const std::vector<TokenTreeNode> &nodes,
                         std::size_t idx,
                         int lhsEndLine,
                         BinaryOperatorMatch &out) {
  if (idx >= nodes.size() || nodes[idx].isolated || !nodes[idx].isLeaf()) {
    return false;
  }
  const Token &first = nodes[idx].token;
  const Token *second = (idx + 1 < nodes.size() && !nodes[idx + 1].isolated && nodes[idx + 1].isLeaf() &&
                         text_filter::tokensAdjacent(first, nodes[idx + 1].token))
                            ? &nodes[idx + 1].token
                            : nullptr;

  if (second != nullptr) {
    if (first.kind == TokenKind::Pipe && second->kind == TokenKind::Pipe) {
      out = {"or", 2, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::Ampersand && second->kind == TokenKind::Ampersand) {
      out = {"and", 3, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::Equal && second->kind == TokenKind::Equal) {
      out = {"equal", 4, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::Bang && second->kind == TokenKind::Equal) {
      out = {"not_equal", 4, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::RAngle && second->kind == TokenKind::Equal) {
      out = {"greater_equal", 5, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::LAngle && second->kind == TokenKind::Equal) {
      out = {"less_equal", 5, false, 2, false, false, first};
      return true;
    }
  }

  switch (first.kind) {
    case TokenKind::RAngle:
      if (text_filter::looksLikeTemplateListClose(nodes, idx)) {
        return false;
      }
      out = {"greater_than", 5, false, 1, false, false, first};
      return true;
    case TokenKind::LAngle:
      if (text_filter::looksLikeTemplateList(nodes, idx)) {
        return false;
      }
      out = {"less_than", 5, false, 1, false, false, first};
      return true;
    case TokenKind::Plus:
      out = {"plus", 6, false, 1, false, false, first};
      return true;
    case TokenKind::Minus:
      out = {"minus", 6, false, 1, false, false, first};
      return true;
    case TokenKind::Star:
      out = {"multiply", 7, false, 1, false, false, first};
      return true;
    case TokenKind::Slash:
      out = {"divide", 7, false, 1, false, false, first};
      return true;
    case TokenKind::Equal:
      out = {"assign", 1, true, 1, false, false, first};
      return true;
    case TokenKind::Number:
      if (first.line == lhsEndLine && first.text.size() >= 2 && first.text[0] == '-') {
        out = {"minus", 6, false, 1, true, false, first};
        return true;
      }
      return false;
    case TokenKind::Identifier:
      if (first.line == lhsEndLine && first.text.size() >= 2 && first.text[0] == '/' &&
          first.text.find('/', 1) == std::string::npos) {
        out = {"divide", 7, false, 1, false, true, first};
        return true;
      }
      return false;
    default:
      return false;
  }
}

std::vector<TokenTreeNode> buildBinaryCallNodes(const BinaryOperatorMatch &op,
                                                std::vector<TokenTreeNode> lhsNodes,
                                                std::vector<TokenTreeNode> rhsNodes) {
  const Token *lhsFirst = firstTokenInNodes(lhsNodes);
  const Token *rhsLast = lastTokenInNodes(rhsNodes);
  const Token originFirst = lhsFirst != nullptr ? *lhsFirst : op.originToken;
  const Token originLast = rhsLast != nullptr ? *rhsLast : op.originToken;
  const std::uint32_t rawStart = lhsFirst != nullptr ? lhsFirst->span.start : op.originToken.span.start;
  const std::uint32_t rawEnd = rhsLast != nullptr ? rhsLast->span.end : op.originToken.span.end;
  const std::uint32_t expandedTag =
      std::max<std::uint32_t>(1u, op.originToken.span.start + 1u);

  lhsNodes = text_filter::stripOuterParenGroup(std::move(lhsNodes));
  rhsNodes = text_filter::stripOuterParenGroup(std::move(rhsNodes));

  std::vector<TokenTreeNode> callArgs;
  callArgs.reserve(lhsNodes.size() + 1 + rhsNodes.size());
  for (TokenTreeNode &node : lhsNodes) {
    callArgs.push_back(std::move(node));
  }
  const std::uint32_t opStart = op.originToken.span.start;
  const std::uint32_t opEnd = (op.splitsNegativeLiteral || op.splitsSlashIdentifier)
                                  ? opStart + 1u
                                  : op.originToken.span.end;
  callArgs.push_back(makeLeafNode(makeSyntheticToken(
      TokenKind::Comma, ",", op.originToken, opStart, opEnd, expandedTag)));
  for (TokenTreeNode &node : rhsNodes) {
    callArgs.push_back(std::move(node));
  }

  std::vector<TokenTreeNode> result;
  result.reserve(2);
  result.push_back(makeLeafNode(makeSyntheticToken(
      TokenKind::Identifier, op.name, originFirst, rawStart, rawStart, expandedTag)));
  result.push_back(makeGroupNode(
      TokenDelimiterKind::Paren,
      makeSyntheticToken(TokenKind::LParen, "(", originFirst, rawStart, rawStart, expandedTag),
      std::move(callArgs),
      makeSyntheticToken(TokenKind::RParen, ")", originLast, rawEnd, rawEnd, expandedTag)));
  return result;
}

bool extendPostfixChain(const std::vector<TokenTreeNode> &nodes,
                        std::size_t &pos,
                        std::vector<TokenTreeNode> &operand,
                        bool &fromParen,
                        bool pickHead,
                        bool &tookPickArms,
                        bool allowTopLevelUnclosed,
                        std::string &error) {
  bool afterMember = false;
  while (pos < nodes.size()) {
    const TokenTreeNode &next = nodes[pos];
    if (next.isolated) {
      break;
    }
    if (next.isLeaf() && next.token.kind == TokenKind::Invalid &&
        next.token.text == "unterminated block comment") {
      error = "unterminated block comment";
      return false;
    }
    if (next.isLeaf() && next.token.kind == TokenKind::Comment) {
      break;
    }
    const Token *prevEnd = lastTokenInNode(operand.back());
    const Token *nextFirst = firstTokenInNode(next);
    if (prevEnd == nullptr || nextFirst == nullptr) {
      break;
    }
    const bool adjacent = text_filter::tokensAdjacent(*prevEnd, *nextFirst);
    const bool sawLineBreak = nextFirst->line != prevEnd->line;
    if (sawLineBreak &&
        (next.isGroup(TokenDelimiterKind::Bracket) ||
         (next.isLeaf() && next.token.kind == TokenKind::LBracket))) {
      break;
    }
    if (!fromParen && next.isLeaf() && next.token.kind == TokenKind::LAngle) {
      std::size_t closeAngle = 0;
      if (text_filter::looksLikeTemplateList(nodes, pos, &closeAngle)) {
        for (std::size_t k = pos; k <= closeAngle; ++k) {
          operand.push_back(nodes[k]);
        }
        pos = closeAngle + 1;
        afterMember = false;
        continue;
      }
    }
    const bool lastIsParenGroup = operand.back().isGroup(TokenDelimiterKind::Paren);
    const bool lastIsBracketGroup = operand.back().isGroup(TokenDelimiterKind::Bracket);
    const bool lastCanConstruct =
        !fromParen && !lastIsParenGroup && !lastIsBracketGroup && operand.back().isLeaf() &&
        (operand.back().token.kind == TokenKind::Identifier ||
         operand.back().token.kind == TokenKind::RAngle);
    if (lastCanConstruct && adjacent && next.isGroup(TokenDelimiterKind::Brace)) {
      TokenTreeNode braceCopy = next;
      if (!applyOperatorsNodes(braceCopy.children, error, true)) {
        return false;
      }
      operand.push_back(std::move(braceCopy));
      ++pos;
      afterMember = false;
      continue;
    }
    if (lastCanConstruct && adjacent && next.isLeaf() && next.token.kind == TokenKind::LBrace) {
      if (allowTopLevelUnclosed) {
        return false;
      }
      error = "unterminated brace construction";
      return false;
    }
    if (adjacent && next.isLeaf() && next.token.kind == TokenKind::Question) {
      operand.push_back(next);
      ++pos;
      fromParen = false;
      afterMember = false;
      continue;
    }
    const bool prevAllowsDot =
        lastIsParenGroup || lastIsBracketGroup || afterMember ||
        (operand.back().isLeaf() &&
         (operand.back().token.kind == TokenKind::Identifier ||
          operand.back().token.kind == TokenKind::Question));
    if (adjacent && prevAllowsDot && next.isLeaf() && next.token.kind == TokenKind::Dot &&
        pos + 1 < nodes.size() && !nodes[pos + 1].isolated && nodes[pos + 1].isLeaf() &&
        nodes[pos + 1].token.kind == TokenKind::Identifier &&
        !nodes[pos + 1].token.text.empty() && nodes[pos + 1].token.text[0] != '/' &&
        text_filter::tokensAdjacent(next.token, nodes[pos + 1].token)) {
      operand.push_back(next);
      operand.push_back(nodes[pos + 1]);
      pos += 2;
      afterMember = true;
      fromParen = false;
      continue;
    }
    afterMember = false;
    const bool canCallParen =
        !fromParen &&
        (next.isGroup(TokenDelimiterKind::Paren) ||
         (next.isLeaf() && next.token.kind == TokenKind::LParen));
    const bool canIndexBracket =
        (!fromParen || adjacent) &&
        (next.isGroup(TokenDelimiterKind::Bracket) ||
         (next.isLeaf() && next.token.kind == TokenKind::LBracket));
    if (canCallParen || canIndexBracket) {
      const bool isParen =
          next.isGroup(TokenDelimiterKind::Paren) ||
          (next.isLeaf() && next.token.kind == TokenKind::LParen);
      if (next.isLeaf()) {
        if (allowTopLevelUnclosed) {
          return false;
        }
        error = isParen ? "unterminated call arguments" : "unterminated index expression";
        return false;
      }
      TokenTreeNode groupCopy = next;
      if (!applyOperatorsNodes(groupCopy.children, error, true)) {
        return false;
      }
      operand.push_back(std::move(groupCopy));
      ++pos;
      fromParen = false;
      if (pickHead && isParen && !tookPickArms) {
        tookPickArms = true;
        if (pos < nodes.size() && !nodes[pos].isolated) {
          if (nodes[pos].isGroup(TokenDelimiterKind::Brace)) {
            TokenTreeNode armsCopy = nodes[pos];
            if (!applyOperatorsNodes(armsCopy.children, error, true)) {
              return false;
            }
            operand.push_back(std::move(armsCopy));
            ++pos;
            break;
          }
          if (nodes[pos].isLeaf() && nodes[pos].token.kind == TokenKind::LBrace) {
            if (allowTopLevelUnclosed) {
              return false;
            }
            error = "unterminated pick arms";
            return false;
          }
        }
      }
      continue;
    }
    break;
  }
  return true;
}

bool parsePrimaryExpression(const std::vector<TokenTreeNode> &nodes,
                            std::size_t &pos,
                            std::vector<TokenTreeNode> &out,
                            std::string &error,
                            bool allowTopLevelUnclosed) {
  if (pos >= nodes.size() || nodes[pos].isolated) {
    return false;
  }
  const TokenTreeNode &first = nodes[pos];
  if (first.isLeaf()) {
    if (first.token.kind == TokenKind::Invalid &&
        first.token.text == "unterminated block comment") {
      error = "unterminated block comment";
      return false;
    }
    if (first.token.kind == TokenKind::String || first.token.kind == TokenKind::Number) {
      out.clear();
      out.push_back(first);
      ++pos;
      return true;
    }
    if (first.token.kind == TokenKind::LParen) {
      if (!allowTopLevelUnclosed) {
        error = "unterminated parenthesis";
      }
      return false;
    }
    if (first.token.kind != TokenKind::Identifier) {
      return false;
    }
    std::vector<TokenTreeNode> operand;
    operand.push_back(first);
    std::size_t scanPos = pos + 1;
    bool fromParen = false;
    bool tookPickArms = false;
    const bool pickHead = (first.token.text == "pick");
    if (!extendPostfixChain(nodes,
                            scanPos,
                            operand,
                            fromParen,
                            pickHead,
                            tookPickArms,
                            allowTopLevelUnclosed,
                            error)) {
      return false;
    }
    out = std::move(operand);
    pos = scanPos;
    return true;
  }

  if (first.isGroup(TokenDelimiterKind::Paren)) {
    TokenTreeNode parenCopy = first;
    if (!applyOperatorsNodes(parenCopy.children, error, true)) {
      return false;
    }
    std::vector<TokenTreeNode> operand;
    operand.push_back(std::move(parenCopy));
    std::size_t scanPos = pos + 1;
    bool fromParen = true;
    bool tookPickArms = false;
    if (!extendPostfixChain(nodes,
                            scanPos,
                            operand,
                            fromParen,
                            false,
                            tookPickArms,
                            allowTopLevelUnclosed,
                            error)) {
      return false;
    }
    out = std::move(operand);
    pos = scanPos;
    return true;
  }

  return false;
}

bool parseExpressionWithPrecedence(const std::vector<TokenTreeNode> &nodes,
                                   std::size_t &pos,
                                   int minPrec,
                                   std::vector<TokenTreeNode> &out,
                                   std::string &error,
                                   bool allowTopLevelUnclosed) {
  std::size_t scanPos = pos;
  std::vector<TokenTreeNode> left;
  if (!parsePrimaryExpression(nodes, scanPos, left, error, allowTopLevelUnclosed)) {
    return false;
  }

  while (scanPos < nodes.size()) {
    const Token *lhsEndTok = lastTokenInNodes(left);
    const int lhsEndLine = lhsEndTok != nullptr ? lhsEndTok->line : 0;
    BinaryOperatorMatch op;
    if (!matchBinaryOperator(nodes, scanPos, lhsEndLine, op) || op.precedence < minPrec) {
      break;
    }

    const int nextMin = op.precedence + (op.rightAssociative ? 0 : 1);
    std::vector<TokenTreeNode> right;
    if (op.splitsNegativeLiteral || op.splitsSlashIdentifier) {
      const Token &orig = nodes[scanPos].token;
      Token rhsTok = orig;
      rhsTok.kind = op.splitsNegativeLiteral ? TokenKind::Number : TokenKind::Identifier;
      rhsTok.text = orig.text.substr(1);
      rhsTok.column = orig.column + 1;
      rhsTok.span.start = orig.span.start + 1u;
      std::vector<TokenTreeNode> syntheticNodes;
      syntheticNodes.reserve(1 + nodes.size() - (scanPos + 1));
      syntheticNodes.push_back(makeLeafNode(std::move(rhsTok)));
      for (std::size_t k = scanPos + 1; k < nodes.size(); ++k) {
        syntheticNodes.push_back(nodes[k]);
      }
      std::size_t synthPos = 0;
      if (!parseExpressionWithPrecedence(syntheticNodes, synthPos, nextMin, right, error, false)) {
        return false;
      }
      scanPos += synthPos;
    } else {
      std::size_t rhsPos = scanPos + op.consumedNodes;
      if (!parseExpressionWithPrecedence(nodes, rhsPos, nextMin, right, error, false)) {
        return false;
      }
      scanPos = rhsPos;
    }

    left = buildBinaryCallNodes(op, std::move(left), std::move(right));
  }

  out = std::move(left);
  pos = scanPos;
  return true;
}

} // namespace

bool applyOperatorsNodes(std::vector<TokenTreeNode> &nodes,
                         std::string &error,
                         bool allowTopLevelUnclosed) {
  error.clear();
  std::vector<TokenTreeNode> out;
  out.reserve(nodes.size());

  std::size_t i = 0;
  while (i < nodes.size()) {
    if (nodes[i].isolated) {
      out.push_back(std::move(nodes[i]));
      ++i;
      continue;
    }
    if (nodes[i].isLeaf() && nodes[i].token.kind == TokenKind::Invalid &&
        nodes[i].token.text == "unterminated block comment") {
      error = "unterminated block comment";
      return false;
    }
    if (isNonOperandKeyword(nodes[i])) {
      const bool isImport =
          nodes[i].token.kind == TokenKind::KeywordImport ||
          (nodes[i].token.kind == TokenKind::Identifier && nodes[i].token.text == "import");
      const int importLine = nodes[i].token.line;
      if (isImport && isImportDirectiveAt(nodes, i)) {
        const std::size_t importEnd = findImportDirectiveEnd(nodes, i);
        for (std::size_t k = i; k < importEnd; ++k) {
          if (nodes[k].isLeaf() && nodes[k].token.kind == TokenKind::Invalid &&
              nodes[k].token.text == "unterminated block comment") {
            error = "unterminated block comment";
            return false;
          }
          out.push_back(std::move(nodes[k]));
        }
        i = importEnd;
        continue;
      }
      out.push_back(std::move(nodes[i]));
      ++i;
      if (isImport) {
        while (i < nodes.size() && !nodes[i].isolated) {
          if (nodes[i].isLeaf() && nodes[i].token.kind == TokenKind::Invalid &&
              nodes[i].token.text == "unterminated block comment") {
            error = "unterminated block comment";
            return false;
          }
          const Token *tok = firstTokenInNode(nodes[i]);
          if (tok == nullptr || tok->line != importLine) {
            break;
          }
          const bool stopAfterSemi =
              nodes[i].isLeaf() && nodes[i].token.kind == TokenKind::Semicolon;
          out.push_back(std::move(nodes[i]));
          ++i;
          if (stopAfterSemi) {
            break;
          }
        }
      }
      continue;
    }
    if (nodes[i].isLeaf() && nodes[i].token.kind == TokenKind::Comment) {
      out.push_back(std::move(nodes[i]));
      ++i;
      continue;
    }
    if (nodes[i].isLeaf() && nodes[i].token.kind == TokenKind::LAngle) {
      std::size_t closeAngle = 0;
      if (text_filter::looksLikeTemplateList(nodes, i, &closeAngle)) {
        for (std::size_t k = i; k <= closeAngle; ++k) {
          out.push_back(std::move(nodes[k]));
        }
        i = closeAngle + 1;
        continue;
      }
    }

    std::size_t exprPos = i;
    std::vector<TokenTreeNode> rewritten;
    if (parseExpressionWithPrecedence(nodes, exprPos, 1, rewritten, error, allowTopLevelUnclosed)) {
      for (TokenTreeNode &node : rewritten) {
        out.push_back(std::move(node));
      }
      i = exprPos;
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (nodes[i].isGroup()) {
      TokenTreeNode group = std::move(nodes[i]);
      if (!applyOperatorsNodes(group.children, error, true)) {
        return false;
      }
      out.push_back(std::move(group));
      ++i;
      continue;
    }
    out.push_back(std::move(nodes[i]));
    ++i;
  }

  nodes = std::move(out);
  return true;
}

} // namespace primec::text_filter_detail
