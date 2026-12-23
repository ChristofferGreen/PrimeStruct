#pragma once

// The raise lint (`primec --lint=raise`, docs/spec/integration-and-tooling.md, Raise lint; docs/architecture/AiWorkflowPlan.md,
// section 8): a construct is unnecessarily low-level when a plainer spelling of it lowers to the identical canonical
// form. A rule proposes a rewrite of the source text; the lint compiles the program with the rewrite applied and keeps
// the finding only when the canonical form of the whole program (the validated AST and the generic definitions as
// written, printed by `compiler/syntax/src/ast/AstPrinter.cpp`, the text the definition hashes of the outline come from) is the same
// as without it. Every finding therefore has a replacement that cannot change what the program means.

#include <functional>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

namespace primec {

struct RaiseFinding {
  // `PSL0001` and the name of the rule that found it (`literal-suffix`).
  std::string code;
  std::string rule;
  std::string message;
  std::string file;
  // 1-based; the end column is one past the last byte.
  int line = 0;
  int column = 0;
  int endLine = 0;
  int endColumn = 0;
  std::string original;
  std::string replacement;
};

struct RaiseLintFile {
  // The path the compiler reads the file from (made absolute by the lint).
  std::string path;
  std::string text;
};

// The canonical form a rule's rewrite is compared in. `Canonical` is the validated AST and the generic definitions as
// written (canonicalProgramText); `Inferred` leaves the written type of every local binding out and adds the type the
// compiler resolved for it (inferredCanonicalProgramText), so a rule that leaves a type or the template arguments of a call out
// can show that inference gives the same ones.
//
// `Calls` is callCanonicalProgramText: a free call and the method call that reaches the same target are equal.
enum class RaiseComparison { Canonical, Inferred, Calls };

// Compiles the program with the text of the files in `overrides` (keyed by sourceOverrideKey) and returns a digest of
// its canonical form in `comparison`; false when the compile fails. The lint calls it with no overrides for the program
// as written.
using RaiseCanonicalizer = std::function<bool(const std::map<std::string, std::string> &overrides,
                                              RaiseComparison comparison,
                                              std::string &digest)>;

struct RaiseLintResult {
  // Sorted by file, then position, then code; a function of the files alone.
  std::vector<RaiseFinding> findings;
  // How many times the program was compiled, the base included.
  int compiles = 0;
  // Set when the program as written does not compile.
  std::string error;
};

// Lints `files` (the user's own source files of one program, stdlib excluded). A file that is exempt (see
// isRaiseLintExempt) or does not lex yields no finding. When `candidateMethodNames` is non-null, `PSL0008` only
// verifies free calls whose name appears in that set, avoiding wasted compiles on calls with no matching method.
RaiseLintResult runRaiseLint(const std::vector<RaiseLintFile> &files,
                             const RaiseCanonicalizer &canonicalize,
                             const std::unordered_set<std::string> *candidateMethodNames = nullptr,
                             unsigned maxWorkers = 1);

// Files classed as bridge or substrate code in docs/guides/CodeExamples.md (Stdlib Style Boundary) keep their explicit
// spelling. The list is in `compiler/driver/src/RaiseLintExemptions.cpp`, and `scripts/checks/check_raise_lint_exemptions.py` keeps it
// equal to the documented one.
bool isRaiseLintExempt(const std::string &path);

} // namespace primec
