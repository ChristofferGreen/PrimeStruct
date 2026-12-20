#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirDefinitionTable.h"

namespace primec::ir_lowerer {

HirDefinitionView::HirDefinitionView(const Definition &definition)
    : name(definition.name), fullPath(definition.fullPath),
      namespacePrefix(definition.namespacePrefix), transforms(definition.transforms),
      contractClauses(definition.contractClauses), templateArgs(definition.templateArgs),
      templateArgIsPack(definition.templateArgIsPack),
      templatePackBindings(definition.templatePackBindings),
      parameters(HirExprViewRange::ofProgram(definition.parameters)),
      statements(HirExprViewRange::ofProgram(definition.statements)),
      sumVariants(definition.sumVariants),
      returnExpr(definition.returnExpr.has_value() ? HirExprPtr::ofProgram(*definition.returnExpr)
                                                   : HirExprPtr(nullptr)),
      hasReturnStatement(definition.hasReturnStatement), isNested(definition.isNested),
      isGeneratedLambdaClosure(definition.isGeneratedLambdaClosure),
      lambdaDeclaresEffects(definition.lambdaDeclaresEffects),
      isGeneratedFunctionCall(definition.isGeneratedFunctionCall),
      functionStatedEffects(definition.functionStatedEffects),
      isGeneratedFunctionForwarder(definition.isGeneratedFunctionForwarder),
      isGeneratedFunctionBox(definition.isGeneratedFunctionBox), sourceLine(definition.sourceLine),
      sourceColumn(definition.sourceColumn), sourceEndLine(definition.sourceEndLine),
      sourceEndColumn(definition.sourceEndColumn), semanticNodeId(definition.semanticNodeId),
      instanceOfTemplate(definition.instanceOfTemplate),
      instanceTemplateArgs(definition.instanceTemplateArgs),
      instanceRequestedBy(definition.instanceRequestedBy), definition_(&definition) {
  if (!HirDefinitionTable::builtFromHir(&definition)) {
    countAstDefinitionView();
  }
}

} // namespace primec::ir_lowerer
