#include "core/IrLowererFunctionEmitter.h"
#include "bindings/IrLowererBindingCopyInit.h"

#include "statements/IrLowererReturnShapes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"

namespace primec::ir_lowerer {

namespace {

// `args[i]` of a pack of structs: the element is read in place. Sets `emitted` when it was lowered here.
bool emitStructArgsPackAccessInit(const BindingInitContext &context,
                                  const StructCopyServices &services,
                                  bool &emitted,
                                  std::string &error) {
  emitted = false;
  const HirExprView init = context.init;
  std::string accessName;
  if (init.kind() != HirExprKind::Call || !getBuiltinArrayAccessName(init, accessName) ||
      init.args().size() != 2) {
    return true;
  }
  const auto targetInfo =
      resolveArrayVectorAccessTargetInfo(init.args().front(), context.locals, {});
  const bool isVectorArgsPackAccess =
      targetInfo.isArgsPackTarget && targetInfo.argsPackElementKind == LocalInfo::Kind::Vector;
  const bool isStructArgsPackAccess =
      targetInfo.isArgsPackTarget && !targetInfo.isVectorTarget && !isVectorArgsPackAccess &&
      !targetInfo.structTypeName.empty() && targetInfo.elemSlotCount > 0;
  if (!isStructArgsPackAccess) {
    return true;
  }
  std::vector<IrInstruction> &instructions = context.instructions;
  if (!emitArrayVectorIndexedAccess(
          accessName,
          init.args().front(),
          init.args()[1],
          context.locals,
          services.inferExprKind,
          services.allocTempLocal,
          context.emitExpr,
          services.emitArrayIndexOutOfBounds,
          [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
          [&](IrOpcode op, uint64_t imm) { IrLowererFunctionEmitter(instructions).emit(op, imm); },
          [&](size_t indexToPatch, uint64_t target) {
            patchJumpTarget(instructions, indexToPatch, static_cast<uint64_t>(target));
          },
          error)) {
    return false;
  }
  emitted = true;
  return true;
}

// `try(...)` whose Result carries a scalar payload that a packed Result returns as the bare value.
bool isPackedTryScalarInit(const BindingInitContext &context,
                           const StructCopyServices &services,
                           std::string &error) {
  const HirExprView init = context.init;
  if (init.kind() != HirExprKind::Call || init.isMethodCall || !isSimpleCallName(init, "try") ||
      init.args().size() != 1) {
    return false;
  }
  const HirExprView inner = init.args().front();
  if (inner.kind() == HirExprKind::Call &&
      (inner.name() == "map" || inner.name() == "and_then" || inner.name() == "map2")) {
    return true;
  }
  ResultExprInfo tryResultInfo;
  return resolveResultExprInfoFromLocals(inner,
                                         context.locals,
                                         services.resolveMethodCall,
                                         services.resolveDefinitionCall,
                                         services.lookupReturnInfo,
                                         services.inferExprKind,
                                         tryResultInfo,
                                         &error) &&
         tryResultInfo.isResult && tryResultInfo.hasValue && tryResultInfo.valueStructType.empty();
}

} // namespace

bool lowerStructCopyBindingInit(const BindingInitContext &context,
                                const StructCopyServices &services,
                                int32_t totalSlots,
                                int32_t baseLocal,
                                std::string &error) {
  const HirExprView init = context.init;
  LocalInfo &info = context.info;
  std::vector<IrInstruction> &instructions = context.instructions;
  const int32_t srcPtrLocal = services.allocTempLocal();
  bool emittedArgsPackAccess = false;
  if (!emitStructArgsPackAccessInit(context, services, emittedArgsPackAccess, error)) {
    return false;
  }
  if (!emittedArgsPackAccess && !context.emitExpr(init, context.locals)) {
    return false;
  }
  if (!emittedArgsPackAccess && isPackedTryScalarInit(context, services, error)) {
    materializePackedSingleSlotPayload(instructions,
                                       info.structTypeName,
                                       services.resolveStructSlotLayout,
                                       context.nextLocal,
                                       services.allocTempLocal);
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
  if (!services.emitStructCopySlots(baseLocal, srcPtrLocal, totalSlots)) {
    return false;
  }
  const EmitInstructionFn emitInstruction = [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(instructions).emit(op, imm);
  };
  if (services.isTemporaryCopySource(init, context.locals)) {
    emitDisarmTemporaryStructAfterCopy(emitInstruction, srcPtrLocal, info.structTypeName);
  } else if (!info.isMutable &&
             emitDisarmTemporaryStructAfterCopy(emitInstruction, info.index, info.structTypeName)) {
    // A read-only collection binding is a view of the place: it shares the storage without owning it, so its scope
    // has nothing to destroy.
    context.locals.emplace(context.stmt.name(), info);
    return true;
  } else {
    // Any other binding initialized from an existing place owns a copy of it: containers copy their elements.
    bool ranCopyHelper = false;
    if (!emitStructCopyHelpersFromPtrs(info.index,
                                       srcPtrLocal,
                                       info.structTypeName,
                                       services.findCopyHelper,
                                       services.resolveStructSlotLayout,
                                       services.allocTempLocal,
                                       instructions,
                                       context.locals,
                                       services.emitInlineDefinitionCall,
                                       ranCopyHelper,
                                       error)) {
      return false;
    }
  }
  context.registerOwned(info);
  context.locals.emplace(context.stmt.name(), info);
  return true;
}

} // namespace primec::ir_lowerer
