#include "IrLowererStatementContext.h"

#include "IrLowererFlowHelpers.h"
#include "IrLowererHelpers.h"
#include "IrLowererStatementBindingHelpers.h"
#include "IrLowererStatementCallHelpers.h"
#include "IrLowererReturnShapes.h"
#include "IrLowererStructTypeHelpers.h"
#include "IrLowererTaskSpawn.h"

namespace primec::ir_lowerer {

bool initializerMakesFreshBuiltinVector(const StatementServices &s,
                                        const LocalInfo &vectorInfo,
                                        const Expr &initExpr,
                                        const LocalMap &localsIn) {
  if (s.fileScopeStack.empty() || vectorInfo.kind != LocalInfo::Kind::Vector ||
      vectorInfo.isSoaVector) {
    return false;
  }
  // `take(storage)` moves the vector out of uninitialized storage: the binding owns it now.
  const bool takesFromStorage = initExpr.kind() == Expr::Kind::Call && !initExpr.isMethodCall &&
                                isSimpleCallName(initExpr, "take") && initExpr.args().size() == 1;
  return takesFromStorage || ir_lowerer::isTaskVectorWait(initExpr, localsIn) ||
         ir_lowerer::isFreshBuiltinVectorExpr(
             initExpr,
             ir_lowerer::makeCallOrMethodResolver(
                 s.resolveDefinitionCall, s.resolveMethodCallDefinition, localsIn),
             &s.setupStage.inferredVectorResults);
}

bool initializerMakesFreshSoa(const StatementServices &s,
                              const LocalInfo &soaInfo,
                              const Expr &initExpr,
                              const LocalMap &localsIn) {
  return soaInfo.isSoaVector && !soaInfo.structTypeName.empty() && !s.fileScopeStack.empty() &&
         ir_lowerer::isFreshSoaVectorExpr(
             initExpr,
             ir_lowerer::makeCallOrMethodResolver(
                 s.resolveDefinitionCall, s.resolveMethodCallDefinition, localsIn),
             &s.setupStage.inferredSoaResults);
}

} // namespace primec::ir_lowerer
