#include "TextFilterPipelineInternal.h"

#include "TextFilterHelpers.h"

#include <cctype>
#include <string_view>

namespace primec {
using namespace text_filter;

namespace {
struct BinaryOperatorInfo {
  std::string_view token;
  const char *name;
  int precedence;
  bool rightAssociative;
};

constexpr BinaryOperatorInfo kBinaryOperators[] = {
    {"||", "or", 2, false},
    {"&&", "and", 3, false},
    {"==", "equal", 4, false},
    {"!=", "not_equal", 4, false},
    {">=", "greater_equal", 5, false},
    {"<=", "less_equal", 5, false},
    {">", "greater_than", 5, false},
    {"<", "less_than", 5, false},
    {"+", "plus", 6, false},
    {"-", "minus", 6, false},
    {"*", "multiply", 7, false},
    {"/", "divide", 7, false},
    {"=", "assign", 1, true},
};

bool isIdentifierStartChar(char c) {
  return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

bool isIdentifierBodyChar(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.';
}

bool isBoundaryChar(char c) {
  return c == ',' || c == ';' || c == ')' || c == ']' || c == '}' || c == '{' || c == ':';
}

bool matchNonOperandKeyword(const std::string &input, size_t pos, std::string_view &out) {
  static const std::string_view keywords[] = {"return", "import", "namespace", "if", "else", "for", "while",
                                              "loop"};
  for (const auto &keyword : keywords) {
    if (input.compare(pos, keyword.size(), keyword) != 0) {
      continue;
    }
    if (pos > 0 && isTokenChar(input[pos - 1])) {
      continue;
    }
    size_t end = pos + keyword.size();
    if (end < input.size() && isTokenChar(input[end])) {
      continue;
    }
    out = keyword;
    return true;
  }
  return false;
}

bool matchBinaryOperator(const std::string &input, size_t pos, BinaryOperatorInfo &out) {
  for (const auto &op : kBinaryOperators) {
    if (input.compare(pos, op.token.size(), op.token) != 0) {
      continue;
    }
    if (op.token.size() == 1 && op.token[0] == '/' && pos + 1 < input.size()) {
      if (input[pos + 1] == '/' || input[pos + 1] == '*') {
        return false;
      }
    }
    if (op.token == "<" && looksLikeTemplateList(input, pos)) {
      return false;
    }
    if (op.token == ">" && looksLikeTemplateListClose(input, pos)) {
      return false;
    }
    out = op;
    return true;
  }
  return false;
}

bool isAllowedUnclosedOffset(const std::vector<size_t> *allowedOffsets, size_t offset) {
  if (allowedOffsets == nullptr) {
    return false;
  }
  for (size_t allowed : *allowedOffsets) {
    if (allowed == offset) {
      return true;
    }
  }
  return false;
}

bool parseExpressionWithPrecedence(const Text &input,
                                   size_t &pos,
                                   int minPrec,
                                   Text &out,
                                   std::string &error,
                                   const std::vector<size_t> *allowedUnclosedOffsets,
                                   bool allowTopLevelUnclosed);

bool parsePrimaryExpression(const Text &input,
                            size_t &pos,
                            Text &out,
                            std::string &error,
                            const std::vector<size_t> *allowedUnclosedOffsets,
                            bool allowTopLevelUnclosed) {
  size_t start = pos;
  if (start >= input.size()) {
    return false;
  }
  Text token;
  bool fromParen = false;
  if (input[start] == '(') {
    size_t close = findMatchingClose(input, start, '(', ')');
    if (close == std::string::npos) {
      if (allowTopLevelUnclosed || isAllowedUnclosedOffset(allowedUnclosedOffsets, start)) {
        return false;
      }
      error = "unterminated parenthesis";
      return false;
    }
    const Text inner = input.substr(start + 1, close - (start + 1));
    Text rewritten;
    if (!rewriteBinaryOperatorsWithPrecedence(inner, rewritten, error, nullptr, true)) {
      return false;
    }
    token.pushCopy(input, start);
    token.append(rewritten);
    token.pushCopy(input, close);
    pos = close + 1;
    fromParen = true;
  } else if (input[start] == '"' || input[start] == '\'') {
    size_t end = skipQuotedForward(input, start);
    if (end == std::string::npos) {
      error = "unterminated string literal";
      return false;
    }
    size_t suffixStart = end;
    size_t suffixEnd = suffixStart;
    if (suffixStart < input.size() && isStringSuffixStart(input[suffixStart])) {
      ++suffixEnd;
      while (suffixEnd < input.size() && isStringSuffixBody(input[suffixEnd])) {
        ++suffixEnd;
      }
      end = suffixEnd;
    }
    out = input.substr(start, end - start);
    pos = end;
    return true;
  } else if (input[start] == 'R' && start + 2 < input.size() && input[start + 1] == '"' &&
             input[start + 2] == '(') {
    size_t close = input.find(")\"", start + 3);
    if (close == std::string::npos) {
      error = "unterminated raw string literal";
      return false;
    }
    size_t end = close + 2;
    size_t suffixEnd = end;
    if (suffixEnd < input.size() && isStringSuffixStart(input[suffixEnd])) {
      ++suffixEnd;
      while (suffixEnd < input.size() && isStringSuffixBody(input[suffixEnd])) {
        ++suffixEnd;
      }
      end = suffixEnd;
    }
    out = input.substr(start, end - start);
    pos = end;
    return true;
  } else if (isDigitChar(input[start]) ||
             (input[start] == '-' && start + 1 < input.size() && isDigitChar(input[start + 1]))) {
    size_t numberStart = start;
    size_t end = start;
    if (input[start] == '-') {
      end = findRightTokenEnd(input, start + 1);
    } else {
      end = findRightTokenEnd(input, start);
    }
    if (end == std::string::npos || end == numberStart) {
      return false;
    }
    out = input.substr(numberStart, end - numberStart);
    pos = end;
    return true;
  } else if (input[start] == '/' && !isCommentStart(input, start)) {
    if (start == 0 || isSeparator(input[start - 1]) || input[start - 1] == '.') {
      size_t end = start + 1;
      while (end < input.size() && !isSeparator(input[end])) {
        ++end;
      }
      token = input.substr(start, end - start);
      pos = end;
    } else {
      return false;
    }
  } else if (!fromParen) {
    if (!isIdentifierStartChar(input[start])) {
      return false;
    }
    size_t end = start + 1;
    while (end < input.size() && isIdentifierBodyChar(input[end])) {
      if (input[end] == '.' && end + 1 < input.size() && input[end + 1] == '/') {
        break;
      }
      ++end;
    }
    token = input.substr(start, end - start);
    pos = end;
  }
  // Set after a `.name` member that follows a call or an index, so a further `.name` continues the chain
  // (`v[i].field.method()`).
  bool afterMember = false;
  const bool pickHead = !fromParen && token == "pick";
  bool tookPickArms = false;
  while (true) {
    size_t scan = pos;
    while (scan < input.size() && std::isspace(static_cast<unsigned char>(input[scan]))) {
      ++scan;
    }
    const size_t lineBreak = input.find_first_of("\r\n", pos);
    const bool sawLineBreak = lineBreak != std::string::npos && lineBreak < scan;
    if (scan < input.size() && isCommentStart(input, scan)) {
      break;
    }
    if (sawLineBreak && scan < input.size() && input[scan] == '[') {
      break;
    }
    if (!fromParen && scan < input.size() && input[scan] == '<' &&
        looksLikeTemplateList(input, scan)) {
      size_t close = findMatchingClose(input, scan, '<', '>');
      if (close == std::string::npos) {
        error = "unterminated template list";
        return false;
      }
      token.append(input.substr(scan, close - scan + 1));
      pos = close + 1;
      continue;
    }
    // `Type{...}` brace construction: the braces follow the type name or template list with no space
    // (a block body such as `then() {` is separated by one, and `main(){` / `if(c){` end in `)`).
    if (!fromParen && !token.empty() && token.back() != ')' && token.back() != ']' && scan == pos &&
        scan < input.size() && input[scan] == '{') {
      size_t close = findMatchingClose(input, scan, '{', '}');
      if (close == std::string::npos) {
        if (allowTopLevelUnclosed || isAllowedUnclosedOffset(allowedUnclosedOffsets, scan)) {
          return false;
        }
        error = "unterminated brace construction";
        return false;
      }
      const Text inner = input.substr(scan + 1, close - (scan + 1));
      Text rewritten;
      if (!rewriteBinaryOperatorsWithPrecedence(inner, rewritten, error, nullptr, true)) {
        return false;
      }
      token.pushCopy(input, scan);
      token.append(rewritten);
      token.pushCopy(input, close);
      pos = close + 1;
      continue;
    }
    // `?` after an operand is the postfix try: it binds tighter than any binary operator (`x? + 1`,
    // `1 + x?`), so it belongs to the operand.
    if (scan == pos && scan < input.size() && input[scan] == '?') {
      token.pushCopy(input, scan);
      pos = scan + 1;
      fromParen = false;
      continue;
    }
    // `.name` after a call, an index or such a member (`a.f().g(y)`, `v[i].name.count()`, `(a + b).x`):
    // the member name is part of the same operand.
    if (scan == pos && scan + 1 < input.size() && input[scan] == '.' &&
        isIdentifierStartChar(input[scan + 1]) && !token.empty() &&
        (token.back() == ')' || token.back() == ']' || token.back() == '?' || afterMember)) {
      size_t end = scan + 2;
      while (end < input.size() && isIdentifierBodyChar(input[end]) && input[end] != '.') {
        ++end;
      }
      token.append(input.substr(scan, end - scan));
      pos = end;
      afterMember = true;
      fromParen = false;
      continue;
    }
    afterMember = false;
    if (scan < input.size() && ((!fromParen && input[scan] == '(') ||
                                (input[scan] == '[' && (!fromParen || scan == pos)))) {
      char openChar = input[scan];
      char closeChar = openChar == '(' ? ')' : ']';
      size_t close = findMatchingClose(input, scan, openChar, closeChar);
      if (close == std::string::npos) {
        if (allowTopLevelUnclosed || isAllowedUnclosedOffset(allowedUnclosedOffsets, scan)) {
          return false;
        }
        error = openChar == '(' ? "unterminated call arguments" : "unterminated index expression";
        return false;
      }
      const Text inner = input.substr(scan + 1, close - (scan + 1));
      Text rewritten;
      if (!rewriteBinaryOperatorsWithPrecedence(inner, rewritten, error, nullptr, true)) {
        return false;
      }
      token.pushCopy(input, scan);
      token.append(rewritten);
      token.pushCopy(input, close);
      pos = close + 1;
      fromParen = false;
      // `pick(subject) { arms }`: the arms block is part of the operand, also when its brace opens on a later
      // line, so the whole `pick` is the right side of `name = pick(...) { ... }`.
      if (pickHead && openChar == '(' && !tookPickArms) {
        tookPickArms = true;
        size_t armsStart = pos;
        while (armsStart < input.size() &&
               std::isspace(static_cast<unsigned char>(input[armsStart])) != 0) {
          ++armsStart;
        }
        if (armsStart < input.size() && input[armsStart] == '{') {
          const size_t armsClose = findMatchingClose(input, armsStart, '{', '}');
          if (armsClose == std::string::npos) {
            if (allowTopLevelUnclosed ||
                isAllowedUnclosedOffset(allowedUnclosedOffsets, armsStart)) {
              return false;
            }
            error = "unterminated pick arms";
            return false;
          }
          Text arms;
          if (!rewriteBinaryOperatorsWithPrecedence(
                  input.substr(armsStart + 1, armsClose - (armsStart + 1)),
                  arms,
                  error,
                  nullptr,
                  true)) {
            return false;
          }
          token.append(input.substr(pos, armsStart - pos));
          token.pushCopy(input, armsStart);
          token.append(arms);
          token.pushCopy(input, armsClose);
          pos = armsClose + 1;
          break;
        }
      }
      continue;
    }
    break;
  }
  out = token;
  return true;
}

bool parseExpressionWithPrecedence(const Text &input,
                                   size_t &pos,
                                   int minPrec,
                                   Text &out,
                                   std::string &error,
                                   const std::vector<size_t> *allowedUnclosedOffsets,
                                   bool allowTopLevelUnclosed) {
  size_t startPos = pos;
  while (pos < input.size() && std::isspace(static_cast<unsigned char>(input[pos]))) {
    ++pos;
  }
  if (pos < input.size() && isCommentStart(input, pos)) {
    return false;
  }
  Text left;
  if (!parsePrimaryExpression(
          input, pos, left, error, allowedUnclosedOffsets, allowTopLevelUnclosed)) {
    return false;
  }
  while (pos <= input.size()) {
    size_t whitespaceStart = pos;
    while (pos < input.size() && std::isspace(static_cast<unsigned char>(input[pos]))) {
      ++pos;
    }
    const bool sawLineBreak =
        input.find_first_of("\r\n", whitespaceStart) != std::string::npos &&
        input.find_first_of("\r\n", whitespaceStart) < pos;
    if (pos >= input.size()) {
      pos = whitespaceStart;
      break;
    }
    if (isBoundaryChar(input[pos]) || isCommentStart(input, pos)) {
      pos = whitespaceStart;
      break;
    }
    if (sawLineBreak && input[pos] == '/' && !isCommentStart(input, pos) && pos + 1 < input.size() &&
        isIdentifierStartChar(input[pos + 1])) {
      pos = whitespaceStart;
      break;
    }
    BinaryOperatorInfo op;
    if (!matchBinaryOperator(input, pos, op)) {
      pos = whitespaceStart;
      break;
    }
    if (op.precedence < minPrec) {
      pos = whitespaceStart;
      break;
    }
    pos += op.token.size();
    while (pos < input.size() && std::isspace(static_cast<unsigned char>(input[pos]))) {
      ++pos;
    }
    if (pos < input.size() && isCommentStart(input, pos)) {
      return false;
    }
    Text right;
    int nextMin = op.precedence + (op.rightAssociative ? 0 : 1);
    if (!parseExpressionWithPrecedence(
            input, pos, nextMin, right, error, allowedUnclosedOffsets, false)) {
      return false;
    }
    const Text leftValue = stripOuterParens(left);
    const Text rightValue = stripOuterParens(right);
    Text call;
    call.append(op.name);
    call.append("(");
    call.append(leftValue);
    call.append(", ");
    call.append(rightValue);
    call.append(")");
    left = std::move(call);
  }
  if (pos == startPos) {
    return false;
  }
  out = left;
  return true;
}

} // namespace

bool rewriteBinaryOperatorsWithPrecedence(const Text &input,
                                          Text &output,
                                          std::string &error,
                                          const std::vector<UnmatchedDelimiter> *chunkOpeners,
                                          bool isNested) {
  std::vector<size_t> allowedUnclosedOffsets;
  if (chunkOpeners != nullptr) {
    bool hasBoundaryClosure = false;
    for (const auto &opener : *chunkOpeners) {
      if (opener.closesLater) {
        hasBoundaryClosure = true;
        break;
      }
    }
    if (hasBoundaryClosure) {
      const std::vector<UnmatchedDelimiter> localOpeners =
          scanUnmatchedDelimiters(input, 0, input.size());
      if (localOpeners.size() == chunkOpeners->size()) {
        bool charsMatch = true;
        for (size_t i = 0; i < localOpeners.size(); ++i) {
          if (localOpeners[i].openChar != (*chunkOpeners)[i].openChar) {
            charsMatch = false;
            break;
          }
        }
        if (charsMatch) {
          for (size_t i = 0; i < localOpeners.size(); ++i) {
            if ((*chunkOpeners)[i].closesLater) {
              allowedUnclosedOffsets.push_back(localOpeners[i].offset);
            }
          }
        }
      }
    }
  }
  const std::vector<size_t> *allowedPtr =
      allowedUnclosedOffsets.empty() ? nullptr : &allowedUnclosedOffsets;
  output.clear();
  size_t pos = 0;
  while (pos < input.size()) {
    std::string_view keyword;
    if (matchNonOperandKeyword(input, pos, keyword)) {
      output.append(input.substr(pos, keyword.size()));
      pos += keyword.size();
      if (keyword == "import") {
        size_t end = pos;
        while (end < input.size() && input[end] != '\n' && input[end] != ';') {
          ++end;
        }
        output.append(input.substr(pos, end - pos));
        pos = end;
        if (pos < input.size() && input[pos] == ';') {
          output.pushCopy(input, pos);
          ++pos;
        }
      }
      continue;
    }
    if (input[pos] == '/' && pos + 1 < input.size()) {
      if (input[pos + 1] == '/') {
        size_t end = pos + 2;
        while (end < input.size() && input[end] != '\n') {
          ++end;
        }
        output.append(input.substr(pos, end - pos));
        pos = end;
        continue;
      }
      if (input[pos + 1] == '*' && !isImportWildcardSlashStar(input, pos)) {
        size_t end = input.find("*/", pos + 2);
        if (end == std::string::npos) {
          error = "unterminated block comment";
          return false;
        }
        end += 2;
        output.append(input.substr(pos, end - pos));
        pos = end;
        continue;
      }
    }
    if (std::isspace(static_cast<unsigned char>(input[pos]))) {
      output.pushCopy(input, pos);
      ++pos;
      continue;
    }
    size_t exprPos = pos;
    Text rewritten;
    if (parseExpressionWithPrecedence(input, exprPos, 1, rewritten, error, allowedPtr, !isNested)) {
      output.append(rewritten);
      pos = exprPos;
      continue;
    }
    if (!error.empty()) {
      return false;
    }
    output.pushCopy(input, pos);
    ++pos;
  }
  return true;
}

} // namespace primec
