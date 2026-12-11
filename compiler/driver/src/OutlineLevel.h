#pragma once

// The level of a program's source (docs/architecture/AiWorkflowPlan.md, section 5.4; docs/spec/integration-and-tooling.md, Program
// Outline): for each definition, how many of the raise lint's findings (RaiseLint.h) lie in its own text, and how many
// constructs that are deliberately low-level (`Pointer`, `unsafe`, an explicit absolute-path call, template arguments
// written on a call) it holds that the lint does not call raisable. Both are read from the source text of the user's
// own files and attributed to the innermost definition whose span holds them.

#include "primec/pipeline/RaiseLint.h"

#include <string>
#include <utility>
#include <vector>

namespace primec {

// The span of one definition in a file: from its name to the `}` that closes it (1-based, as the outline's `source`).
struct LevelDefinitionSpan {
  // The path the compiler reads the file from, absolute and normal, as `RaiseLintFile::path` is.
  std::string file;
  int line = 0;
  int column = 0;
  int endLine = 0;
  int endColumn = 0;
};

struct LevelCounts {
  int raisable = 0;
  int lowLevel = 0;
};

struct LevelTally {
  // One entry per span passed in.
  std::vector<LevelCounts> counts;
  // One entry per finding passed in: the index of the innermost span that holds it, or -1 when none does.
  std::vector<int> findingOwner;
};

// Counts the findings and the low-level constructs of `files` per definition. A construct inside the text of a finding
// is not counted as low-level, and a file the lint exempts has no low-level count either (it is bridge code).
LevelTally tallyLevel(const std::vector<LevelDefinitionSpan> &definitions,
                      const std::vector<RaiseFinding> &findings,
                      const std::vector<RaiseLintFile> &files);

// The byte ranges [begin, end) of the low-level constructs in `text`, in order; empty when the text does not lex.
std::vector<std::pair<size_t, size_t>> lowLevelRanges(const std::string &text);

} // namespace primec
