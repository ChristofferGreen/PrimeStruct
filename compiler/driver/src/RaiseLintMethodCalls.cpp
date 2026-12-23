#include "RaiseLintRender.h"
#include "RaiseLintRules.h"

#include <string>
#include <vector>

namespace primec {
namespace {

// The calls that are syntax of the language or have an operator spelling of their own; none reads as a method.
bool isLanguageCall(const std::string &name) {
  return name == "return" || name == "if" || name == "else" || name == "while" || name == "loop" ||
         name == "for" || name == "repeat" || name == "convert" || isOperatorHelper(name);
}

} // namespace

std::vector<RaiseCandidate> scanMethodCalls(const RaiseScan &scan) {
  std::vector<RaiseCandidate> candidates;
  const std::vector<Token> &tokens = scan.tokens();
  for (size_t i = 0; i + 1 < tokens.size(); ++i) {
    // Skip transform lists (`[test void effects(heap_alloc)]`): their calls are attributes, not method calls.
    if (tokens[i].kind == TokenKind::LBracket && startsStatement(tokens, i)) {
      const size_t close = scan.closing(i);
      if (close < tokens.size()) {
        i = close;
        continue;
      }
    }
    if (tokens[i].kind != TokenKind::Identifier || tokens[i + 1].kind != TokenKind::LParen ||
        isLanguageCall(tokens[i].text)) {
      continue;
    }
    // A method, a path or a declaration (`[public] name(...)`) is not a free call.
    if (i > 0 && (tokens[i - 1].kind == TokenKind::Dot || tokens[i - 1].kind == TokenKind::Slash ||
                  tokens[i - 1].kind == TokenKind::RBracket)) {
      continue;
    }
    const size_t close = scan.closing(i + 1);
    if (close >= tokens.size() ||
        (close + 1 < tokens.size() && tokens[close + 1].kind == TokenKind::LBrace) ||
        commentBetween(scan, i, close)) {
      continue;
    }
    const auto arguments = scan.arguments(i + 1, close);
    if (arguments.empty() || tokens[arguments[0].first].kind == TokenKind::LBracket ||
        !isAtomRange(scan, arguments[0].first, arguments[0].second)) {
      continue;
    }
    std::string rest;
    for (size_t a = 1; a < arguments.size(); ++a) {
      rest += (a > 1 ? ", " : "") + scan.slice(arguments[a].first, arguments[a].second);
    }
    const std::string receiver = scan.slice(arguments[0].first, arguments[0].second);
    RaiseCandidate candidate;
    candidate.begin = scan.begin(i);
    candidate.end = scan.end(close);
    candidate.replacement = receiver + "." + tokens[i].text + "(" + rest + ")";
    candidate.message = "`" + tokens[i].text + "(" + receiver +
                        ", ...)` reads as a method call: write `" + candidate.replacement + "`";
    candidates.push_back(std::move(candidate));
    i = close;
  }
  return candidates;
}

} // namespace primec
