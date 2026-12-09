#include "RaiseLintRender.h"
#include "RaiseLintRules.h"

#include <optional>
#include <string>

namespace primec {
namespace {

bool isOperandBoundary(TokenKind kind, bool before) {
  if (before) {
    return kind == TokenKind::LParen || kind == TokenKind::Comma || kind == TokenKind::LBrace;
  }
  return kind == TokenKind::RParen || kind == TokenKind::Comma || kind == TokenKind::RBrace;
}

} // namespace

std::vector<RaiseCandidate> scanOperatorCalls(const RaiseScan &scan) {
  std::vector<RaiseCandidate> candidates;
  const std::vector<Token> &tokens = scan.tokens();
  for (size_t i = 0; i + 1 < tokens.size(); ++i) {
    if (tokens[i].kind != TokenKind::Identifier || tokens[i + 1].kind != TokenKind::LParen ||
        !isOperatorHelper(tokens[i].text)) {
      continue;
    }
    // A member call (`value.plus(other)`) and the head of a definition (`[i32] plus(...) {`) are not operator calls.
    if (i > 0 &&
        (tokens[i - 1].kind == TokenKind::Dot || tokens[i - 1].kind == TokenKind::RBracket)) {
      continue;
    }
    const size_t close = scan.closing(i + 1);
    if (close >= tokens.size() ||
        (close + 1 < tokens.size() && tokens[close + 1].kind == TokenKind::LBrace) ||
        commentBetween(scan, i, close)) {
      continue;
    }
    const std::optional<RenderedOperand> rendered = renderOperatorCall(scan, i, close);
    if (!rendered.has_value()) {
      continue;
    }
    // Between an opening bracket or a comma and a closing bracket or a comma the operator expression stands alone;
    // anywhere else its neighbors could bind into it.
    const bool alone = i > 0 && close + 1 < tokens.size() &&
                       isOperandBoundary(tokens[i - 1].kind, true) &&
                       isOperandBoundary(tokens[close + 1].kind, false);
    RaiseCandidate candidate;
    candidate.begin = scan.begin(i);
    candidate.end = scan.end(close);
    candidate.replacement = alone ? rendered->text : "(" + rendered->text + ")";
    candidate.message =
        "`" + tokens[i].text + "(...)` reads as an operator: write `" + candidate.replacement + "`";
    candidates.push_back(std::move(candidate));
    i = close;
  }
  return candidates;
}

} // namespace primec
