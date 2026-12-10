#include "RaiseLintRender.h"

namespace primec {
namespace {

constexpr int UnaryPrecedence = 11;

// The operator spellings of docs/spec/transforms.md (Operators) with the precedence of C++: a higher number binds
// tighter. Assignment, `++` and `--` are statements, not operands, and have no rule.
struct OperatorSpelling {
  const char *helper;
  const char *symbol;
  int precedence;
  int arity;
};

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

const OperatorSpelling *findOperatorSpelling(const std::string &name) {
  for (const OperatorSpelling &spelling : Spellings) {
    if (name == spelling.helper) {
      return &spelling;
    }
  }
  return nullptr;
}

std::optional<RenderedOperand> renderOperator(const RaiseScan &scan, size_t name, size_t close) {
  const OperatorSpelling *spelling = findOperatorSpelling(scan.tokens()[name].text);
  const auto arguments = scan.arguments(name + 1, close);
  if (spelling == nullptr || arguments.size() != static_cast<size_t>(spelling->arity)) {
    return std::nullopt;
  }
  std::vector<RenderedOperand> operands;
  for (const auto &[first, last] : arguments) {
    std::optional<RenderedOperand> operand = renderOperand(scan, first, last);
    if (!operand.has_value()) {
      return std::nullopt;
    }
    operands.push_back(std::move(*operand));
  }
  RenderedOperand rendered;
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

} // namespace

bool isOperatorHelper(const std::string &name) {
  return findOperatorSpelling(name) != nullptr;
}

std::optional<RenderedOperand>
renderOperatorCall(const RaiseScan &scan, size_t name, size_t close) {
  return renderOperator(scan, name, close);
}

// Whether the token at `i` starts a statement: it follows an opening or closing brace, or the end of an earlier line's
// statement. A token inside an argument list (`return(if(...))`) does not.
bool startsStatement(const std::vector<Token> &tokens, size_t i) {
  if (i == 0) {
    return true;
  }
  const Token &previous = tokens[i - 1];
  if (previous.kind == TokenKind::LBrace || previous.kind == TokenKind::RBrace ||
      previous.kind == TokenKind::Semicolon) {
    return true;
  }
  const bool endsOperand =
      previous.kind == TokenKind::RParen || previous.kind == TokenKind::RBracket ||
      previous.kind == TokenKind::Identifier || previous.kind == TokenKind::Number ||
      previous.kind == TokenKind::String || previous.kind == TokenKind::Question;
  return endsOperand && previous.line < tokens[i].line;
}

bool commentBetween(const RaiseScan &scan, size_t first, size_t last) {
  for (size_t i = first; i < last; ++i) {
    const std::string gap = scan.text().substr(scan.end(i), scan.begin(i + 1) - scan.end(i));
    if (gap.find('/') != std::string::npos) {
      return true;
    }
  }
  return false;
}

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

std::optional<RenderedOperand> renderOperand(const RaiseScan &scan, size_t first, size_t last) {
  const std::vector<Token> &tokens = scan.tokens();
  if (tokens[first].kind == TokenKind::Identifier && first + 1 < last &&
      tokens[first + 1].kind == TokenKind::LParen && scan.closing(first + 1) == last &&
      findOperatorSpelling(tokens[first].text) != nullptr) {
    if (std::optional<RenderedOperand> rendered = renderOperator(scan, first, last)) {
      return rendered;
    }
  }
  RenderedOperand rendered;
  rendered.text = scan.slice(first, last);
  rendered.precedence = isAtomRange(scan, first, last) ? AtomPrecedence : UnknownPrecedence;
  return rendered;
}

std::string parenthesized(const RenderedOperand &operand, bool wrap) {
  return wrap ? "(" + operand.text + ")" : operand.text;
}

std::string asReceiver(const RenderedOperand &operand) {
  return parenthesized(operand, operand.precedence < AtomPrecedence);
}

} // namespace primec
