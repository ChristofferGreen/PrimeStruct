#include "core/IrLowererHirDefinitionView.h"

namespace primec::ir_lowerer {

HirDefinitionView::HirDefinitionView(const Definition &definition)
    : name(definition.name), fullPath(definition.fullPath),
      namespacePrefix(definition.namespacePrefix), transforms(definition.transforms),
      contractClauses(definition.contractClauses), templateArgs(definition.templateArgs),
      templateArgIsPack(definition.templateArgIsPack),
      templatePackBindings(definition.templatePackBindings), parameters(definition.parameters),
      statements(definition.statements), sumVariants(definition.sumVariants),
      returnExpr(definition.returnExpr.has_value() ? HirExprPtr(*definition.returnExpr)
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
}

} // namespace primec::ir_lowerer
