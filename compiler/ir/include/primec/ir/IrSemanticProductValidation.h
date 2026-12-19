#pragma once

#include <string>

#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/Hir.h"

namespace primec {

// Checks the semantic product against the program AST before the program is lowered: the contract version, the module
// artifact identity and the fact coverage of every AST node (binding, local-auto, call-target, collection, array-extent,
// struct-layout, entry-parameter, on_error and result-metadata facts). `hirModule` is the HIR of `program` built from
// `semanticProgram`; the lowerer helpers the checks call read the facts from it. Returns false with the first
// diagnostic in `error`.
bool validateSemanticProductForLowering(const Program &program,
                                        const SemanticProgram &semanticProgram,
                                        const HirModule &hirModule,
                                        const std::string &entryPath,
                                        std::string &error);

} // namespace primec
