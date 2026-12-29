#include "core/IrLowererFunctionEmitter.h"
#include "bindings/IrLowererBindingInit.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererSharedTypes.h"
#include "bindings/IrLowererHirBindingFacts.h"
#include "calls/IrLowererCallHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"

namespace primec::ir_lowerer {

namespace {

bool returnsMapLikeValue(HirDefinitionPtr callee) {
  return callee != nullptr && definitionReturnsBuiltinMap(*callee);
}

} // namespace

BindingInitOutcome lowerMapLikeBindingInit(const BindingInitContext &context) {
  const HirExprView init = context.init;
  HirDefinitionPtr initCallee = context.initCallee;
  if (!hasKeyValueKinds(context.info) || init.kind() != HirExprKind::Call || init.isMethodCall ||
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
  IrLowererFunctionEmitter(context.instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(context.info.index));
  if (returnsMapLikeValue(initCallee)) {
    context.registerOwned(context.info);
  }
  context.locals.emplace(context.stmt.name(), context.info);
  return BindingInitOutcome::Lowered;
}

bool isOwnStructBraceConstructorInit(const BindingInitContext &context) {
  const HirExprView init = context.init;
  return init.kind() == HirExprKind::Call && !init.isFieldAccess && init.isBraceConstructor &&
         context.initCallee != nullptr && isStructDefinition(*context.initCallee) &&
         context.initCallee->fullPath == context.info.structTypeName;
}

bool lowerBraceConstructorBindingInit(const BindingInitContext &context,
                                      const BraceConstructorServices &services,
                                      int32_t baseLocal,
                                      std::string &error) {
  const HirDefinitionView &callee = *context.initCallee;
  HirParameterList callParams;
  std::vector<HirExprPtr> orderedArgs;
  std::vector<HirExprPtr> packedArgs;
  size_t packedParamIndex = 0;
  if (!buildInlineCallOrderedArguments(context.init,
                                       callee,
                                       services.structNames,
                                       context.locals,
                                       callParams,
                                       orderedArgs,
                                       packedArgs,
                                       packedParamIndex,
                                       error)) {
    return false;
  }
  if (!packedArgs.empty()) {
    error = "struct constructors do not support variadic field packs";
    return false;
  }
  std::vector<IrInstruction> &instructions = context.instructions;
  const auto emitPlaceCopyHelpers =
      [&](int32_t destPtrLocal, int32_t srcPtrLocal, const StructSlotFieldInfo &field) {
        bool ranCopyHelper = false;
        return emitStructFieldCopyHelpersFromPtrs(destPtrLocal,
                                                  srcPtrLocal,
                                                  field,
                                                  services.findCopyHelper,
                                                  services.resolveStructSlotLayout,
                                                  services.allocTempLocal,
                                                  instructions,
                                                  context.locals,
                                                  services.emitInlineDefinitionCall,
                                                  ranCopyHelper,
                                                  error);
      };
  if (!emitInlineStructDefinitionArguments(
          callee.fullPath,
          callParams,
          orderedArgs,
          context.locals,
          false,
          context.nextLocal,
          services.resolveStructSlotLayout,
          services.inferExprKind,
          services.inferStructExprPath,
          context.emitExpr,
          services.inferFieldLocalInfo,
          services.emitStructCopySlots,
          services.allocTempLocal,
          [&](IrOpcode op, uint64_t imm) { IrLowererFunctionEmitter(instructions).emit(op, imm); },
          error,
          baseLocal,
          emitPlaceCopyHelpers,
          services.isTemporaryCopySource,
          services.emitReturnedArrayFieldInit)) {
    return false;
  }
  context.registerOwned(context.info);
  context.locals.emplace(context.stmt.name(), context.info);
  return true;
}

} // namespace primec::ir_lowerer
