#include "core/IrLowererFunctionEmitter.h"
#include "bindings/IrLowererBindingValueInit.h"
#include "core/IrLowererHirExprView.h"

#include <optional>

#include "flow/IrLowererFlowHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "calls/IrLowererReferenceCallAddress.h"

namespace primec::ir_lowerer {

bool lowerValueBindingInit(const HirExprView &stmt,
                           const HirExprView &init,
                           const HirExprView &bindingTypeExpr,
                           LocalInfo &info,
                           LocalMap &locals,
                           LowerSetupStageState &setupStage,
                           const ValueBindingServices &services,
                           std::string &error) {
  std::vector<IrInstruction> &instructions = setupStage.function.instructions;
  int32_t &nextLocal = setupStage.nextLocal;
  auto &fileScopeStack = setupStage.fileScopeStack;
  const bool fileHandleStartsClosed = info.isFileHandle && !fileScopeStack.empty();
  if (fileHandleStartsClosed) {
    info.index = emitClosedFileHandleLocal(instructions, nextLocal);
  }
  {
    // A `Reference` binding of a call that returns a `Reference<T>` is the address the call yields.
    std::optional<ReferenceCallAddressScope> addressScope;
    if (info.kind == LocalInfo::Kind::Reference &&
        callReturnsReference(
            init,
            services.resolveDefinitionCall,
            [&](const HirExprView &call) {
              return services.resolveMethodCallDefinition(call, locals);
            },
            error)) {
      addressScope.emplace();
    }
    if (!services.emitExpr(init, locals)) {
      return false;
    }
  }
  info.index = fileHandleStartsClosed ? info.index : nextLocal++;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(info.index));
  bindOwnedArrayLocal(info,
                      init,
                      locals,
                      services.isTemporaryStructCopySource(init, locals),
                      services.resolveDefinitionCall,
                      instructions,
                      services.allocTempLocal,
                      setupStage);
  // A `soa<T>` local that makes or is handed a soa of its own destroys it, freeing its column, at scope end.
  if (services.initializerMakesFreshSoa(info, init)) {
    info.dropFlagLocal = services.allocTempLocal();
    emitSetI32Local(instructions, info.dropFlagLocal, 1);
    setupStage.addScopeDrop({info.index, info.dropFlagLocal, info.structTypeName});
  }
  if (!lowerBuiltinVectorBindingTail(stmt,
                                     init,
                                     bindingTypeExpr,
                                     info,
                                     locals,
                                     services.initializerMakesFreshBuiltinVector(info, init),
                                     nextLocal,
                                     instructions,
                                     setupStage,
                                     services.vectorServices,
                                     error)) {
    return false;
  }
  locals.emplace(stmt.name(), info);
  if (info.isFileHandle && !fileScopeStack.empty()) {
    fileScopeStack.back().push_back(info.index);
  }
  return true;
}

} // namespace primec::ir_lowerer
