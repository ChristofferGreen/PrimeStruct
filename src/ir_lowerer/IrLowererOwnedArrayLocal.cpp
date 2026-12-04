#include "primec/ir_lowerer/IrLowererOwnedArrayLocal.h"

#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererOwnedArrayField.h"

namespace primec::ir_lowerer {

namespace {

bool isOwnedArrayLocalBinding(const LocalInfo &info) {
  return info.kind == LocalInfo::Kind::Array && info.isMutable && info.structTypeName.empty() &&
         !info.isArgsPack && info.valueKind != LocalInfo::ValueKind::Unknown;
}

bool isArrayCopySourcePlace(const Expr &init, const LocalMap &locals, bool isTemporarySource) {
  if (init.kind == Expr::Kind::Name) {
    const auto sourceIt = locals.find(init.name);
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           sourceIt->second.structTypeName.empty();
  }
  return init.kind == Expr::Kind::Call &&
         (init.isFieldAccess || isElementAccessCopySourceExpr(init)) && !isTemporarySource;
}

} // namespace

bool isScalarStructPlaceSource(const Expr &init,
                               const LocalMap &locals,
                               const std::string &structTypeName,
                               bool isTemporarySource) {
  if (init.kind == Expr::Kind::Name) {
    const auto sourceIt = locals.find(init.name);
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           sourceIt->second.structTypeName == structTypeName;
  }
  return isElementAccessCopySourceExpr(init) && !isTemporarySource;
}

void bindOwnedArrayLocal(LocalInfo &info,
                         const Expr &init,
                         const LocalMap &locals,
                         bool isTemporarySource,
                         std::vector<IrInstruction> &instructions,
                         const Int32ProviderFn &allocTempLocal,
                         LowerSetupStageState &setupStage) {
  if (!isOwnedArrayLocalBinding(info) || setupStage.fileScopeStack.empty()) {
    return;
  }
  const bool copySource = isArrayCopySourcePlace(init, locals, isTemporarySource);
  info.dropFlagLocal = emitOwnedArrayLocalInit(instructions, allocTempLocal, info.index, copySource, 1);
  LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, std::string{}};
  entry.ownedArrayBuffer = true;
  setupStage.dropEntries.push_back(std::move(entry));
  setupStage.fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
}

} // namespace primec::ir_lowerer
