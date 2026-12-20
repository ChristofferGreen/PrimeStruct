#pragma once

#include <string>

#include "third_party/doctest.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/Hir.h"
#include "primec/hir/HirAstFacts.h"
#include "primec/hir/HirCallTargets.h"
#include "primec/hir/HirLowerer.h"
#include "primec/ir/IrLowerer.h"
#include "primec/ir/IrSemanticProductValidation.h"
#include "primec/support/Diagnostics.h"

namespace primec::testing {

// The HIR of `program` built from its semantic product, which `IrLowerer::lower` takes in place of the product. The
// temporary lives for the call it is an argument of; a program the HIR lowering rejects fails the test.
inline HirModule hirForLowering(const Program &program, const SemanticProgram &semanticProgram) {
  HirModule module;
  std::string error;
  if (!lowerAstToHir(program, semanticProgram, module, error)) {
    FAIL("lowerAstToHir failed: " << error);
  }
  return module;
}

// What `prepareIrModule` does for a hand-built, possibly malformed product: the HIR carries the facts the product holds
// (no strict HIR verification, which would reject the malformed product first), the coverage checks run, and the program
// is lowered. A rejected product reports the checker's message in `diagnosticInfo` as the lowering does.
inline bool lowerWithProductValidation(const Program &program,
                                       const SemanticProgram &semanticProgram,
                                       const std::string &entryPath,
                                       IrModule &module,
                                       std::string &error,
                                       DiagnosticSinkReport *diagnosticInfo = nullptr) {
  HirModule hir = makeCallTargetsOnlyHirModule(semanticProgram);
  // The lowerer reads the definitions from the HIR, so the module carries the AST facts of the program.
  publishAstNodeFacts(program, hir);
  if (!validateSemanticProductForLowering(program, semanticProgram, hir, entryPath, error)) {
    if (diagnosticInfo != nullptr) {
      diagnosticInfo->message = error;
    }
    return false;
  }
  const IrLowerer lowerer;
  return lowerer.lower(hir, entryPath, {}, {}, module, error, diagnosticInfo);
}

} // namespace primec::testing
