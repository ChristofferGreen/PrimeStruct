#pragma once

// The token view of one source file that the raise-lint rules read (RaiseLint.h): the tokens of the text exactly as the
// user wrote it, each with its byte range, and the helpers that find the end of a group and split a call's arguments.

#include "primec/frontend/Token.h"

#include <cstddef>
#include <string>
#include <vector>

namespace primec {

// One rewrite a rule proposes: the byte range [begin, end) of the file text and the text that replaces it. The lint
// reports it only when the program with the rewrite applied canonicalizes to the text of the original.
struct RaiseCandidate {
  size_t begin = 0;
  size_t end = 0;
  std::string replacement;
  std::string message;
};

class RaiseScan {
public:
  // False when the text does not lex (an unterminated string or comment): such a file has no candidates.
  static bool make(const std::string &text, RaiseScan &out);

  const std::string &text() const {
    return *text_;
  }
  const std::vector<Token> &tokens() const {
    return tokens_;
  }
  size_t begin(size_t index) const {
    return tokens_[index].span.start;
  }
  size_t end(size_t index) const {
    return tokens_[index].span.end;
  }
  // The source text of the token range [first, last].
  std::string slice(size_t first, size_t last) const;
  // The index of the token that closes the group opened by the token at `open` (`(`, `[`, `{`), or tokens().size()
  // when the text ends first.
  size_t closing(size_t open) const;
  // The token ranges (first, last; inclusive) of the comma-separated arguments between `open` and its closing token.
  // Empty when a range has no tokens (`f(a,,b)`). Commas inside nested groups do not split.
  std::vector<std::pair<size_t, size_t>> arguments(size_t open, size_t close) const;

private:
  const std::string *text_ = nullptr;
  std::vector<Token> tokens_;
};

// The 1-based line and column of byte `offset` in `text` (a column counts bytes).
void raiseLintPosition(const std::string &text, size_t offset, int &line, int &column);

} // namespace primec
