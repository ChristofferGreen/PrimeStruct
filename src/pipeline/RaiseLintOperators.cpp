#include "RaiseLintRules.h"

#include <cstring>
#include <optional>
#include <string>

namespace primec {
namespace {

// The operator spellings of docs/spec/transforms.md (Operators) with the precedence of C++: a higher number binds
// tighter. Assignment, `++` and `--` are statements, not operands, and have no rule.
struct OperatorSpelling {
  const char *helper;
  const char *symbol;
  int precedence;
  int arity;
};

constexpr int AtomPrecedence = 100;
constexpr int UnaryPrecedence = 11;
// A range the rule cannot tell the precedence of (it holds an operator of its own): it is parenthesized.
constexpr int UnknownPrecedence = 0;

constexpr OperatorSpelling Spellings[] = {
    {"multiply", "*", 10, 2},
    {"divide", "/", 10, 2},
    {"plus", "+", 9, 2},
    {"minus", "-", 9, 2},
    {"shl", "<<", 8, 2},
    {"shr", ">>", 8, 2},
    {"less_than", "<", 7, 2},
    {"greater_than", ">", 7, 2},
    {"less_equal", "<=", 7, 2},
    {"greater_equal", ">=", 7, 2},
    {"equal", "==", 6, 2},
    {"not_equal", "!=", 6, 2},
    {"bit_and", "&", 5, 2},
    {"bit_xor", "^", 4, 2},
    {"bit_or", "|", 3, 2},
    {"and", "&&", 2, 2},
    {"or", "||", 1, 2},
    {"not", "!", UnaryPrecedence, 1},
    {"negate", "-", UnaryPrecedence, 1},
    {"bit_not", "~", UnaryPrecedence, 1},
};

const OperatorSpelling *findSpelling(const std::string &name) {
  for (const OperatorSpelling &spelling : Spellings) {
    if (name == spelling.helper) {
      return &spelling;
    }
  }
  return nullptr;
}

struct Rendered {
  std::string text;
  int precedence = UnknownPrecedence;
};

bool commentBetween(const RaiseScan &scan, size_t first, size_t last) {
  for (size_t i = first; i < last; ++i) {
    const std::string gap = scan.text().substr(scan.end(i), scan.begin(i + 1) - scan.end(i));
    if (gap.find('/') != std::string::npos) {
      return true;
    }
  }
  return false;
}

// Whether the tokens [first, last] read as one operand without a top-level operator: names, numbers, strings, member
// accesses, calls and index or brace groups. A template argument list (`name<i32>(x)`) is part of its call.
bool isAtomRange(const RaiseScan &scan, size_t first, size_t last) {
  const std::vector<Token> &tokens = scan.tokens();
  size_t i = first;
  while (i <= last) {
    switch (tokens[i].kind) {
    case TokenKind::Identifier:
    case TokenKind::Number:
    case TokenKind::String:
    case TokenKind::Dot:
    case TokenKind::Question:
      ++i;
      break;
    case TokenKind::LParen:
    case TokenKind::LBracket:
    case TokenKind::LBrace: {
      const size_t close = scan.closing(i);
      if (close > last) {
        return false;
      }
      i = close + 1;
      break;
    }
    case TokenKind::LAngle: {
      int depth = 0;
      size_t close = i;
      for (; close <= last; ++close) {
        if (tokens[close].kind == TokenKind::LAngle) {
          ++depth;
        } else if (tokens[close].kind == TokenKind::RAngle && --depth == 0) {
          break;
        }
      }
      const bool templateArguments = i > first && tokens[i - 1].kind == TokenKind::Identifier &&
                                     close < last &&
                                     (tokens[close + 1].kind == TokenKind::LParen ||
                                      tokens[close + 1].kind == TokenKind::LBrace);
      if (!templateArguments) {
        return false;
      }
      i = close + 1;
      break;
    }
    default:
      return false;
    }
  }
  return true;
}

std::optional<Rendered> renderOperator(const RaiseScan &scan, size_t name, size_t close);

// The text of the operand held by tokens [first, last]: an operator call is written as an operator, anything else keeps
// its text.
std::optional<Rendered> renderOperand(const RaiseScan &scan, size_t first, size_t last) {
  const std::vector<Token> &tokens = scan.tokens();
  if (tokens[first].kind == TokenKind::Identifier && first + 1 < last &&
      tokens[first + 1].kind == TokenKind::LParen && scan.closing(first + 1) == last &&
      findSpelling(tokens[first].text) != nullptr) {
    if (const std::optional<Rendered> rendered = renderOperator(scan, first, last)) {
      return rendered;
    }
  }
  Rendered rendered;
  rendered.text = scan.slice(first, last);
  rendered.precedence = isAtomRange(scan, first, last) ? AtomPrecedence : UnknownPrecedence;
  return rendered;
}

std::string parenthesized(const Rendered &operand, bool wrap) {
  return wrap ? "(" + operand.text + ")" : operand.text;
}

// `name(arguments)` as an operator expression; the call spans the tokens `name` to `close`.
std::optional<Rendered> renderOperator(const RaiseScan &scan, size_t name, size_t close) {
  const OperatorSpelling *spelling = findSpelling(scan.tokens()[name].text);
  const auto arguments = scan.arguments(name + 1, close);
  if (spelling == nullptr || arguments.size() != static_cast<size_t>(spelling->arity)) {
    return std::nullopt;
  }
  std::vector<Rendered> operands;
  for (const auto &[first, last] : arguments) {
    std::optional<Rendered> operand = renderOperand(scan, first, last);
    if (!operand.has_value()) {
      return std::nullopt;
    }
    operands.push_back(std::move(*operand));
  }
  Rendered rendered;
  rendered.precedence = spelling->precedence;
  if (spelling->arity == 1) {
    rendered.text = std::string(spelling->symbol) +
                    parenthesized(operands[0], operands[0].precedence < UnaryPrecedence);
    return rendered;
  }
  // Binary operators associate to the left: an operand of the same precedence on the right needs its parentheses.
  rendered.text = parenthesized(operands[0], operands[0].precedence < spelling->precedence) + " " +
                  spelling->symbol + " " +
                  parenthesized(operands[1], operands[1].precedence <= spelling->precedence);
  return rendered;
}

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
        findSpelling(tokens[i].text) == nullptr) {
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
    const std::optional<Rendered> rendered = renderOperator(scan, i, close);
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
