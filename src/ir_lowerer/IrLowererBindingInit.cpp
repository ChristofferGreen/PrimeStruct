#include "primec/ir_lowerer/IrLowererBindingInit.h"

#include "primec/ir_lowerer/IrLowererBindingTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"

namespace primec::ir_lowerer {

namespace {

bool returnsMapLikeValue(const Definition *callee) {
  return callee != nullptr && !builtinMapReturnTypeText(*callee).empty();
}

} // namespace

BindingInitOutcome lowerMapLikeBindingInit(const BindingInitContext &context) {
  const Expr &init = context.init;
  const Definition *initCallee = context.initCallee;
  if (!hasKeyValueKinds(context.info) || init.kind() != Expr::Kind::Call || init.isMethodCall ||
      !(initCallee == nullptr || returnsMapLikeValue(initCallee) ||
        !isStructDefinition(*initCallee)) ||
      !(initCallee != nullptr || init.templateArgs().size() == 2)) {
    return BindingInitOutcome::NotThisKind;
  }
  std::string builtinMapCollectionName;
  if (!returnsMapLikeValue(initCallee) &&
      !(getBuiltinCollectionName(init, builtinMapCollectionName) &&
        builtinMapCollectionName == "map")) {
    return BindingInitOutcome::NotThisKind;
  }
  if (!context.emitExpr(init, context.locals)) {
    return BindingInitOutcome::Failed;
  }
  context.info.index = context.nextLocal++;
  context.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(context.info.index)});
  if (returnsMapLikeValue(initCallee)) {
    context.registerOwned(context.info);
  }
  context.locals.emplace(context.stmt.name(), context.info);
  return BindingInitOutcome::Lowered;
}

} // namespace primec::ir_lowerer
