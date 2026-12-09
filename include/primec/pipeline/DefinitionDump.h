#pragma once

// `--dump-definition <path>` and `--dump-instance <n>` (docs/spec/integration-and-tooling.md, Dump one definition):
// the part of a `--dump-stage ast-semantic` or `ir-lowered` dump that belongs to one definition, found by the path the
// outline reports it under.

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

#include <string>
#include <vector>

namespace primec {

struct DefinitionSelection {
  // The full paths of the validated program's definitions the dump covers, in program order. A template instance has
  // the template's path and a suffix (`/larger__t1234`).
  std::vector<std::string> fullPaths;
  // The line that names the instance chosen of a template (`instance 0 of 2: <full path>`); empty for another definition.
  std::string instanceNote;
};

// Picks the definitions at `path` of the validated `program`: the definition itself; for a template the instance
// `instance` (the first when it is negative) of the instances the outline counts under the template, in path order;
// for a path that is only a namespace (no definition of its own) every definition beneath it. Closures belong to the
// definition they are written in and are not listed. Returns false with `error` set, naming `path`, for a path with no
// definition, a template that nothing instantiated, an instance that does not exist or an instance asked of a
// definition that is no template.
bool selectDumpDefinitions(const Program &program,
                           const std::string &path,
                           int instance,
                           DefinitionSelection &selection,
                           std::string &error);

// The `ast-semantic` listing of the selected definitions only (`ast { ... }`), after the instance note when there is one.
std::string printSelectedDefinitions(const Program &program, const DefinitionSelection &selection);

// The `ir-lowered` listing of the functions the selected definitions lowered to, after the instance note when there is
// one. Returns false with `error` set when none of them has a function in `module` (a definition the entry point
// does not reach is not lowered, and one that is inlined at every call has no function of its own).
bool formatSelectedFunctions(const IrModule &module,
                             const DefinitionSelection &selection,
                             const std::string &path,
                             std::string &text,
                             std::string &error);

} // namespace primec
