#pragma once

// The outline of a validated program (`primec --emit=outline`, docs/spec/integration-and-tooling.md, Program Outline):
// one JSON document that gives the shape of a program (definitions, signatures, summaries, effects and the call graph)
// without any body. The development-mode view reads it and never parses source (docs/architecture/AiWorkflowPlan.md, section 3).

#include "primec/ast/Ast.h"
#include "primec/frontend/ExpandedSource.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/pipeline/OutlineCoverage.h"
#include "primec/pipeline/RaiseLint.h"

#include <optional>
#include <string>
#include <vector>

namespace primec {

// The version written as `outlineVersion`. It changes when a field is removed, renamed or reinterpreted; a field added
// at the end of an object does not change it.
inline constexpr int ProgramOutlineVersion = 1;

struct ProgramOutlineSource {
  std::string unit;
  std::string file;
  std::string absoluteFile;
  int line = 0;
  int column = 0;
  int endLine = 0;
  int endColumn = 0;
};

struct ProgramOutlineDefinition {
  std::string path;
  std::string kind;
  std::string visibility;
  bool hasSignature = false;
  std::vector<std::string> parameters;
  std::string returns;
  std::string summary;
  std::optional<ProgramOutlineSource> source;
  bool declaresEffects = false;
  std::vector<std::string> declaredEffects;
  std::vector<std::string> inferredEffects;
  std::vector<std::string> callees;
  std::vector<std::string> callers;
  std::vector<std::string> children;
  std::string purity;
  bool declaredPure = false;
  std::string proofStatus;
  std::string vacuityStatus;
  int trustDebt = 0;
};

struct ProgramOutlineData {
  int outlineVersion = ProgramOutlineVersion;
  std::string entryPath;
  std::vector<ProgramOutlineDefinition> definitions;
};

// The raise lint's result over a program (`primec --emit=outline --lint=raise`): its findings and the text of the files
// they were found in. With it the outline counts, per definition, the raisable and the low-level constructs and lists the
// findings (docs/spec/integration-and-tooling.md, Program Outline).
struct ProgramOutlineLint {
  std::vector<RaiseFinding> findings;
  std::vector<RaiseLintFile> files;
};

struct ProgramOutlineOptions {
  // The entry point of the program: recorded as `entry`.
  std::string entryPath;
  // Leaves the definition at `entryPath` out of the outline. It is set when the entry is a stub added so a module
  // without one validates.
  bool omitEntry = false;
  // The directory the file names of the primary and imported sources are written relative to. Empty keeps them as
  // they are.
  std::string baseDirectory;
  // Lists every stdlib definition of the program. Without it only the stdlib definitions that the program's own
  // definitions reach (through calls, directly or not) are listed.
  bool includeStdlib = false;
  // The lint result to count and list; null writes an outline without the counts. It outlives the call.
  const ProgramOutlineLint *lint = nullptr;
  // The coverage to merge: every definition gets a `coverage` member (null when the document does not list it), a
  // namespace the sum of what is beneath it. Null writes an outline without the member. It outlives the call.
  const OutlineCoverage *coverage = nullptr;
};

// Writes the outline of `program` (validated, with `Program::inferredEffects` filled) to `json`, ending in a newline.
// The output is a function of the program alone: definitions sorted by path, keys in a fixed order, no timing or
// machine-dependent text. Returns false with `error` set when the semantic product lacks a fact. `parsedDefinitions`
// (the definitions before validation) adds the generic definitions as written, also those that nothing instantiates.
bool buildProgramOutline(const Program &program,
                         const SemanticProgram &semanticProgram,
                         const ExpandedSource &source,
                         const ProgramOutlineOptions &options,
                         std::string &json,
                         std::string &error,
                         const std::vector<Definition> *parsedDefinitions = nullptr);

// Builds the outline of `program` directly in memory without serializing JSON.
bool buildProgramOutlineData(const Program &program,
                             const SemanticProgram &semanticProgram,
                             const ExpandedSource &source,
                             const ProgramOutlineOptions &options,
                             ProgramOutlineData &outline,
                             std::string &error,
                             const std::vector<Definition> *parsedDefinitions = nullptr);

// The path the outline reports the definition with the full path `fullPath` of a validated program under: a template
// instance (`/keep__t1a2b/run`) is reported under its template (`/keep/run`), a closure under the definition it was
// written in.
std::string outlineDefinitionPath(const std::string &fullPath);

} // namespace primec
