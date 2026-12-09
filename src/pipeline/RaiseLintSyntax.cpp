#include "RaiseLintRender.h"
#include "RaiseLintRules.h"

#include <optional>
#include <string>

namespace primec {
namespace {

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

// Whether the tokens [first, last] are `name() { ... }`: a named block, as `then`, `else` and `do` write one.
bool isNamedBlock(const RaiseScan &scan, size_t first, size_t last, const char *name) {
  const std::vector<Token> &tokens = scan.tokens();
  return last >= first + 4 && tokens[first].kind == TokenKind::Identifier &&
         tokens[first].text == name && tokens[first + 1].kind == TokenKind::LParen &&
         tokens[first + 2].kind == TokenKind::RParen &&
         tokens[first + 3].kind == TokenKind::LBrace && scan.closing(first + 3) == last;
}

// The text between the braces of the named block [first, last].
std::string blockInterior(const RaiseScan &scan, size_t first, size_t last) {
  const size_t open = first + 3;
  return scan.text().substr(scan.end(open), scan.begin(last) - scan.end(open));
}

bool isBlank(const std::string &text) {
  return text.find_first_not_of(" \t\r\n") == std::string::npos;
}

// `if(condition, then() { ... }, else() { ... })` written as a statement.
std::optional<std::string> surfaceIf(const RaiseScan &scan,
                                     const std::vector<std::pair<size_t, size_t>> &arguments) {
  if (arguments.size() != 3 ||
      !isNamedBlock(scan, arguments[1].first, arguments[1].second, "then") ||
      !isNamedBlock(scan, arguments[2].first, arguments[2].second, "else")) {
    return std::nullopt;
  }
  const std::string otherwise = blockInterior(scan, arguments[2].first, arguments[2].second);
  std::string text = "if(" + scan.slice(arguments[0].first, arguments[0].second) + ") {" +
                     blockInterior(scan, arguments[1].first, arguments[1].second) + "}";
  if (!isBlank(otherwise)) {
    text += " else {" + otherwise + "}";
  }
  return text;
}

// `loop(count, do() { ... })` and `while(condition, do() { ... })` written as a statement.
std::optional<std::string> surfaceLoop(const RaiseScan &scan,
                                       const std::string &name,
                                       const std::vector<std::pair<size_t, size_t>> &arguments) {
  if (arguments.size() != 2 || !isNamedBlock(scan, arguments[1].first, arguments[1].second, "do")) {
    return std::nullopt;
  }
  return name + "(" + scan.slice(arguments[0].first, arguments[0].second) + ") {" +
         blockInterior(scan, arguments[1].first, arguments[1].second) + "}";
}

} // namespace

std::vector<RaiseCandidate> scanIndexCalls(const RaiseScan &scan) {
  std::vector<RaiseCandidate> candidates;
  const std::vector<Token> &tokens = scan.tokens();
  for (size_t i = 0; i + 1 < tokens.size(); ++i) {
    if (tokens[i].kind != TokenKind::Identifier || tokens[i].text != "at" ||
        tokens[i + 1].kind != TokenKind::LParen) {
      continue;
    }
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
    const auto arguments = scan.arguments(i + 1, close);
    if (arguments.size() != 2) {
      continue;
    }
    const std::optional<RenderedOperand> receiver =
        renderOperand(scan, arguments[0].first, arguments[0].second);
    const std::optional<RenderedOperand> index =
        renderOperand(scan, arguments[1].first, arguments[1].second);
    if (!receiver.has_value() || !index.has_value()) {
      continue;
    }
    RaiseCandidate candidate;
    candidate.begin = scan.begin(i);
    candidate.end = scan.end(close);
    candidate.replacement = asReceiver(*receiver) + "[" + index->text + "]";
    candidate.message = "`at(...)` reads as an index: write `" + candidate.replacement + "`";
    candidates.push_back(std::move(candidate));
    i = close;
  }
  return candidates;
}

std::vector<RaiseCandidate> scanControlCalls(const RaiseScan &scan) {
  std::vector<RaiseCandidate> candidates;
  const std::vector<Token> &tokens = scan.tokens();
  for (size_t i = 0; i + 1 < tokens.size(); ++i) {
    if (tokens[i].kind != TokenKind::Identifier || tokens[i + 1].kind != TokenKind::LParen ||
        (tokens[i].text != "if" && tokens[i].text != "loop" && tokens[i].text != "while") ||
        !startsStatement(tokens, i)) {
      continue;
    }
    const size_t close = scan.closing(i + 1);
    if (close >= tokens.size()) {
      continue;
    }
    // A named block whose braces hold a comment keeps it in the interior text; the other parts must have none.
    const auto arguments = scan.arguments(i + 1, close);
    std::optional<std::string> surface;
    if (tokens[i].text == "if") {
      surface = surfaceIf(scan, arguments);
    } else {
      surface = surfaceLoop(scan, tokens[i].text, arguments);
    }
    if (!surface.has_value() || commentBetween(scan, i + 1, arguments[0].first) ||
        commentBetween(scan, arguments[0].first, arguments[0].second)) {
      continue;
    }
    RaiseCandidate candidate;
    candidate.begin = scan.begin(i);
    candidate.end = scan.end(close);
    candidate.replacement = *surface;
    candidate.message = "`" + tokens[i].text + "(..., " + (tokens[i].text == "if" ? "then" : "do") +
                        "() {...})` has the block form: write `" + tokens[i].text + "(...) {...}`";
    candidates.push_back(std::move(candidate));
    i = close;
  }
  return candidates;
}

} // namespace primec
