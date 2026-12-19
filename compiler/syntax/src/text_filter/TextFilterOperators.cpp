#include "TextFilterTokenTreePasses.h"
#include "TextFilterHelpers.h"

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

// A `<` that is half of an adjacent `<<`, which is a shift and never opens a template argument list.
bool isShiftLeftHalf(const std::vector<TokenTreeNode> &nodes, std::size_t pos) {
  auto isAngle = [&](std::size_t index) {
    return index < nodes.size() && nodes[index].isLeaf() &&
           nodes[index].token.kind == TokenKind::LAngle;
  };
  return (pos > 0 && isAngle(pos - 1) &&
          text_filter::tokensAdjacent(nodes[pos - 1].token, nodes[pos].token)) ||
         (isAngle(pos + 1) && text_filter::tokensAdjacent(nodes[pos].token, nodes[pos + 1].token));
}

// `looksLikeTemplateListClose` for a sequence that starts at `sequenceBegin`: the right operand of a
// split `a -1` is parsed as a sequence of its own, so the scan for the opening `<` stops there.
bool looksLikeTemplateListCloseFrom(const std::vector<TokenTreeNode> &nodes,
                                    std::size_t sequenceBegin,
                                    std::size_t closeIndex) {
  if (closeIndex >= nodes.size() || !nodes[closeIndex].isLeaf() ||
      nodes[closeIndex].token.kind != TokenKind::RAngle) {
    return false;
  }
  int depth = 0;
  std::size_t pos = closeIndex;
  while (pos > sequenceBegin) {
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
      if (isShiftLeftHalf(nodes, pos)) {
        continue;
      }
      if (depth == 0) {
        std::size_t close = 0;
        return text_filter::looksLikeTemplateList(nodes, pos, &close) && close == closeIndex;
      }
      --depth;
    }
  }
  return false;
}

// Binding strength of the binary operators, loosest first; the order is C++'s (docs/spec/transforms.md).
constexpr int AssignPrecedence = 1;
// `a -> b` (implication) binds looser than `||` and tighter than assignment, and groups to the right.
constexpr int ImpliesPrecedence = 2;
constexpr int OrPrecedence = 3;
constexpr int AndPrecedence = 4;
constexpr int BitOrPrecedence = 5;
constexpr int BitXorPrecedence = 6;
constexpr int BitAndPrecedence = 7;
constexpr int EqualityPrecedence = 8;
constexpr int RelationalPrecedence = 9;
constexpr int ShiftPrecedence = 10;
constexpr int AdditivePrecedence = 11;
constexpr int MultiplicativePrecedence = 12;

