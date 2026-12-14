#include "RaiseLintRules.h"

#include <cctype>
#include <string>

namespace primec {
namespace {

// The length of the type suffix of the number `text` (`i32` in `0i32`), or 0 when it has none. A float suffix does not
// follow a hexadecimal number: `f` is one of its digits.
size_t suffixLength(const std::string &text) {
  if (text.empty() || std::isdigit(static_cast<unsigned char>(text[0])) == 0) {
    return 0;
  }
  const bool hexadecimal = text.size() > 1 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
  for (const char *suffix : {"i32", "i64", "u64", "i16", "u16", "u32"}) {
    if (text.size() > 3 && text.compare(text.size() - 3, 3, suffix) == 0) {
      return 3;
    }
  }
  if (!hexadecimal) {
    for (const char *suffix : {"f32", "f64"}) {
      if (text.size() > 3 && text.compare(text.size() - 3, 3, suffix) == 0) {
        return 3;
      }
    }
  }
  if (text.size() > 2 && (text.compare(text.size() - 2, 2, "u8") == 0 ||
                          text.compare(text.size() - 2, 2, "i8") == 0)) {
    return 2;
  }
  return 0;
}

} // namespace

std::vector<RaiseCandidate> scanLiteralSuffixes(const RaiseScan &scan) {
  std::vector<RaiseCandidate> candidates;
  const std::vector<Token> &tokens = scan.tokens();
  for (size_t i = 0; i < tokens.size(); ++i) {
    if (tokens[i].kind != TokenKind::Number) {
      continue;
    }
    const std::string &text = tokens[i].text;
    const size_t length = suffixLength(text);
    if (length == 0) {
      continue;
    }
    RaiseCandidate candidate;
    candidate.begin = scan.begin(i);
    candidate.end = scan.end(i);
    candidate.replacement = text.substr(0, text.size() - length);
    candidate.message = "the `" + text.substr(text.size() - length) +
                        "` suffix is implied: write `" + candidate.replacement + "`";
    candidates.push_back(std::move(candidate));
  }
  return candidates;
}

const std::vector<RaiseRule> &raiseRules() {
  static const std::vector<RaiseRule> rules = {
      {"PSL0001", "literal-suffix", scanLiteralSuffixes, RaiseComparison::Canonical},
      {"PSL0002", "operator-call", scanOperatorCalls, RaiseComparison::Canonical},
      {"PSL0003", "index-call", scanIndexCalls, RaiseComparison::Canonical},
      {"PSL0004", "control-call", scanControlCalls, RaiseComparison::Canonical},
      {"PSL0006", "inferred-binding-type", scanInferredBindingTypes, RaiseComparison::Inferred},
      {"PSL0007",
       "inferred-template-arguments",
       scanInferredTemplateArguments,
       RaiseComparison::Inferred},
      {"PSL0008", "method-call", scanMethodCalls, RaiseComparison::Calls},
  };
  return rules;
}

} // namespace primec
