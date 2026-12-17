#pragma once

#include <string>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/support/Diagnostics.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrValidation.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/Hir.h"

namespace primec {

struct ExpandedSource;

class IrLowerer {
 public:
   bool lower(
       const Program &program,
       const SemanticProgram *semanticProgram,
       const std::string &entryPath,
       const std::vector<std::string> &defaultEffects,
       const std::vector<std::string> &entryDefaultEffects,
       IrModule &out,
       std::string &error,
       DiagnosticSinkReport *diagnosticInfo = nullptr,
       IrValidationTarget validationTarget = IrValidationTarget::Native,
       const ExpandedSource *expandedSource = nullptr,
       // --opt-report lines about lowering decisions (a spawned call that runs inline, and why).
       std::vector<std::string> *loweringNotes = nullptr,
       // `--emit=lib`: the paths of the public functions a library holds. Each is lowered as a function
       // with the address ABI whatever calls it, with what it reaches. `entryPath` names a stub that is lowered with
       // them and removed, so `out.entryIndex` is -1.
       const std::vector<std::string> *libraryRoots = nullptr,
       // The instruction source map and the function provenance carry the columns of the text the user wrote
       // (a debugger matches breakpoints against them), not those of the text the filters rewrote. Moving a
       // position back builds the filters' offset map, so it costs a second run of them.
       bool userSourceColumns = false,
       // With `libraryRoots`: a root a real call cannot take (a generic function, a shape the address ABI refuses) is
       // left out instead of failing the lowering. The module is for counting instructions, not for linking.
       bool skipUnloweredLibraryRoots = false,
       // The typed HIR of `program` (CompilePipelineOutput::hirModule). Helpers read a fact of an AST node from it;
       // null for a program that was not lowered to HIR, which then lowers as it always did.
       const HirModule *hirModule = nullptr,
       // `--c-layout-structs`: a flat `layout(c)` struct local is built in C layout (docs/spec/vm-design.md). Only for
       // `IrValidationTarget::OptCpp`, whose emitters run the opcodes that read and write it.
       bool cLayoutStructs = false) const;
};

} // namespace primec
