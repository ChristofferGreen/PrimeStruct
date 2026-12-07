#include "primec/ir_lowerer/IrLowererOwnedArrayLocal.h"

#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererOwnedArrayField.h"
#include "primec/ir_lowerer/IrLowererReturnedArray.h"

namespace primec::ir_lowerer {

namespace {

// A `mut` array local owns a copy of the place it was bound from; a call result that is an owned heap buffer is
// owned by the local it is bound to, `mut` or not.
bool isOwnedArrayLocalBinding(const LocalInfo &info, bool isOwnedCallResult) {
  return info.kind == LocalInfo::Kind::Array && (info.isMutable || isOwnedCallResult) &&
         info.structTypeName.empty() && !info.isArgsPack &&
         info.valueKind != LocalInfo::ValueKind::Unknown;
}

bool isArrayCopySourcePlace(const Expr &init, const LocalMap &locals, bool isTemporarySource) {
  if (init.kind() == Expr::Kind::Name) {
    const auto sourceIt = locals.find(init.name());
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           sourceIt->second.structTypeName.empty();
  }
  return init.kind() == Expr::Kind::Call &&
         (init.isFieldAccess || isElementAccessCopySourceExpr(init)) && !isTemporarySource;
}

} // namespace

bool isScalarStructPlaceSource(const Expr &init,
                               const LocalMap &locals,
                               const std::string &structTypeName,
                               bool isTemporarySource) {
  if (init.kind() == Expr::Kind::Name) {
    const auto sourceIt = locals.find(init.name());
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           sourceIt->second.structTypeName == structTypeName;
  }
  return isElementAccessCopySourceExpr(init) && !isTemporarySource;
}

void bindOwnedArrayLocal(
    LocalInfo &info,
    const Expr &init,
    const LocalMap &locals,
    bool isTemporarySource,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    LowerSetupStageState &setupStage) {
  const Definition *initCallee =
      init.kind() == Expr::Kind::Call && !init.isMethodCall ? resolveDefinitionCall(init) : nullptr;
  const int32_t callResultFlagLocal =
      returnedArrayOwnedFlag(setupStage.returnedArrayResult, initCallee);
  if (!isOwnedArrayLocalBinding(info, callResultFlagLocal >= 0) ||
      setupStage.fileScopeStack.empty()) {
    return;
  }
  if (callResultFlagLocal >= 0) {
    // The flag of the call's expansion says whether the result is a heap buffer; the local owns it from here on.
    info.dropFlagLocal = callResultFlagLocal;
    if (info.isMutable) {
      // Any other result views the caller's array or a frame array: the `mut` local gets a copy of its own.
      emitReturnedArrayMutCopy(instructions, allocTempLocal, info.index, callResultFlagLocal);
    }
  } else {
    const bool copySource = isArrayCopySourcePlace(init, locals, isTemporarySource);
    info.dropFlagLocal =
        emitOwnedArrayLocalInit(instructions, allocTempLocal, info.index, copySource, 1);
  }
  LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, std::string{}};
  entry.ownedArrayBuffer = true;
  setupStage.dropEntries.push_back(std::move(entry));
  setupStage.fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
}

} // namespace primec::ir_lowerer
