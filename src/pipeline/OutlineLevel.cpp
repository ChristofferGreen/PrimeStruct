#include "OutlineLevel.h"

#include "RaiseLintScan.h"

#include <algorithm>
#include <map>

namespace primec {
namespace {

bool endsWith(const std::string &text, const std::string &suffix) {
  return text.size() >= suffix.size() &&
         text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Whether the identifier names an unchecked form: `unsafe` itself or a name that ends in `_unsafe` (`at_unsafe`).
bool isUnsafeName(const std::string &name) {
  return name == "unsafe" || endsWith(name, "_unsafe");
}

// The index of the `>` that closes the template argument list opened by the `<` at `open`, or tokens().size().
size_t closingAngle(const RaiseScan &scan, size_t open) {
  const std::vector<Token> &tokens = scan.tokens();
  int depth = 0;
  for (size_t i = open; i < tokens.size(); ++i) {
    if (tokens[i].kind == TokenKind::LAngle) {
      ++depth;
    } else if (tokens[i].kind == TokenKind::RAngle) {
      --depth;
      if (depth == 0) {
        return i;
      }
    } else if (tokens[i].kind == TokenKind::LBrace || tokens[i].kind == TokenKind::RBrace ||
               tokens[i].kind == TokenKind::Semicolon) {
      break;
    }
  }
  return tokens.size();
}

// The byte offset of the start of each line of `text`.
std::vector<size_t> lineStarts(const std::string &text) {
  std::vector<size_t> starts{0};
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\n') {
      starts.push_back(i + 1);
    }
  }
  return starts;
}

size_t offsetOf(const std::vector<size_t> &starts, int line, int column) {
  if (line < 1) {
    return 0;
  }
  const size_t index = std::min(static_cast<size_t>(line - 1), starts.size() - 1);
  return starts[index] + static_cast<size_t>(std::max(column - 1, 0));
}

struct Position {
  int line = 0;
  int column = 0;
  bool before(const Position &other) const {
    return line != other.line ? line < other.line : column < other.column;
  }
};

// The innermost span among `indices` that holds `position`: the one that starts last. -1 when none does.
int innermost(const std::vector<LevelDefinitionSpan> &definitions,
              const std::vector<size_t> &indices,
              Position position) {
  int best = -1;
  Position bestStart;
  for (const size_t index : indices) {
    const LevelDefinitionSpan &span = definitions[index];
    const Position start{span.line, span.column};
    const Position end{span.endLine, span.endColumn};
    if (span.endLine <= 0 || position.before(start) || end.before(position)) {
      continue;
    }
    if (best < 0 || bestStart.before(start)) {
      best = static_cast<int>(index);
      bestStart = start;
    }
  }
  return best;
}

} // namespace

std::vector<std::pair<size_t, size_t>> lowLevelRanges(const std::string &text) {
  std::vector<std::pair<size_t, size_t>> ranges;
  RaiseScan scan;
  if (!RaiseScan::make(text, scan)) {
    return ranges;
  }
  const std::vector<Token> &tokens = scan.tokens();
  for (size_t i = 0; i < tokens.size(); ++i) {
    if (tokens[i].kind != TokenKind::Identifier) {
      continue;
    }
    const std::string &name = tokens[i].text;
    const bool nextIsCall = i + 1 < tokens.size() && tokens[i + 1].kind == TokenKind::LParen;
    if (name == "Pointer" || isUnsafeName(name)) {
      ranges.emplace_back(scan.begin(i), scan.end(i));
    } else if (!name.empty() && name.front() == '/' && nextIsCall &&
               (i == 0 || tokens[i - 1].kind != TokenKind::RBracket)) {
      // An explicit canonical call (`/std/math/sqrt(x)`); the name after a transform list is a definition.
      ranges.emplace_back(scan.begin(i), scan.end(i));
    } else if (i + 1 < tokens.size() && tokens[i + 1].kind == TokenKind::LAngle) {
      const size_t close = closingAngle(scan, i + 1);
      if (close + 1 < tokens.size() && tokens[close + 1].kind == TokenKind::LParen) {
        // Template arguments written on a call (`convert<i64>(x)`).
        ranges.emplace_back(scan.begin(i), scan.end(close));
      }
    }
  }
  return ranges;
}

LevelTally tallyLevel(const std::vector<LevelDefinitionSpan> &definitions,
                      const std::vector<RaiseFinding> &findings,
                      const std::vector<RaiseLintFile> &files) {
  LevelTally tally;
  tally.counts.assign(definitions.size(), LevelCounts{});
  tally.findingOwner.assign(findings.size(), -1);
  std::map<std::string, std::vector<size_t>> byFile;
  for (size_t i = 0; i < definitions.size(); ++i) {
    byFile[definitions[i].file].push_back(i);
  }
  for (size_t i = 0; i < findings.size(); ++i) {
    const auto spans = byFile.find(findings[i].file);
    if (spans == byFile.end()) {
      continue;
    }
    const int owner =
        innermost(definitions, spans->second, Position{findings[i].line, findings[i].column});
    tally.findingOwner[i] = owner;
    if (owner >= 0) {
      ++tally.counts[static_cast<size_t>(owner)].raisable;
    }
  }
  for (const RaiseLintFile &file : files) {
    const auto spans = byFile.find(file.path);
    if (spans == byFile.end() || isRaiseLintExempt(file.path)) {
      continue;
    }
    const std::vector<size_t> starts = lineStarts(file.text);
    std::vector<std::pair<size_t, size_t>> covered;
    for (const RaiseFinding &finding : findings) {
      if (finding.file == file.path) {
        covered.emplace_back(offsetOf(starts, finding.line, finding.column),
                             offsetOf(starts, finding.endLine, finding.endColumn));
      }
    }
    for (const auto &[begin, end] : lowLevelRanges(file.text)) {
      const bool inFinding = std::any_of(covered.begin(), covered.end(), [&](const auto &range) {
        return range.first <= begin && end <= range.second;
      });
      if (inFinding) {
        continue;
      }
      const size_t lineIndex =
          static_cast<size_t>(std::upper_bound(starts.begin(), starts.end(), begin) -
                              starts.begin()) -
          1;
      const Position at{static_cast<int>(lineIndex) + 1,
                        static_cast<int>(begin - starts[lineIndex]) + 1};
      const int owner = innermost(definitions, spans->second, at);
      if (owner >= 0) {
        ++tally.counts[static_cast<size_t>(owner)].lowLevel;
      }
    }
  }
  return tally;
}

} // namespace primec
