#pragma once

// What the raise-lint rules share when they write a replacement: the text of an operand with the operator calls inside
// it written as operators, and the checks that decide whether a range of tokens can stand next to an operator without
// parentheses.

#include "RaiseLintScan.h"

#include <optional>
#include <string>

namespace primec {

// A range that holds an operator of its own is parenthesized when it becomes the operand of another.
constexpr int AtomPrecedence = 100;
constexpr int UnknownPrecedence = 0;

struct RenderedOperand {
  std::string text;
  int precedence = UnknownPrecedence;
};

// Whether the token at `i` starts a statement: it follows an opening or closing brace, or the end of an earlier line's
// statement. A token inside an argument list (`return(if(...))`) does not.
bool startsStatement(const std::vector<Token> &tokens, size_t i);

// Whether a comment sits between two tokens of [first, last]: a rule leaves such a range alone, because its
// replacement is built from the tokens and would drop the comment.
bool commentBetween(const RaiseScan &scan, size_t first, size_t last);

// Whether the tokens [first, last] read as one operand without a top-level operator: names, numbers, strings, member
// accesses, calls and index or brace groups. A template argument list (`name<i32>(x)`) is part of its call.
bool isAtomRange(const RaiseScan &scan, size_t first, size_t last);

// The text of the operand held by tokens [first, last]: an operator call is written as an operator, anything else keeps
// its text.
std::optional<RenderedOperand> renderOperand(const RaiseScan &scan, size_t first, size_t last);

// Whether `name` is an operator helper that has an operator spelling (`plus`, `not`, ...).
bool isOperatorHelper(const std::string &name);

// The call `name(arguments)` spanning the tokens `name` to `close` written as an operator expression; nothing when the
// argument count does not fit the operator.
std::optional<RenderedOperand> renderOperatorCall(const RaiseScan &scan, size_t name, size_t close);

// `operand` in parentheses when `wrap`.
std::string parenthesized(const RenderedOperand &operand, bool wrap);

// The text of `operand` as the receiver of a postfix (`.name`, `[i]`): parenthesized unless it is an atom.
std::string asReceiver(const RenderedOperand &operand);

} // namespace primec
