#pragma once

#include <string>

#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

// The completeness checks of the semantic product against the program AST. They run before lowering (see
// validateSemanticProductForLowering in primec/ir/IrSemanticProductValidation.h), not inside the lowerer, which reads the
// facts from the HIR.
bool validateSemanticProductDirectCallCoverage(const Program &program,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error);
bool validateSemanticProductBridgePathCoverage(const Program &program,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error);
bool validateSemanticProductMethodCallCoverage(const Program &program,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error);
bool validateSemanticProductStructLayoutCoverage(const Program &program,
                                                 const SemanticProgram *semanticProgram,
                                                 std::string &errorOut);
bool validateSemanticProductResultMetadataCompleteness(const SemanticProgram *semanticProgram,
                                                       std::string &error);
bool validateSemanticProductCompletenessMatrix(const Program &program,
                                               const Definition *entryDef,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error);

} // namespace primec::ir_lowerer
