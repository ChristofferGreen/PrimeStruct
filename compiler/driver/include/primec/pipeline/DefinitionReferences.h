#pragma once

// The definitions one definition refers to, for the closure hash of the symbol table
// (docs/architecture/ModulesAndLibrariesPlan.md, section 5), and source-location queries for tooling such as
// `textDocument/references`. The scan is by name: a call target, a name, a type in a transform or a template argument
// that resolves to a defined path counts. It over-approximates (a local variable that shares a name with a definition
// counts), which is the safe side for a hash that decides whether something is rebuilt.

#include "primec/ast/Ast.h"
#include "primec/frontend/ExpandedSource.h"

#include <string>
#include <unordered_set>
#include <vector>

namespace primec {

struct DefinitionReferenceLocation {
  std::string file;
  // 1-based; endColumn is one past the last byte of the reference token.
  int line = 0;
  int column = 0;
  int endLine = 0;
  int endColumn = 0;
  std::string targetPath;
};

// The parent path of `/a/b/c`, which is `/a/b`; empty for `/a` and for an empty path.
std::string parentDefinitionPath(const std::string &path);

// The paths in `definedPaths` that `definition` refers to, sorted and without duplicates; `definition` itself is not
// listed unless it calls itself.
std::vector<std::string>
collectDefinitionReferences(const Definition &definition,
                            const std::unordered_set<std::string> &definedPaths);

// All mapped source locations in `program` where a reference resolves to `targetPath` (using outline path normalization
// for template instances and closures). Sorted by file, line, column and deduplicated.
std::vector<DefinitionReferenceLocation>
collectDefinitionReferenceLocations(const Program &program,
                                    const ExpandedSource &source,
                                    const std::string &targetPath);

} // namespace primec