bool matchBinaryOperator(const std::vector<TokenTreeNode> &nodes,
                         std::size_t sequenceBegin,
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
    if (first.kind == TokenKind::Minus && second->kind == TokenKind::RAngle) {
      out = {"__implies", ImpliesPrecedence, true, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::Pipe && second->kind == TokenKind::Pipe) {
      out = {"or", OrPrecedence, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::Ampersand && second->kind == TokenKind::Ampersand) {
      out = {"and", AndPrecedence, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::Equal && second->kind == TokenKind::Equal) {
      out = {"equal", EqualityPrecedence, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::Bang && second->kind == TokenKind::Equal) {
      out = {"not_equal", EqualityPrecedence, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::RAngle && second->kind == TokenKind::Equal) {
      out = {"greater_equal", RelationalPrecedence, false, 2, false, false, first};
      return true;
    }
    if (first.kind == TokenKind::LAngle && second->kind == TokenKind::Equal) {
      out = {"less_equal", RelationalPrecedence, false, 2, false, false, first};
      return true;
    }
    // `>>` is a shift unless its first `>` closes a template argument list (`vector<vector<i32>>`).
    if (first.kind == TokenKind::RAngle && second->kind == TokenKind::RAngle &&
        !looksLikeTemplateListCloseFrom(nodes, sequenceBegin, idx)) {
      out = {"shr", ShiftPrecedence, false, 2, false, false, first};
      return true;
    }
    // `<<` is always a shift: no template argument list opens with `<`.
    if (first.kind == TokenKind::LAngle && second->kind == TokenKind::LAngle) {
      out = {"shl", ShiftPrecedence, false, 2, false, false, first};
      return true;
    }
  }

  switch (first.kind) {
    case TokenKind::RAngle:
      if (looksLikeTemplateListCloseFrom(nodes, sequenceBegin, idx)) {
        return false;
      }
      out = {"greater_than", RelationalPrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::LAngle:
      if (text_filter::looksLikeTemplateList(nodes, idx)) {
        return false;
      }
      out = {"less_than", RelationalPrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Ampersand:
      out = {"bit_and", BitAndPrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Caret:
      out = {"bit_xor", BitXorPrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Pipe:
      out = {"bit_or", BitOrPrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Plus:
      out = {"plus", AdditivePrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Minus:
      out = {"minus", AdditivePrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Star:
      out = {"multiply", MultiplicativePrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Slash:
      out = {"divide", MultiplicativePrecedence, false, 1, false, false, first};
      return true;
    case TokenKind::Equal:
      out = {"assign", AssignPrecedence, true, 1, false, false, first};
      return true;
    case TokenKind::Number:
      if (first.line == lhsEndLine && first.text.size() >= 2 && first.text[0] == '-') {
        out = {"minus", AdditivePrecedence, false, 1, true, false, first};
        return true;
      }
      return false;
    case TokenKind::Identifier:
      if (first.line == lhsEndLine && first.text.size() >= 2 && first.text[0] == '/' &&
          first.text.find('/', 1) == std::string::npos) {
        out = {"divide", MultiplicativePrecedence, false, 1, false, true, first};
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

// One parsed expression: a run of sequence nodes, or a binary call of two parsed expressions. The
// parser records these while it decides where an expression ends, and only takes nodes out of the
// sequence once the whole expression parsed: a parse that fails leaves every node in place for the
// fallback.
struct ExpressionPlanNode {
  bool isBinary = false;
  // A run covers the sequence nodes [begin, end).
  std::size_t begin = 0;
  std::size_t end = 0;
  // A run that starts with the right half of a split `-1` or `/b` token uses this token for `begin`.
  bool hasSplitHead = false;
  Token splitHead = {};
  BinaryOperatorMatch op = {};
  std::size_t lhs = 0;
  std::size_t rhs = 0;
};

// Rewrites the binary operators of one node sequence. A group's children are rewritten in place, at
// most once, the first time a parse needs them; the rewrite depends only on the children, so a
// group a failed parse already rewrote is kept as it is.
class OperatorSequenceRewriter {
public:
  OperatorSequenceRewriter(std::vector<TokenTreeNode> &nodes, std::string &error)
      : nodes_(nodes), groupRewritten_(nodes.size(), 0), error_(error) {
  }

  // Parses the expression at `pos` (the sequence starts at index 0). On success `pos` is past it,
  // and `takeExpression` returns its rewritten nodes.
  bool parseExpression(std::size_t &pos, bool allowTopLevelUnclosed) {
    plan_.clear();
    int lastLine = 0;
    return parseExpressionWithPrecedence(pos, 0, 1, allowTopLevelUnclosed, rootPlan_, lastLine);
  }

  std::vector<TokenTreeNode> takeExpression() {
    return materialize(rootPlan_);
  }

  bool rewriteGroupChildrenOnce(std::size_t index) {
    if (groupRewritten_[index] != 0) {
      return true;
    }
    if (!applyOperatorsNodes(nodes_[index].children, error_, true)) {
      return false;
    }
    groupRewritten_[index] = 1;
    return true;
  }

private:
  std::size_t addRun(std::size_t begin, std::size_t end) {
    ExpressionPlanNode run;
    run.begin = begin;
    run.end = end;
    plan_.push_back(std::move(run));
    return plan_.size() - 1;
  }

  // Extends the operand nodes [operandBegin, pos) over postfix calls, indexing, member access,
  // template arguments and brace construction.
  bool extendPostfixChain(std::size_t &pos,
                          bool &fromParen,
                          bool pickHead,
                          bool &tookPickArms,
                          bool allowTopLevelUnclosed) {
    std::vector<TokenTreeNode> &nodes = nodes_;
    bool afterMember = false;
    bool afterConstruction = false;
    while (pos < nodes.size()) {
      const TokenTreeNode &next = nodes[pos];
      const TokenTreeNode &last = nodes[pos - 1];
      if (next.isolated) {
        break;
      }
      if (next.isLeaf() && next.token.kind == TokenKind::Invalid &&
          next.token.text == "unterminated block comment") {
        error_ = "unterminated block comment";
        return false;
      }
      if (next.isLeaf() && next.token.kind == TokenKind::Comment) {
        break;
      }
      const Token *prevEnd = lastTokenInNode(last);
      const Token *nextFirst = firstTokenInNode(next);
      if (prevEnd == nullptr || nextFirst == nullptr) {
        break;
      }
      const bool adjacent = text_filter::tokensAdjacent(*prevEnd, *nextFirst);
      const bool sawLineBreak = nextFirst->line != prevEnd->line;
      if (sawLineBreak && (next.isGroup(TokenDelimiterKind::Bracket) ||
                           (next.isLeaf() && next.token.kind == TokenKind::LBracket))) {
        break;
      }
      if (!fromParen && next.isLeaf() && next.token.kind == TokenKind::LAngle) {
        std::size_t closeAngle = 0;
        if (text_filter::looksLikeTemplateList(nodes, pos, &closeAngle)) {
          pos = closeAngle + 1;
          afterMember = false;
          continue;
        }
      }
      const bool lastIsParenGroup = last.isGroup(TokenDelimiterKind::Paren);
      const bool lastIsBracketGroup = last.isGroup(TokenDelimiterKind::Bracket);
      const bool lastCanConstruct =
          !fromParen && !lastIsParenGroup && !lastIsBracketGroup && last.isLeaf() &&
          (last.token.kind == TokenKind::Identifier || last.token.kind == TokenKind::RAngle);
      if (lastCanConstruct && adjacent && next.isGroup(TokenDelimiterKind::Brace)) {
        if (!rewriteGroupChildrenOnce(pos)) {
          return false;
        }
        ++pos;
        afterMember = false;
        afterConstruction = true;
        continue;
      }
      if (lastCanConstruct && adjacent && next.isLeaf() && next.token.kind == TokenKind::LBrace) {
        if (allowTopLevelUnclosed) {
          return false;
        }
        error_ = "unterminated brace construction";
        return false;
      }
      if (adjacent && next.isLeaf() && next.token.kind == TokenKind::Question) {
        ++pos;
        fromParen = false;
        afterMember = false;
        afterConstruction = false;
        continue;
      }
      // A brace group reached through construction (`Pt{}`) is a value, so a member read may follow it.
      const bool prevAllowsDot =
          lastIsParenGroup || lastIsBracketGroup || afterMember || afterConstruction ||
          (last.isLeaf() &&
           (last.token.kind == TokenKind::Identifier || last.token.kind == TokenKind::Question));
      if (adjacent && prevAllowsDot && next.isLeaf() && next.token.kind == TokenKind::Dot &&
          pos + 1 < nodes.size() && !nodes[pos + 1].isolated && nodes[pos + 1].isLeaf() &&
          nodes[pos + 1].token.kind == TokenKind::Identifier &&
          !nodes[pos + 1].token.text.empty() && nodes[pos + 1].token.text[0] != '/' &&
          text_filter::tokensAdjacent(next.token, nodes[pos + 1].token)) {
        pos += 2;
        afterMember = true;
        afterConstruction = false;
        fromParen = false;
        continue;
      }
      afterMember = false;
      afterConstruction = false;
      const bool canCallParen =
          !fromParen && (next.isGroup(TokenDelimiterKind::Paren) ||
                         (next.isLeaf() && next.token.kind == TokenKind::LParen));
      const bool canIndexBracket =
          (!fromParen || adjacent) && (next.isGroup(TokenDelimiterKind::Bracket) ||
                                       (next.isLeaf() && next.token.kind == TokenKind::LBracket));
      if (!canCallParen && !canIndexBracket) {
        break;
      }
      const bool isParen = next.isGroup(TokenDelimiterKind::Paren) ||
                           (next.isLeaf() && next.token.kind == TokenKind::LParen);
      if (next.isLeaf()) {
        if (allowTopLevelUnclosed) {
          return false;
        }
        error_ = isParen ? "unterminated call arguments" : "unterminated index expression";
        return false;
      }
      if (!rewriteGroupChildrenOnce(pos)) {
        return false;
      }
      ++pos;
      fromParen = false;
      if (pickHead && isParen && !tookPickArms) {
        tookPickArms = true;
        if (pos < nodes.size() && !nodes[pos].isolated) {
          if (nodes[pos].isGroup(TokenDelimiterKind::Brace)) {
            if (!rewriteGroupChildrenOnce(pos)) {
              return false;
            }
            ++pos;
            break;
          }
          if (nodes[pos].isLeaf() && nodes[pos].token.kind == TokenKind::LBrace) {
            if (allowTopLevelUnclosed) {
              return false;
            }
            error_ = "unterminated pick arms";
            return false;
          }
        }
      }
    }
    return true;
  }

  bool parsePrimaryExpression(std::size_t &pos,
                              bool allowTopLevelUnclosed,
                              std::size_t &planOut,
                              int &lastLineOut) {
    if (pos >= nodes_.size() || nodes_[pos].isolated) {
      return false;
    }
    const TokenTreeNode &first = nodes_[pos];
    std::size_t scanPos = pos + 1;
    bool fromParen = false;
    bool pickHead = false;
    if (first.isLeaf()) {
      if (first.token.kind == TokenKind::Invalid &&
          first.token.text == "unterminated block comment") {
        error_ = "unterminated block comment";
        return false;
      }
      if (first.token.kind == TokenKind::String || first.token.kind == TokenKind::Number) {
        planOut = addRun(pos, scanPos);
        lastLineOut = first.token.line;
        pos = scanPos;
        return true;
      }
      if (first.token.kind == TokenKind::LParen) {
        if (!allowTopLevelUnclosed) {
          error_ = "unterminated parenthesis";
        }
        return false;
      }
      if (first.token.kind != TokenKind::Identifier) {
        return false;
      }
      // `pick(...) { arms }` and `forall(...) { predicate }` take the brace group that follows the call as part of it.
      pickHead = first.token.text == "pick" || first.token.text == "forall" ||
                 first.token.text == "exists";
    } else if (first.isGroup(TokenDelimiterKind::Paren)) {
      if (!rewriteGroupChildrenOnce(pos)) {
        return false;
      }
      fromParen = true;
    } else {
      return false;
    }
    bool tookPickArms = false;
    if (!extendPostfixChain(scanPos, fromParen, pickHead, tookPickArms, allowTopLevelUnclosed)) {
      return false;
    }
    planOut = addRun(pos, scanPos);
    lastLineOut = lastTokenInNode(nodes_[scanPos - 1])->line;
    pos = scanPos;
    return true;
  }

  // Parses the right operand of a `a -1` or `a /b` split: the token at `splitPos` loses its first
  // character for the parse (and the result), and is put back afterwards.
  bool parseSplitRightOperand(std::size_t &splitPos,
                              const BinaryOperatorMatch &op,
                              int minPrec,
                              std::size_t &planOut,
                              int &lastLineOut) {
    const std::size_t slot = splitPos;
    Token rhsTok = nodes_[slot].token;
    rhsTok.kind = op.splitsNegativeLiteral ? TokenKind::Number : TokenKind::Identifier;
    rhsTok.text = rhsTok.text.substr(1);
    rhsTok.column += 1;
    rhsTok.span.start += 1u;
    Token original = std::exchange(nodes_[slot].token, std::move(rhsTok));
    // The right operand is parsed as its own sequence starting at the split token.
    const bool parsed =
        parseExpressionWithPrecedence(splitPos, slot, minPrec, false, planOut, lastLineOut);
    if (parsed) {
      std::size_t leftmost = planOut;
      while (plan_[leftmost].isBinary) {
        leftmost = plan_[leftmost].lhs;
      }
      plan_[leftmost].hasSplitHead = true;
      plan_[leftmost].splitHead = nodes_[slot].token;
    }
    nodes_[slot].token = std::move(original);
    return parsed;
  }

  bool parseExpressionWithPrecedence(std::size_t &pos,
                                     std::size_t sequenceBegin,
                                     int minPrec,
                                     bool allowTopLevelUnclosed,
                                     std::size_t &planOut,
                                     int &lastLineOut) {
    std::size_t scanPos = pos;
    std::size_t left = 0;
    int leftLastLine = 0;
    if (!parsePrimaryExpression(scanPos, allowTopLevelUnclosed, left, leftLastLine)) {
      return false;
    }

    while (scanPos < nodes_.size()) {
      BinaryOperatorMatch op;
      if (!matchBinaryOperator(nodes_, sequenceBegin, scanPos, leftLastLine, op) ||
          op.precedence < minPrec) {
        break;
      }
      const int nextMin = op.precedence + (op.rightAssociative ? 0 : 1);
      std::size_t right = 0;
      int rightLastLine = 0;
      if (op.splitsNegativeLiteral || op.splitsSlashIdentifier) {
        if (!parseSplitRightOperand(scanPos, op, nextMin, right, rightLastLine)) {
          return false;
        }
      } else {
        std::size_t rhsPos = scanPos + op.consumedNodes;
        if (!parseExpressionWithPrecedence(
                rhsPos, sequenceBegin, nextMin, false, right, rightLastLine)) {
          return false;
        }
        scanPos = rhsPos;
      }
      ExpressionPlanNode binary;
      binary.isBinary = true;
      binary.op = std::move(op);
      binary.lhs = left;
      binary.rhs = right;
      plan_.push_back(std::move(binary));
      left = plan_.size() - 1;
      leftLastLine = rightLastLine;
    }

    planOut = left;
    lastLineOut = leftLastLine;
    pos = scanPos;
    return true;
  }

  // Takes the nodes of a parsed expression out of the sequence. Groups are moved; leaves are copied,
  // because later parses of this sequence look back at them (`looksLikeTemplateListCloseFrom`).
  std::vector<TokenTreeNode> materialize(std::size_t planIndex) {
    ExpressionPlanNode &plan = plan_[planIndex];
    if (plan.isBinary) {
      std::vector<TokenTreeNode> lhsNodes = materialize(plan.lhs);
      std::vector<TokenTreeNode> rhsNodes = materialize(plan.rhs);
      return buildBinaryCallNodes(plan_[planIndex].op, std::move(lhsNodes), std::move(rhsNodes));
    }
    std::vector<TokenTreeNode> run;
    run.reserve(plan.end - plan.begin);
    for (std::size_t k = plan.begin; k < plan.end; ++k) {
      if (k == plan.begin && plan.hasSplitHead) {
        run.push_back(makeLeafNode(std::move(plan.splitHead)));
      } else if (nodes_[k].isGroup()) {
        run.push_back(std::move(nodes_[k]));
      } else {
        run.push_back(nodes_[k]);
      }
    }
    return run;
  }

  std::vector<TokenTreeNode> &nodes_;
  std::vector<char> groupRewritten_;
  std::vector<ExpressionPlanNode> plan_;
  std::size_t rootPlan_ = 0;
  std::string &error_;
};

} // namespace

bool applyOperatorsNodes(std::vector<TokenTreeNode> &nodes,
                         std::string &error,
                         bool allowTopLevelUnclosed) {
  error.clear();
  std::vector<TokenTreeNode> out;
  out.reserve(nodes.size());
  OperatorSequenceRewriter rewriter(nodes, error);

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
      // An `import<` without its closing `>` falls through to the same-line copy below, which
      // passes it through unchanged; the import resolver reports it.
      const std::size_t importEnd =
          isImport && isImportDirectiveAt(nodes, i) ? findImportDirectiveEnd(nodes, i) : i;
      if (importEnd > i) {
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
    if (rewriter.parseExpression(exprPos, allowTopLevelUnclosed)) {
      for (TokenTreeNode &node : rewriter.takeExpression()) {
        out.push_back(std::move(node));
      }
      i = exprPos;
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    if (nodes[i].isGroup()) {
      if (!rewriter.rewriteGroupChildrenOnce(i)) {
        return false;
      }
    }
    out.push_back(std::move(nodes[i]));
    ++i;
  }

  // A rewritten sequence is usually shorter than its input (`a + b` becomes `plus(a, b)`); the filtered
  // tree stays alive until it is flattened, so it should not keep the input's capacity.
  out.shrink_to_fit();
  nodes = std::move(out);
  return true;
}

} // namespace primec::text_filter_detail
