#include "access/IrLowererBuiltinVectorElementHelper.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

bool isBuiltinVectorElementHelperCall(const BuiltinVectorElementServices &s,
                                      const HirExprView &callExpr,
                                      const HirDefinitionView &callee,
                                      const LocalMap &locals) {
  if (callExpr.args().size() != 2) {
    return false;
  }
  std::string path = callee.fullPath;
  const size_t generated = path.find("__t");
  if (generated != std::string::npos) {
    path.resize(generated);
  }
  std::string borrowedAccessName;
  if (path != primec::collection_helpers::kCanonicalVectorAt &&
      path != primec::collection_helpers::kCanonicalVectorAtUnsafe &&
      !borrowedVectorElementAccessName(path, borrowedAccessName)) {
    return false;
  }
  // A local of the stdlib vector struct calls the helper, which returns a copy of the element.
  if (callExpr.args().front().kind() == HirExprKind::Name) {
    const auto receiverLocal = locals.find(callExpr.args().front().name());
    // A `mut` parameter of the struct is a Reference to the caller's record.
    if (receiverLocal != locals.end() &&
        (receiverLocal->second.kind == LocalInfo::Kind::Value ||
         (receiverLocal->second.kind == LocalInfo::Kind::Reference &&
          !receiverLocal->second.referenceToArray && !receiverLocal->second.referenceToVector &&
          !receiverLocal->second.referenceToBuffer)) &&
        !receiverLocal->second.structTypeName.empty()) {
      return false;
    }
  }
  // So does a field that holds the stdlib vector struct, spelled with the capital; a `vector<Item>` field
  // is the builtin vector.
  const HirExprView receiver = callExpr.args().front();
  if (receiver.kind() == HirExprKind::Call && receiver.isFieldAccess &&
      receiver.args().size() == 1) {
    const std::string ownerPath = s.inferStructExprPath(receiver.args().front(), locals);
    StructSlotFieldInfo fieldInfo;
    if (!ownerPath.empty() && s.resolveStructFieldSlot(ownerPath, receiver.name(), fieldInfo) &&
        isCollectionVectorRecordPath(fieldInfo.structPath)) {
      return false;
    }
  }
  // So does the stdlib vector record a reference holds (`dereference(r)`).
  if (receiver.kind() == HirExprKind::Call && !receiver.isMethodCall &&
      receiver.args().size() == 1 && isSimpleCallName(receiver, "dereference") &&
      isCollectionVectorRecordPath(s.inferStructExprPath(receiver, locals))) {
    return false;
  }
  // So does the stdlib vector record a call returns by value: the call result is a temporary the
  // statement destroys, and the element read is a copy.
  if (receiver.kind() == HirExprKind::Call && !receiver.isFieldAccess && !receiver.isBinding &&
      isCollectionVectorRecordPath(s.inferStructExprPath(receiver, locals))) {
    HirDefinitionPtr receiverCallee = receiver.isMethodCall
                                          ? s.resolveMethodCallDefinition(receiver, locals)
                                          : s.resolveDefinitionCall(receiver);
    if (receiverCallee != nullptr && !isStructDefinition(*receiverCallee)) {
      return false;
    }
  }
  const auto receiverInfo = resolveArrayVectorAccessTargetInfo(callExpr.args().front(), locals, {});
  return receiverInfo.isVectorTarget && !receiverInfo.isSoaVector && !receiverInfo.isArgsPackTarget;
}

} // namespace primec::ir_lowerer
