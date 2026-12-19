#include "inline/IrLowererInlineStructFieldInfo.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

bool inferInlineStructFieldLocalInfo(const InlineStructFieldAdapters &adapters,
                                     const HirExprView &fieldParam,
                                     const LocalMap &fieldLocals,
                                     LocalInfo &infoOut,
                                     std::string &errorOut) {
  return inferCallParameterLocalInfo(fieldParam,
                                     fieldLocals,
                                     adapters.isBindingMutable,
                                     adapters.bindingKind,
                                     adapters.bindingValueKind,
                                     adapters.inferExprKind,
                                     adapters.isFileErrorBinding,
                                     adapters.setReferenceArrayInfo,
                                     adapters.applyStructArrayInfo,
                                     adapters.applyStructValueInfo,
                                     adapters.isStringBinding,
                                     infoOut,
                                     errorOut,
                                     adapters.resolveMethodCallDefinition,
                                     adapters.resolveDefinitionCall,
                                     adapters.getReturnInfo);
}

} // namespace primec::ir_lowerer
