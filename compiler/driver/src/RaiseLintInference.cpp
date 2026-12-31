#include "RaiseLintRender.h"
#include "RaiseLintRules.h"

#include <string>
#include <unordered_set>
#include <vector>

namespace primec {
namespace {

// The words of a binding's transform list that only qualify it; any other word is the written type.
bool isQualifierWord(const std::string &word) {
  return word == "public" || word == "private" || word == "static" || word == "mut" ||
         word == "ctor_only" || word == "copy" || word == "move" || word == "restrict" ||
         word == "effects" || word == "capabilities" || word == "align_bytes" ||
         word == "align_kbytes";
}

// The index of the token after the angle group that opens at `open`, or tokens.size() when it does not close.
size_t afterAngles(const std::vector<Token> &tokens, size_t open) {
  int depth = 0;
  for (size_t i = open; i < tokens.size(); ++i) {
    if (tokens[i].kind == TokenKind::LAngle) {
      ++depth;
    } else if (tokens[i].kind == TokenKind::RAngle) {
      if (--depth == 0) {
        return i + 1;
      }
    } else if (tokens[i].kind == TokenKind::LBrace || tokens[i].kind == TokenKind::RBrace ||
               tokens[i].kind == TokenKind::Semicolon) {
      break;
    }
  }
  return tokens.size();
}

// One word of a transform list: the token range [first, last] of a name with its path, template arguments and
// arguments.
struct Word {
  size_t first = 0;
  size_t last = 0;
  std::string name;
};

// The words between the brackets `open` and `close`, or none when the list holds a token this rule does not read.
bool splitWords(const RaiseScan &scan, size_t open, size_t close, std::vector<Word> &words) {
  const std::vector<Token> &tokens = scan.tokens();
  size_t i = open + 1;
  while (i < close) {
    if (tokens[i].kind == TokenKind::Comma) {
      ++i;
      continue;
    }
    Word word;
    word.first = i;
    if (tokens[i].kind == TokenKind::Slash) {
      ++i;
    }
    while (i < close && tokens[i].kind == TokenKind::Identifier) {
      word.name = tokens[i].text;
      ++i;
      if (i < close && tokens[i].kind == TokenKind::Slash) {
        ++i;
        continue;
      }
      break;
    }
    if (word.name.empty()) {
      return false;
    }
    if (i < close && tokens[i].kind == TokenKind::LAngle) {
      i = afterAngles(tokens, i);
      if (i > close) {
        return false;
      }
    }
    if (i < close && tokens[i].kind == TokenKind::LParen) {
      const size_t end = scan.closing(i);
      if (end >= close) {
        return false;
      }
      i = end + 1;
    }
    word.last = i - 1;
    words.push_back(std::move(word));
  }
  return true;
}

bool isFieldTypeDefinition(const std::vector<Word> &words) {
  for (const Word &word : words) {
    if (word.name == "struct" || word.name == "pod" || word.name == "handle" ||
        word.name == "gpu_lane" || word.name == "enum" || word.name == "sum") {
      return true;
    }
  }
  return false;
}

struct SkippedBodies {
  std::unordered_set<size_t> fieldBraces;
  std::unordered_set<size_t> genericBraces;
};

SkippedBodies collectSkippedBodyOpenBraces(const RaiseScan &scan) {
  SkippedBodies skipped;
  const std::vector<Token> &tokens = scan.tokens();
  for (size_t i = 0; i + 4 < tokens.size(); ++i) {
    if (tokens[i].kind != TokenKind::LBracket) {
      continue;
    }
    if (i > 0 && tokens[i - 1].kind != TokenKind::LBrace &&
        tokens[i - 1].kind != TokenKind::RBrace && tokens[i - 1].kind != TokenKind::Semicolon &&
        !startsStatement(tokens, i)) {
      // Allow `[struct]` immediately after `import /path/*` or `import<"file.prime">`.
      if (tokens[i - 1].kind != TokenKind::Star && tokens[i - 1].kind != TokenKind::Identifier &&
          tokens[i - 1].kind != TokenKind::RAngle) {
        continue;
      }
    }
    const size_t close = scan.closing(i);
    if (close + 1 >= tokens.size() || tokens[close + 1].kind != TokenKind::Identifier) {
      continue;
    }
    std::vector<Word> words;
    if (!splitWords(scan, i, close, words)) {
      continue;
    }
    const bool isFieldType = isFieldTypeDefinition(words);
    size_t cursor = close + 2;
    const bool hasTemplateArgs = cursor < tokens.size() && tokens[cursor].kind == TokenKind::LAngle;
    if (!isFieldType && !hasTemplateArgs) {
      continue;
    }
    if (hasTemplateArgs) {
      cursor = afterAngles(tokens, cursor);
    }
    if (cursor < tokens.size() && tokens[cursor].kind == TokenKind::LBrace) {
      if (isFieldType) {
        skipped.fieldBraces.insert(cursor);
      } else {
        skipped.genericBraces.insert(cursor);
      }
      continue;
    }
    if (cursor >= tokens.size() || tokens[cursor].kind != TokenKind::LParen) {
      continue;
    }
    const size_t paramsClose = scan.closing(cursor);
    if (paramsClose + 1 < tokens.size() && tokens[paramsClose + 1].kind == TokenKind::LBrace) {
      if (isFieldType) {
        skipped.fieldBraces.insert(paramsClose + 1);
      } else {
        skipped.genericBraces.insert(paramsClose + 1);
      }
    }
  }
  return skipped;
}

} // namespace

std::vector<RaiseCandidate> scanInferredBindingTypes(const RaiseScan &scan) {
  std::vector<RaiseCandidate> candidates;
  const std::vector<Token> &tokens = scan.tokens();
  const SkippedBodies skipped = collectSkippedBodyOpenBraces(scan);
  std::vector<bool> braceIsFieldBody;
  int genericDepth = 0;
  for (size_t i = 0; i + 3 < tokens.size(); ++i) {
    if (tokens[i].kind == TokenKind::LBrace) {
      if (genericDepth > 0 || skipped.genericBraces.count(i) != 0) {
        ++genericDepth;
      }
      const bool inFieldBody = !braceIsFieldBody.empty() && braceIsFieldBody.back();
      const bool isMethodBody = inFieldBody && i > 0 && tokens[i - 1].kind == TokenKind::RParen;
      braceIsFieldBody.push_back(skipped.fieldBraces.count(i) != 0 ||
                                 (inFieldBody && !isMethodBody));
      continue;
    }
    if (tokens[i].kind == TokenKind::RBrace) {
      if (genericDepth > 0) {
        --genericDepth;
      }
      if (!braceIsFieldBody.empty()) {
        braceIsFieldBody.pop_back();
      }
      continue;
    }
    if (genericDepth > 0) {
      continue;
    }
    if (tokens[i].kind != TokenKind::LBracket || !startsStatement(tokens, i)) {
      continue;
    }
    if (!braceIsFieldBody.empty() && braceIsFieldBody.back()) {
      continue;
    }
    const size_t close = scan.closing(i);
    if (close + 2 >= tokens.size() || tokens[close + 1].kind != TokenKind::Identifier ||
        tokens[close + 2].kind != TokenKind::LBrace || commentBetween(scan, i, close)) {
      continue;
    }
    // `[T] name{[attr] expr}` cannot drop `T`: the parser rejects an untyped binding whose initializer starts with `[`.
    if (close + 3 < tokens.size() && tokens[close + 3].kind == TokenKind::LBracket) {
      continue;
    }
    std::vector<Word> words;
    if (!splitWords(scan, i, close, words) || isFieldTypeDefinition(words)) {
      continue;
    }
    // One word names the type and the others qualify the binding; a list that is not so shaped is left alone.
    size_t typeWord = words.size();
    bool single = true;
    for (size_t w = 0; w < words.size(); ++w) {
      if (isQualifierWord(words[w].name)) {
        continue;
      }
      single = single && typeWord == words.size();
      typeWord = w;
    }
    if (!single || typeWord == words.size()) {
      continue;
    }
    // `dropWrittenType` in CanonicalProgramText treats transforms with template args as qualifiers and keeps them,
    // so a binding whose type has `<...>` can never compare equal in `inferredCanonicalProgramText`.
    bool hasTemplateArgs = false;
    for (size_t t = words[typeWord].first; t <= words[typeWord].last; ++t) {
      if (tokens[t].kind == TokenKind::LAngle) {
        hasTemplateArgs = true;
        break;
      }
    }
    if (hasTemplateArgs) {
      continue;
    }
    RaiseCandidate candidate;
    const std::string typeText = scan.slice(words[typeWord].first, words[typeWord].last);
    if (words.size() == 1) {
      // `[T] name{...}` becomes `name{...}`.
      candidate.begin = scan.begin(i);
      candidate.end = scan.begin(close + 1);
    } else {
      std::string kept;
      for (size_t w = 0; w < words.size(); ++w) {
        if (w != typeWord) {
          kept += (kept.empty() ? "" : " ") + scan.slice(words[w].first, words[w].last);
        }
      }
      candidate.begin = scan.begin(i);
      candidate.end = scan.end(close);
      candidate.replacement = "[" + kept + "]";
    }
    candidate.message = "the type `" + typeText + "` of `" + tokens[close + 1].text +
                        "` is the one inference gives: leave it out";
    candidates.push_back(std::move(candidate));
    i = close;
  }
  return candidates;
}

std::vector<RaiseCandidate> scanInferredTemplateArguments(const RaiseScan &scan) {
  std::vector<RaiseCandidate> candidates;
  const std::vector<Token> &tokens = scan.tokens();
  const SkippedBodies skipped = collectSkippedBodyOpenBraces(scan);
  std::vector<bool> braceIsFieldBody;
  int genericDepth = 0;
  for (size_t i = 0; i + 2 < tokens.size(); ++i) {
    if (tokens[i].kind == TokenKind::LBrace) {
      if (genericDepth > 0 || skipped.genericBraces.count(i) != 0) {
        ++genericDepth;
      }
      const bool inFieldBody = !braceIsFieldBody.empty() && braceIsFieldBody.back();
      const bool isMethodBody = inFieldBody && i > 0 && tokens[i - 1].kind == TokenKind::RParen;
      braceIsFieldBody.push_back(skipped.fieldBraces.count(i) != 0 ||
                                 (inFieldBody && !isMethodBody));
      continue;
    }
    if (tokens[i].kind == TokenKind::RBrace) {
      if (genericDepth > 0) {
        --genericDepth;
      }
      if (!braceIsFieldBody.empty()) {
        braceIsFieldBody.pop_back();
      }
      continue;
    }
    if (genericDepth > 0 || (!braceIsFieldBody.empty() && braceIsFieldBody.back())) {
      continue;
    }
    if (tokens[i].kind != TokenKind::Identifier || tokens[i + 1].kind != TokenKind::LAngle) {
      continue;
    }
    // A declaration (`[public] name<T>(...)`) and a conversion (`convert<T>(x)`), which has no other way to say its
    // type, are not calls whose arguments are inferred.
    if (tokens[i].text == "convert" || (i > 0 && tokens[i - 1].kind == TokenKind::RBracket)) {
      continue;
    }
    const size_t after = afterAngles(tokens, i + 1);
    if (after >= tokens.size() || tokens[after].kind != TokenKind::LParen) {
      continue;
    }
    const size_t close = scan.closing(after);
    if (close >= tokens.size() || close == after + 1 ||
        (close + 1 < tokens.size() && tokens[close + 1].kind == TokenKind::LBrace &&
         startsStatement(tokens, i)) ||
        commentBetween(scan, i + 1, after)) {
      continue;
    }
    RaiseCandidate candidate;
    candidate.begin = scan.begin(i + 1);
    candidate.end = scan.begin(after);
    candidate.message =
        "the template arguments of `" + tokens[i].text + "` are inferred: leave them out";
    candidates.push_back(std::move(candidate));
  }
  return candidates;
}

} // namespace primec
