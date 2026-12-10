#pragma once

#include <string>

#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/Hir.h"

namespace primec {

// Lowers a semantically validated AST and its published SemanticProgram into an
// immutable, fully typed and resolved HirModule.
bool lowerAstToHir(const Program &program,
                   const SemanticProgram &semanticProgram,
                   HirModule &outModule,
                   std::string &errorOut);

} // namespace primec
